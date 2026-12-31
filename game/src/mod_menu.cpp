#include "mod_menu.hpp"
#include "platform/pack_manager.hpp"
#include <chrono>
#include <cstdio>
#include <format>
#include <future>
#include <stdexcept>

namespace desktop_ui::mods {
namespace {
using namespace datapacks::manager;
enum class Page { Main, OrderList, Pack, Scanning, Results, Conflicts, Issues, Uploads, Detail, Discard, Error };

struct Menu {
    Draft draft;
    Review review;
    Page page = Page::Main;
    Page parent = Page::Main;
    int detail_row = 0;
    int selected = 0;
    std::string status;
    std::vector<std::string> details;
    std::vector<std::string> full;
    std::atomic_bool cancel = false;
    std::future<Review> worker;
    ~Menu() {
        cancel = true;
        if (worker.valid()) worker.wait();
    }
    bool Enabled() const { return selected < int(draft.priority.size()); }
    const std::string &Name() const {
        return Enabled() ? draft.priority[selected] : draft.disabled[selected - draft.priority.size()];
    }
    bool Dirty() const { return draft.priority != draft.original; }
};

Menu &State() {
    static Menu menu;
    return menu;
}

// Keep long mod paths legible in list rows. A selection opens the full text.
std::string Short(std::string text) {
    if (text.size() <= 39) return text;
    size_t a = 15, b = text.size() - 21;
    while (a && (text[a] & 0xc0) == 0x80) --a;
    while (b < text.size() && (text[b] & 0xc0) == 0x80) ++b;
    return text.substr(0, a) + "..." + text.substr(b);
}

void Show(Page page, HomeFocus &focus, Order &labels, int row = 0) {
    auto &m = State();
    m.page = page;
    m.status.clear();
    m.details.clear();
    m.full.clear();
    labels.clear();
    const auto &draft = m.draft;
    const auto &review = m.review;
    switch (page) {
    case Page::Main:
        labels = {std::format("Load order     {} on, {} off", draft.priority.size(), draft.disabled.size()),
                  "Validate and review", "Uploaded textures", "Disable all", "Back"};
        break;
    case Page::OrderList:
        for (const auto &name : draft.priority)
            labels.push_back(std::format("{}.   {}", labels.size() + 1, Short(name)));
        for (const auto &name : draft.disabled) labels.push_back("Off     " + Short(name));
        labels.push_back("Back");
        break;
    case Page::Pack:
        labels = m.Enabled() ? Order{"Disable", "Raise priority", "Lower priority", "Back"}
                             : Order{"Enable", "Back"};
        break;
    case Page::Scanning:
        labels = {"Cancel scan"};
        break;
    case Page::Results:
        labels = {std::format("Issues     {} errors, {} warnings", review.errors.size(), review.warnings.size()),
                  std::format("File conflicts     {}", review.conflicts.size())};
        if (review.errors.empty() && m.Dirty()) labels.push_back("Save for next launch");
        labels.push_back("Back");
        break;
    case Page::Conflicts:
        for (const auto &conflict : review.conflicts) {
            labels.push_back(Short(conflict.path));
            m.details.push_back(conflict.winner + " takes priority over " + conflict.overridden);
            m.full.push_back(conflict.path + "\n" + m.details.back());
        }
        labels.push_back("Back");
        break;
    case Page::Issues: {
        const auto issue = [&](const std::string &prefix, const std::string &text) {
            const auto separator = text.rfind(" - ");
            labels.push_back(prefix + Short(text.substr(0, separator)));
            m.details.push_back(separator == text.npos ? text : text.substr(separator + 3));
            m.full.push_back(text);
        };
        for (const auto &error : review.errors) issue("Error   ", error);
        for (const auto &warning : review.warnings) issue("Warning   ", warning);
        labels.push_back("Back");
        break;
    }
    case Page::Uploads:
        for (const auto &upload : Uploaded()) {
            labels.push_back(Short(upload.path));
            m.details.push_back(upload.pack);
            m.full.push_back(upload.pack + "\n" + upload.path);
        }
        labels.push_back("Back");
        break;
    case Page::Detail: break;
    case Page::Discard:
        labels = {"Keep editing", "Discard changes"};
        break;
    case Page::Error:
        labels = {"Back"};
        break;
    }
    focus = {};
    focus.Move(row, int(labels.size()));
}

void Move(HomeFocus &focus, Order &labels, int delta, Page destination) {
    auto &m = State();
    const auto next = m.selected + delta;
    if (next < 0 || next >= int(m.draft.priority.size()) || !m.Enabled()) {
        m.status = "Already at the limit.";
        return;
    }
    m.draft.Move(m.selected, delta);
    m.selected = next;
    Show(destination, focus, labels, destination == Page::Pack ? focus.row : next);
}
} // namespace

void Open(HomeFocus &focus, std::vector<std::string> &labels) {
    auto &m = State();
    m.review = {};
    try {
        if (datapacks::Root().empty()) throw std::runtime_error("Game data path unavailable.");
        m.draft = Discover(datapacks::Root().parent_path() / "datapacks");
        Show(Page::Main, focus, labels);
        std::fprintf(stderr, "mods: enabled=%zu disabled=%zu safe=%d\n",
                     m.draft.priority.size(), m.draft.disabled.size(), int(SafeMode()));
    } catch (const std::exception &error) {
        Show(Page::Error, focus, labels);
        m.status = error.what();
    }
}

bool Step(HomeFocus &focus, std::vector<std::string> &labels, bool back, bool confirm, int horizontal) {
    auto &m = State();
    auto &draft = m.draft;
    const int row = focus.row;
    const bool last = row == int(labels.size()) - 1;
    try {
        if (m.page == Page::Scanning) {
            if (back || confirm) m.cancel = true;
            if (m.worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
            m.review = m.worker.get();
            if (m.cancel || !m.review.complete) Show(Page::Main, focus, labels, 1);
            else {
                std::fprintf(stderr, "mods: reviewed files=%zu png=%zu errors=%zu conflicts=%zu\n",
                             m.review.files, m.review.textures, m.review.errors.size(), m.review.conflicts.size());
                Show(Page::Results, focus, labels);
            }
            return true;
        }
        if (horizontal && m.page == Page::OrderList && row < int(draft.priority.size())) {
            m.selected = row;
            Move(focus, labels, horizontal, Page::OrderList);
            return true;
        }
        if (!back && !confirm) return true;
        if (m.page == Page::Detail) {
            Show(m.parent, focus, labels, m.detail_row);
            return true;
        }
        if (!back && row < int(m.full.size())) {
            m.parent = m.page;
            m.detail_row = row;
            auto text = m.full[row];
            Show(Page::Detail, focus, labels);
            for (size_t pos = 0; pos < text.size();) {
                auto end = std::min({text.size(), pos + 38, text.find('\n', pos)});
                if (end < text.size() && text[end] != '\n') {
                    const auto space = text.rfind(' ', end);
                    if (space != text.npos && space > pos + 16) end = space;
                    while (end > pos && (text[end] & 0xc0) == 0x80) --end;
                }
                if (end == pos && text[end] != '\n') ++end;
                labels.push_back(text.substr(pos, end - pos));
                pos = end + (end < text.size() && (text[end] == '\n' || text[end] == ' '));
            }
            labels.push_back("Back");
            return true;
        }
        if (m.page == Page::Discard) {
            if (!back && row == 1) return false;
            Show(Page::Main, focus, labels);
            return true;
        }
        if (back || last) {
            switch (m.page) {
            case Page::Error: return false;
            case Page::Main:
                if (!m.Dirty()) return false;
                Show(Page::Discard, focus, labels);
                break;
            case Page::Pack: Show(Page::OrderList, focus, labels, m.selected); break;
            case Page::Conflicts: Show(Page::Results, focus, labels, 1); break;
            case Page::Issues: Show(Page::Results, focus, labels); break;
            case Page::Uploads: Show(Page::Main, focus, labels, 2); break;
            case Page::Results: Show(Page::Main, focus, labels, 1); break;
            default: Show(Page::Main, focus, labels); break;
            }
            return true;
        }
        switch (m.page) {
        case Page::Main:
            if (row == 0) Show(Page::OrderList, focus, labels);
            if (row == 1) {
                m.cancel = false;
                m.worker = std::async(std::launch::async, Validate, draft, datapacks::Base(), std::cref(m.cancel));
                Show(Page::Scanning, focus, labels);
            }
            if (row == 2) Show(Page::Uploads, focus, labels);
            if (row == 3) {
                draft.DisableAll();
                Show(Page::Main, focus, labels, 1);
                m.status = "All off. Review to save, or go back to discard.";
            }
            break;
        case Page::OrderList:
            m.selected = row;
            Show(Page::Pack, focus, labels);
            break;
        case Page::Pack:
            if (row == 0) {
                const int target = m.Enabled() ? int(draft.priority.size() + draft.disabled.size()) - 1
                                               : int(draft.priority.size());
                draft.Toggle(m.selected);
                Show(Page::OrderList, focus, labels, target);
            } else Move(focus, labels, row == 1 ? -1 : 1, Page::Pack);
            break;
        case Page::Results:
            if (row == 0) Show(Page::Issues, focus, labels);
            else if (row == 1) Show(Page::Conflicts, focus, labels);
            else {
                Save(draft, m.review);
                Show(Page::Main, focus, labels);
                m.status = "Saved. Restart to apply the new order.";
                std::fprintf(stderr, "mods: saved %zu packs for next launch\n", draft.priority.size());
            }
            break;
        default: break;
        }
    } catch (const std::exception &error) {
        if (m.page == Page::Scanning) Show(Page::Main, focus, labels, 1);
        m.status = error.what();
    }
    return true;
}

std::string Heading() {
    auto &m = State();
    switch (m.page) {
    case Page::Main: return SafeMode() ? "Mods   /   Safe mode" : "Mods and datapacks";
    case Page::OrderList: return "Load order   /   Highest first";
    case Page::Pack: return Short(m.Name());
    case Page::Detail: return "Details";
    case Page::Scanning: return "Checking enabled packs...";
    case Page::Results: return std::format("Review   /   {} files, {} PNGs", m.review.files, m.review.textures);
    case Page::Conflicts: return "File conflicts";
    case Page::Issues: return "Validation issues";
    case Page::Uploads: return "Uploaded this session";
    case Page::Discard: return "Discard unsaved changes?";
    default: return "Cannot read datapacks";
    }
}

std::string Hint() {
    auto &m = State();
    if (!m.status.empty()) return m.status;
    switch (m.page) {
    case Page::Main: return m.Dirty() ? "Unsaved. Validate and review to save." : "Changes take effect after restart.";
    case Page::OrderList: return "Select to edit. Left raises priority, right lowers it.";
    case Page::Pack: return m.Enabled() ? std::format("Priority {} of {}", m.selected + 1, m.draft.priority.size())
                                       : "New packs start at the lowest priority.";
    case Page::Results: return m.review.errors.empty() ? "Higher priority files take precedence." : "Fix or disable invalid packs before saving.";
    case Page::Scanning: return m.cancel ? "Cancelling..." : "Checking dependencies and decoding textures.";
    case Page::Conflicts: return m.details.empty() ? "No overlapping files." : "Priority preview. Texture decode can fall back.";
    case Page::Uploads: return m.details.empty() ? "No replacements uploaded yet." : "Source confirmed by the renderer.";
    case Page::Issues: return m.review.errors.empty() && m.review.warnings.empty() ? "All checks passed." : "Select an issue for details. Errors block saving.";
    default: return {};
    }
}

std::string Detail(int row) {
    const auto &details = State().details;
    return row >= 0 && row < int(details.size()) ? Short(details[row]) : "";
}
} // namespace desktop_ui::mods
