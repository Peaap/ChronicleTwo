#include "georamod_loader.hpp"
#include "desktop_ui.hpp"
#include "mod_menu.hpp"
#include "audio/mod_cues.hpp"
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
enum class Page { Main, Disable, Scanning, Results, Conflicts, Issues, Uploads, Detail, Discard, Error,
                  Dependencies, Assets, Recordings, Listen, Items, LoadingPreview, PreviewPair, Import, Importing };

struct Menu {
    Draft draft;
    Review review;
    Page page = Page::Main;
    Page parent = Page::Main;
    int detail_row = 0;
    int result_row = 0, asset_row = 0, restart_row = -1;
    bool restart = false;
    std::array<Thumbnail,2> images;
    std::vector<int> recordings;
    int audio_row = -1, audio_result = -1, dependency_result = -1;
    Page audio_parent = Page::Assets;
    audio::StreamChannel preview;
    std::future<std::shared_ptr<audio::PcmTrack>> reading;
    bool play_when_ready = false, original = false, playing = false;
    void StopPreview() {
        play_when_ready = false;
        if (playing) {
            audio::DefaultMixer().RemoveStreamChannel(&preview);
            preview.Close();
            playing = false;
            std::fprintf(stderr, "GeoraMod: audio preview stopped\n");
        }
    }
    std::future<std::array<Thumbnail,2>> decoding;
    std::future<void> importing;
    bool importable = false;
    std::string status;
    std::vector<std::string> details;
    std::vector<std::string> full;
    Order lines;
    size_t offset = 0;
    std::atomic_bool cancel = false;
    ScanProgress progress;
    std::future<Review> worker;
    ~Menu() {
        StopPreview();
        cancel = true;
        if (worker.valid()) worker.wait();
        if (importing.valid()) importing.wait();
        if (decoding.valid()) decoding.wait();
        if (reading.valid()) reading.wait();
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
    const auto &review = m.review;
    switch (page) {
    case Page::Main:
        labels = {"Back"};
        break;
    case Page::Disable:
        labels = {"Cancel","Disable external packs"};
        break;
    case Page::Import:
        labels = {"Cancel", "Copy to GeoraMod"};
        break;
    case Page::Importing:
    case Page::LoadingPreview:
        labels = {"Cancel"};
        break;
    case Page::Scanning:
        labels = {"Cancel scan"};
        break;
    case Page::Results:
        labels = {std::format("Issues     Errors   {}   /   Warnings   {}", review.errors.size(), review.warnings.size()),
                  std::format("File conflicts     {}", review.conflicts.size())};
        m.restart_row = -1;
        if (!SafeMode() && review.errors.empty()) {
            if (m.Dirty() && !m.restart) labels.push_back("Save for next launch");
            m.restart_row = int(labels.size());
            labels.push_back("Apply and restart");
        }
        m.dependency_result = int(labels.size());
        labels.push_back(std::format("Dependencies     {}", review.dependencies.size()));
        m.audio_result = -1;
        if (review.recordings) {
            m.audio_result = int(labels.size());
            labels.push_back(std::format("Audio previews     {}", review.recordings));
        }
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
    case Page::Listen: {
        const auto &asset = review.assets[m.asset_row];
        labels = {"Play pack"};
        if (asset.original) labels.push_back("Play original");
        labels.insert(labels.end(), {"Stop", "File details", "Back"});
        m.details.assign(labels.size(), asset.pack + " / " + asset.summary);
        break;
    }
    case Page::Recordings:
    case Page::Assets:
        m.recordings.clear();
        for (size_t i = 0; i < review.assets.size(); ++i) {
            const auto &asset = review.assets[i];
            if (page == Page::Recordings) {
                if (!vfs::FoldKey(asset.path).ends_with(".wav")) continue;
                m.recordings.push_back(int(i));
            }
            labels.push_back(Short(asset.path));
            m.details.push_back(asset.pack + " / " + asset.summary);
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

void ShowDetail(HomeFocus &focus,Order &labels,int row,std::string text) {
    auto &m=State();
    m.parent = m.page;
    m.detail_row = row;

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
}
} // namespace

void StopAudioPreview() { State().StopPreview(); }

void Open(HomeFocus &focus, std::vector<std::string> &labels) {
    auto &m = State();
    m.StopPreview();
    m.review = {};
    m.restart = false;
    loader::Close();
    try {
        if (datapacks::Root().empty()) throw std::runtime_error("Game data path unavailable.");
        m.draft = Discover(datapacks::manager::Directory());
        m.importable = !SafeMode() && !std::filesystem::exists(m.draft.directory) &&
                       std::filesystem::is_directory(m.draft.directory.parent_path() / "datapacks");
        loader::Open(m.draft);
        Show(Page::Main, focus, labels);
        std::fprintf(stderr, "mods: enabled=%zu disabled=%zu safe=%d\n",
                     m.draft.priority.size(), m.draft.disabled.size(), int(SafeMode()));
    } catch (const std::exception &error) {
        Show(Page::Error, focus, labels);
        m.status = error.what();
    }
}

bool IsLoader() {return State().page == Page::Main;}
void DrawLoader(gfx::TextureHandle logo) {
    const auto &m = State();
    loader::Draw(m.draft,m.review,m.importable,m.status,logo);
}

bool Step(HomeFocus &focus, std::vector<std::string> &labels, bool back, bool confirm) {
    auto &m = State();
    auto &draft = m.draft;
    const int row = focus.row;
    const bool last = row == int(labels.size()) - 1;
    try {
        if (m.reading.valid() && m.reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto track = m.reading.get();
            if (m.play_when_ready && m.page == Page::Listen) {
                m.play_when_ready = false;
                if (track) {
                    m.preview.Open(std::move(track));
                    m.preview.SetLoop(false);
                    m.preview.SetVolume(.65f, .65f);
                    m.preview.Play();
                    audio::DefaultMixer().AddStreamChannel(&m.preview, audio::Bus::Menu);
                    m.playing = true;
                    m.status = m.original ? "Playing original" : "Playing pack";
                    std::fprintf(stderr, "GeoraMod: audio preview %s\n", m.original ? "original" : "pack");
                } else m.status = "Cannot play this recording.";
            }
        }
        if (m.playing && m.preview.State() == audio::StreamState::Ended) {
            m.StopPreview();
            m.status.clear();
        }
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
                loader::Reviewed(m.review);
                Show(Page::Results, focus, labels);
            }
            return true;
        }
        if (m.page == Page::Main) {
            using loader::Action;
            auto action = loader::Run(draft,m.review,m.importable,m.status);
            if (action == Action::Close) {
                if (m.Dirty()) Show(Page::Discard,focus,labels);
                else { loader::Close(); m.review = {}; return false; }
            } else if (action == Action::Details) ShowDetail(focus,labels,0,loader::Details());
            else if (action == Action::Import) Show(Page::Import,focus,labels);
            else if (action == Action::Uploads) Show(Page::Uploads,focus,labels);
            else if (action == Action::DisableAll && !SafeMode()) Show(Page::Disable,focus,labels);
            else if (action == Action::Review || action == Action::Restart) {
                m.restart = action == Action::Restart;
                m.cancel = false;
                m.progress.phase = ScanProgress::Files;
                m.progress.done = 0;
                m.worker = std::async(std::launch::async, Validate, draft, datapacks::Base(), std::cref(m.cancel), &m.progress);
                Show(Page::Scanning,focus,labels);
            }
            return true;
        }
        if (m.page == Page::Disable && (back || confirm)) {
            if (!back && row == 1) {
                draft.DisableAll();
                m.review = {};
                loader::Open(draft);
            }
            Show(Page::Main,focus,labels);
            return true;
        }
        if (!back && !confirm) return true;
        if (m.page == Page::Listen) {
            m.StopPreview();
            const auto &asset = m.review.assets[m.asset_row];
            if (back || last) Show(m.audio_parent, focus, labels, m.audio_row);
            else if (row == int(labels.size()) - 2)
                ShowDetail(focus, labels, row, asset.pack + "\n" + asset.path + "\n" + asset.summary);
            else if (row == int(labels.size()) - 3) m.status.clear();
            else if (m.reading.valid()) m.status = "Finishing previous read. Try again shortly.";
            else {
                m.original = row == 1;
                m.reading = std::async(std::launch::async, game_audio::DecodePreview,
                                       m.original ? asset.original : asset.file);
                m.play_when_ready = true;
                m.status = "Loading audio...";
            }
            return true;
        }
        if ((m.page == Page::Recordings || m.page == Page::Assets) && !back && !last &&
            (m.page == Page::Recordings || vfs::FoldKey(m.review.assets[row].path).ends_with(".wav"))) {
            m.audio_parent = m.page;
            m.audio_row = row;
            m.asset_row = m.page == Page::Recordings ? m.recordings.at(row) : row;
            Show(Page::Listen, focus, labels);
            return true;
        }
        if (m.page == Page::Import) {
            if (back || !row) Show(Page::Main,focus,labels,6);
            else {
                m.cancel = false;
                m.importing = std::async(std::launch::async, ImportLegacy, draft.directory, std::cref(m.cancel));
                Show(Page::Importing,focus,labels);
            }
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
            ShowDetail(focus,labels,row,m.full[row]);
            return true;
        }
        if (m.page == Page::Discard) {
            if (!back && row == 1) { loader::Close(); m.review = {}; return false; }
            Show(Page::Main, focus, labels);
            return true;
        }
        if (back || last) {
            switch (m.page) {
            case Page::Error: return false;
            case Page::Conflicts: Show(Page::Results, focus, labels, 1); break;
            case Page::Issues: Show(Page::Results, focus, labels); break;
            case Page::Uploads: Show(Page::Main, focus, labels, 2); break;
            case Page::Items:
            case Page::Dependencies:
            case Page::Recordings:
            case Page::Assets: Show(Page::Results,focus,labels,m.result_row); break;
            case Page::PreviewPair:
                m.images = {};
                Show(Page::Assets,focus,labels,m.asset_row);
                break;
            case Page::Results: Show(Page::Main, focus, labels, 1); break;
            default: Show(Page::Main, focus, labels); break;
            }
            return true;
        }
        switch (m.page) {
        case Page::Results:
            m.result_row = row;
            if (row == 0) Show(Page::Issues, focus, labels);
            else if (row == 1) Show(Page::Conflicts, focus, labels);
            else if (row == m.audio_result) Show(Page::Recordings,focus,labels);
            else if (row == m.dependency_result) Show(Page::Dependencies,focus,labels);
            else if (row == int(labels.size())-3) Show(Page::Assets,focus,labels);
            else if (row == int(labels.size())-2) Show(Page::Items,focus,labels);
            else {
                Save(draft, m.review);
                if (row == m.restart_row) RequestRestart();
                Show(Page::Main, focus, labels);
                m.status = "Saved. Restart to apply the new order.";
                std::fprintf(stderr, "mods: saved %zu packs for next launch\n", draft.priority.size());
            }
            break;
        default: break;
        }
    } catch (const std::exception &error) {
        if (m.page == Page::Scanning || m.page == Page::Importing || m.page == Page::Results) Show(Page::Main, focus, labels, 1);
        if (m.page == Page::LoadingPreview) Show(Page::Assets,focus,labels,m.asset_row);
        m.status = error.what();
    }
    return true;
}

std::string Heading() {
    auto &m = State();
    switch (m.page) {
    case Page::Main: return SafeMode() ? "GeoraMod   /   Safe mode" : "GeoraMod";
    case Page::Disable: return "Disable all external packs?";
    case Page::Import: return "Import legacy content?";
    case Page::Importing: return "Copying content...";
    case Page::Dependencies: return "Dependencies";
    case Page::Assets: return "Asset previews";
    case Page::Recordings: return "Audio previews";
    case Page::Listen: return Short(m.review.assets[m.asset_row].path);
    case Page::Items: return "Item changes";
    case Page::LoadingPreview: return "Loading preview...";
    case Page::PreviewPair: return Short(m.review.assets[m.asset_row].path);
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
    case Page::Discard: return "Discard unsaved changes?";
    default: return "Cannot read GeoraMod";
    }
}

std::string Hint() {
    auto &m = State();
    if (!m.status.empty()) return m.status;
    switch (m.page) {
    case Page::Import: return "Keep originals. Copy folders and ZIPs once.";
    case Page::Importing: return m.cancel ? "Cancelling..." : "The original files stay in place.";
    case Page::Items: return m.full.empty() ? "No item table changes." : "Base values first. Select to inspect changes.";
    case Page::Assets: return m.full.empty() ? "No assets." : "Select a PNG or WAV to preview.";
    case Page::Recordings: return "Select a recording to listen.";
    case Page::Listen: return "Up to 12 seconds at menu volume.";
    case Page::Dependencies: return m.full.empty() ? "No declared dependencies." : "Select a requirement for details.";
    case Page::Main: return m.Dirty() ? "Unsaved. Validate and review to save." : "Changes take effect after restart.";
    case Page::Results: return m.review.errors.empty() ? "Higher priority files take precedence." : "Fix or disable invalid packs before saving.";
    case Page::Scanning:
        if (m.cancel) return "Cancelling...";
        switch (m.progress.phase.load()) {
        case ScanProgress::Headers: return "Checking original texture sizes...";
        case ScanProgress::Textures: return std::format("Checking new or changed textures   {} / {}", m.progress.done.load(), m.progress.total.load());
        case ScanProgress::Finishing: return "Finishing pack review...";
        default: return "Checking dependencies, audio and video...";
        }
    case Page::Conflicts: return m.details.empty() ? "No overlapping files." : "Priority preview. Texture decode can fall back.";
    case Page::Uploads: return m.details.empty() ? "No replacements uploaded yet." : "Source confirmed by the renderer.";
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
