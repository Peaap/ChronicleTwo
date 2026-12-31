#include "mod_menu.hpp"
#include "platform/pack_manager.hpp"
#include "platform/native_plugins.hpp"
#include <chrono>
#include <cstdio>
#include <format>
#include <future>
#include <array>
#include <algorithm>
#include <stdexcept>

namespace desktop_ui::mods {
namespace {
using namespace datapacks::manager;
enum class Page { Main, OrderList, Pack, Scanning, Results, Conflicts, Issues, Uploads, Plugins, Detail, Discard, Error,
                  Settings, Edit, DiscardEdit, Dependencies, Assets, Items, LoadingPreview, PreviewPair, Import, Importing };

struct Menu {
    Draft draft;
    Review review;
    Page page = Page::Main;
    Page parent = Page::Main;
    int detail_row = 0;
    int selected = 0;
    int result_row = 0, edit_row = 0, asset_row = 0;
    std::vector<size_t> configurable;
    std::vector<dc2::plugins::Setting> edits;
    std::array<Thumbnail,2> images;
    std::future<std::array<Thumbnail,2>> decoding;
    std::future<void> importing;
    bool importable = false;
    bool Changed() const {
        return !std::ranges::equal(edits, dc2::plugins::Report().at(configurable.at(edit_row)).settings,
                                   {}, &dc2::plugins::Setting::value, &dc2::plugins::Setting::value);
    }
    std::string status;
    std::vector<std::string> details;
    std::vector<std::string> full;
    Order lines;
    size_t offset = 0;
    std::atomic_bool cancel = false;
    std::future<Review> worker;
    ~Menu() {
        cancel = true;
        if (worker.valid()) worker.wait();
        if (importing.valid()) importing.wait();
        if (decoding.valid()) decoding.wait();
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
                  "Validate and review", "Uploaded textures", "Disable content mods", "Plugins", "Mod settings"};
        if (m.importable) labels.push_back("Import legacy datapacks");
        labels.push_back("Back");
        break;
    case Page::Import:
        labels = {"Cancel", "Copy to GeoraMod"};
        break;
    case Page::Importing:
    case Page::LoadingPreview:
        labels = {"Cancel"};
        break;
    case Page::Settings:
        m.configurable.clear();
        for (size_t i=0; i<dc2::plugins::Report().size(); ++i) {
            const auto &plugin = dc2::plugins::Report()[i];
            if (!plugin.loaded || plugin.settings.empty()) continue;
            m.configurable.push_back(i);
            labels.push_back(Short(plugin.id));
            m.details.push_back(std::format("{} settings",plugin.settings.size()));
        }
        labels.push_back("Back");
        break;
    case Page::Edit:
        for (const auto &field : m.edits) {
            labels.push_back(Short(field.label + "    < " + field.Text() + " >"));
            m.details.push_back(field.label + "   /   " + field.Text());
        }
        labels.insert(labels.end(), {"Restore defaults", "Save for next launch", "Back"});
        break;
    case Page::DiscardEdit:
        labels = {"Keep editing", "Discard settings"};
        break;
    case Page::Plugins:
        for (const auto &plugin : dc2::plugins::Report()) {
            labels.push_back(Short(plugin.id));
            m.details.push_back(plugin.detail);
            m.full.push_back(std::format("{} v{}\n{}",plugin.id,plugin.version,plugin.detail));
            if (plugin.events) m.full.back() += std::format("\n{} events   /   {:.2f} us average",
                plugin.events, plugin.total_ns / (1000.0 * plugin.events));
            for (const auto &dep : plugin.dependencies) m.full.back() += "\n" + dep;
        }
        if (labels.empty()) labels.push_back("No plugins configured");
        labels.push_back("Back");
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
        labels.push_back(std::format("Dependencies     {}", review.dependencies.size()));
        labels.push_back(std::format("Asset previews     {}",review.assets.size()));
        labels.push_back(std::format("Item changes     {}",review.items.size()));
        labels.push_back("Back");
        break;
    case Page::Dependencies:
    case Page::Items:
        for (const auto &line : page == Page::Items ? review.items : review.dependencies) {
            labels.push_back(Short(line.title));
            m.details.push_back(line.summary);
            m.full.push_back(line.description);
        }
        labels.push_back("Back");
        break;
    case Page::Assets:
        for (const auto &asset : review.assets) {
            labels.push_back(Short(asset.path));
            m.details.push_back(asset.pack + "   /   " + asset.summary);
            m.full.push_back(asset.pack + "\n" + asset.path + "\n" + asset.summary +
                             (asset.original ? "\nOverrides base file" : "\nNo base file"));
        }
        labels.push_back("Back");
        break;
    case Page::PreviewPair:
        labels = {"Back"};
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
    case Page::Detail:
        labels = m.lines.size() > 10 ? Order{"Previous","Next","Back"} : Order{"Back"};
        break;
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
        m.draft = Discover(datapacks::Root().parent_path() / "GeoraMod");
        m.importable = !SafeMode() && !std::filesystem::exists(m.draft.directory) &&
                       std::filesystem::is_directory(m.draft.directory.parent_path() / "datapacks");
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
        if (m.page == Page::Importing || m.page == Page::LoadingPreview) {
            if (back || confirm) m.cancel = true;
            if (m.page == Page::Importing) {
                if (m.importing.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
                m.importing.get();
                Open(focus, labels);
                m.status = "Imported. Restart to use GeoraMod.";
            } else {
                if (m.decoding.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
                m.images = m.decoding.get();
                if (m.cancel) Show(Page::Assets, focus, labels, m.asset_row);
                else Show(Page::PreviewPair, focus, labels);
            }
            return true;
        }
        if (m.page == Page::Scanning) {
            if (back || confirm) m.cancel = true;
            if (m.worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
            m.review = m.worker.get();
            if (m.cancel || !m.review.complete) Show(Page::Main, focus, labels, 1);
            else {
                std::fprintf(stderr, "mods: reviewed files=%zu png=%zu errors=%zu conflicts=%zu\n",
                             m.review.files, m.review.textures, m.review.errors.size(), m.review.conflicts.size());
                for (const auto &plugin : dc2::plugins::Report()) {
                    for (const auto &dep : plugin.dependencies)
                        m.review.dependencies.push_back({plugin.id, dep, plugin.id + "\n" + dep + "\n" + plugin.detail});
                }
                std::fprintf(stderr, "GeoraMod: dependencies=%zu assets=%zu comparisons=%zu\n",
                             m.review.dependencies.size(),m.review.assets.size(),m.review.items.size());
                Show(Page::Results, focus, labels);
            }
            return true;
        }
        if (horizontal && m.page == Page::OrderList && row < int(draft.priority.size())) {
            m.selected = row;
            Move(focus, labels, horizontal, Page::OrderList);
            return true;
        }
        if (m.page == Page::Edit && !back && (horizontal || confirm) && row < int(m.edits.size())) {
            m.edits[row].Change(horizontal ? horizontal : 1);
            Show(Page::Edit,focus,labels,row);
            return true;
        }
        if (!back && !confirm) return true;
        if (m.page == Page::Import) {
            if (back || !row) Show(Page::Main,focus,labels,6);
            else {
                m.cancel = false;
                m.importing = std::async(std::launch::async, ImportLegacy, draft.directory, std::cref(m.cancel));
                Show(Page::Importing,focus,labels);
            }
            return true;
        }
        if (m.page == Page::DiscardEdit) {
            if (back || !row) Show(Page::Edit,focus,labels);
            else Show(Page::Settings,focus,labels,m.edit_row);
            return true;
        }
        if (m.page == Page::Assets && !back && !last &&
            vfs::FoldKey(m.review.assets[row].path).ends_with(".png")) {
            m.asset_row = row;
            m.cancel = false;
            m.decoding = std::async(std::launch::async, [asset=m.review.assets[row]] {
                return std::array{Preview(asset.original),Preview(asset.file)};
            });
            Show(Page::LoadingPreview,focus,labels);
            return true;
        }
        if (m.page == Page::Detail) {
            if (back || last) Show(m.parent, focus, labels, m.detail_row);
            else if (!row && m.offset >= 10) m.offset -= 10;
            else if (row && m.offset+10 < m.lines.size()) m.offset += 10;
            return true;
        }
        if (!back && row < int(m.full.size())) {
            m.parent = m.page;
            m.detail_row = row;
            auto text = m.full[row];
            m.lines.clear();
            m.offset = 0;
            for (size_t pos = 0; pos < text.size();) {
                auto end = std::min({text.size(), pos + 38, text.find('\n', pos)});
                if (end < text.size() && text[end] != '\n') {
                    const auto space = text.rfind(' ', end);
                    if (space != text.npos && space > pos + 16) end = space;
                    while (end > pos && (text[end] & 0xc0) == 0x80) --end;
                }
                if (end == pos && text[end] != '\n') ++end;
                m.lines.push_back(text.substr(pos, end - pos));
                pos = end + (end < text.size() && (text[end] == '\n' || text[end] == ' '));
            }
            Show(Page::Detail, focus, labels, m.lines.size() > 10 ? 1 : 0);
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
                m.review = {};
                if (!m.Dirty()) return false;
                Show(Page::Discard, focus, labels);
                break;
            case Page::Pack: Show(Page::OrderList, focus, labels, m.selected); break;
            case Page::Conflicts: Show(Page::Results, focus, labels, 1); break;
            case Page::Issues: Show(Page::Results, focus, labels); break;
            case Page::Uploads: Show(Page::Main, focus, labels, 2); break;
            case Page::Plugins: Show(Page::Main, focus, labels, 4); break;
            case Page::Settings: Show(Page::Main,focus,labels,5); break;
            case Page::Edit:
                if (m.Changed()) Show(Page::DiscardEdit,focus,labels);
                else Show(Page::Settings,focus,labels,m.edit_row);
                break;
            case Page::Items:
            case Page::Dependencies:
            case Page::Assets: Show(Page::Results,focus,labels,m.result_row); break;
            case Page::PreviewPair:
                m.images = {};
                Show(Page::Assets,focus,labels,m.asset_row);
                break;
            case Page::Results: m.review = {}; Show(Page::Main, focus, labels, 1); break;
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
            if (row == 4) Show(Page::Plugins, focus, labels);
            if (row == 5) Show(Page::Settings,focus,labels);
            if (row == 6 && m.importable) Show(Page::Import,focus,labels);
            if (row == 3) {
                draft.DisableAll();
                Show(Page::Main, focus, labels, 1);
                m.status = "Content off. Review to save, or go back to discard.";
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
        case Page::Settings:
            m.edit_row = row;
            m.edits = dc2::plugins::Report().at(m.configurable.at(row)).settings;
            Show(Page::Edit,focus,labels);
            break;
        case Page::Edit:
            if (row == int(m.edits.size())) {
                for (auto &field : m.edits) field.value = field.initial;
                Show(Page::Edit,focus,labels,row);
            } else {
                dc2::plugins::SaveSettings(m.configurable.at(m.edit_row),m.edits);
                Show(Page::Settings,focus,labels,m.edit_row);
                m.status = "Saved. Restart to apply settings.";
            }
            break;
        case Page::Results:
            m.result_row = row;
            if (row == 0) Show(Page::Issues, focus, labels);
            else if (row == 1) Show(Page::Conflicts, focus, labels);
            else if (row == int(labels.size())-4) Show(Page::Dependencies,focus,labels);
            else if (row == int(labels.size())-3) Show(Page::Assets,focus,labels);
            else if (row == int(labels.size())-2) Show(Page::Items,focus,labels);
            else {
                Save(draft, m.review);
                m.review = {};
                Show(Page::Main, focus, labels);
                m.status = "Saved. Restart to apply the new order.";
                std::fprintf(stderr, "mods: saved %zu packs for next launch\n", draft.priority.size());
            }
            break;
        default: break;
        }
    } catch (const std::exception &error) {
        if (m.page == Page::Scanning || m.page == Page::Importing) Show(Page::Main, focus, labels, 1);
        if (m.page == Page::LoadingPreview) Show(Page::Assets,focus,labels,m.asset_row);
        m.status = error.what();
    }
    return true;
}

std::string Heading() {
    auto &m = State();
    switch (m.page) {
    case Page::Main: return SafeMode() ? "GeoraMod   /   Safe mode" : "GeoraMod";
    case Page::Import: return "Import legacy content?";
    case Page::Importing: return "Copying content...";
    case Page::Settings: return "GeoraMod settings";
    case Page::Edit: return Short(dc2::plugins::Report().at(m.configurable.at(m.edit_row)).id);
    case Page::DiscardEdit: return "Discard changes?";
    case Page::Dependencies: return "Dependencies";
    case Page::Assets: return "Asset previews";
    case Page::Items: return "Item changes";
    case Page::LoadingPreview: return "Loading preview...";
    case Page::PreviewPair: return Short(m.review.assets[m.asset_row].path);
    case Page::OrderList: return "Load order   /   Highest first";
    case Page::Pack: return Short(m.Name());
    case Page::Detail: {
        const std::string heading = m.parent == Page::Dependencies ? "Dependency report" :
            m.parent == Page::Items ? "Item comparison" : "Details";
        if (m.lines.size() <= 10) return heading;
        return std::format("{}    {} / {}",heading,m.offset/10+1,(m.lines.size()+9)/10);
    }
    case Page::Scanning: return "Checking enabled packs...";
    case Page::Results: return std::format("Review   /   {} files, {} PNGs", m.review.files, m.review.textures);
    case Page::Conflicts: return "File conflicts";
    case Page::Issues: return "Validation issues";
    case Page::Uploads: return "Uploaded this session";
    case Page::Plugins: return "GeoraMod plugins";
    case Page::Discard: return "Discard unsaved changes?";
    default: return "Cannot read GeoraMod";
    }
}

std::string Hint() {
    auto &m = State();
    if (!m.status.empty()) return m.status;
    switch (m.page) {
    case Page::Settings: return m.configurable.empty() ? "No active plugin provides settings." : "Choose a plugin to configure.";
    case Page::Edit: return "Left and right adjust. Select to cycle.";
    case Page::Import: return "Keep originals. Copy folders and ZIPs once.";
    case Page::Importing: return m.cancel ? "Cancelling..." : "The original files stay in place.";
    case Page::Items: return m.full.empty() ? "No item table changes." : "Base values first. Select to inspect changes.";
    case Page::Assets: return m.full.empty() ? "No assets." : "Select a PNG to compare or inspect file details.";
    case Page::Dependencies: return m.full.empty() ? "No declared dependencies." : "Select a requirement for details.";
    case Page::Main: return m.Dirty() ? "Unsaved. Validate and review to save." : "Changes take effect after restart.";
    case Page::OrderList: return "Select to edit. Left raises priority, right lowers it.";
    case Page::Pack: return m.Enabled() ? std::format("Priority {} of {}", m.selected + 1, m.draft.priority.size())
                                       : "New packs start at the lowest priority.";
    case Page::Results: return m.review.errors.empty() ? "Higher priority files take precedence." : "Fix or disable invalid packs before saving.";
    case Page::Scanning: return m.cancel ? "Cancelling..." : "Checking dependencies and decoding textures.";
    case Page::Conflicts: return m.details.empty() ? "No overlapping files." : "Priority preview. Texture decode can fall back.";
    case Page::Uploads: return m.details.empty() ? "No replacements uploaded yet." : "Source confirmed by the renderer.";
    case Page::Plugins: return "Review native-plugins.json before enabling code. Restart to apply.";
    case Page::Issues: return m.review.errors.empty() && m.review.warnings.empty() ? "All checks passed." : "Select an issue for details. Errors block saving.";
    default: return {};
    }
}

std::string Detail(int row) {
    if (ViewingPreview()) return State().review.assets[State().asset_row].pack;
    const auto &details = State().details;
    return row >= 0 && row < int(details.size()) ? Short(details[row]) : "";
}
bool ViewingPreview() { return State().page == Page::PreviewPair; }
bool ViewingReport() { return State().page == Page::Detail; }
std::span<const std::string> ReportLines() {
    const auto &m = State();
    const auto remaining = std::span<const std::string>(m.lines).subspan(m.offset);
    return remaining.first(std::min<size_t>(10, remaining.size()));
}
const datapacks::manager::Thumbnail &Image(int side) { return State().images.at(side); }
} // namespace desktop_ui::mods
