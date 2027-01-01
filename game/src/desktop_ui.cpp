#include "object/dun/floor_snapshot.hpp"
#include "gfx/texture_init.hpp"
#include "common.h"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>
#include <sstream>
#include "home_releases.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "desktop_ui.hpp"
#include "audio/track_cache.hpp"
#include "mod_menu.hpp"
#include "developer.hpp"
#include "developer_menu.hpp"
#include "platform/pack_manager.hpp"
#include "platform/session.hpp"
#include "platform/native_updates.hpp"
#include "platform/home_music.hpp"
#include "platform/window.hpp"
#include "save_slots.hpp"
#include "mapselect.hpp"
#include "platform/legacy_encoding.hpp"
#include "render/renderer.hpp"
#include "ui/hud_anchor.hpp"
#include "ui/home_layout.hpp"
#include "ui/menu_layout.hpp"
#include "desktop_ui_state.hpp"
#include "font.hpp"
#include "gamepad.hpp"
#include "gamedata.hpp"
#include "gfx/gfx.hpp"
#include "mainloop.hpp"
#include "menu_mouse.hpp"
#include "menucommon.hpp"
#include "snd_mngr.hpp"
#include "title.hpp"
#include "menudraw.hpp"
#include "mglib.hpp"
#include "options/rows.hpp"
#include "options/screen.hpp"
#include "platform/player_profile.hpp"
#include "platform/discord_presence.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/imagefile.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/paths.hpp"
#include "text/lettering.hpp"
#include "text/title_lettering.hpp"
#include "object/world/upgrade_tracking.hpp"

#define WIN32_LEAN_AND_MEAN
#define RECT WindowsRect
#include <windows.h>
#undef RECT

namespace desktop_ui {
namespace {
QuitDialog quit_dialog;
SaveNotice save_notice;
gfx::TextureHandle home_logo = gfx::kNullTexture;
gfx::TextureHandle loader_logo = gfx::kNullTexture;
gfx::TextureHandle save_art = gfx::kNullTexture;
gfx::TextureHandle update_art = gfx::kNullTexture;
constexpr int update_size = 1254;
bool quit_failed = false;
bool home_confirmed = false;
bool restart_requested = false;

// Keep the original launcher's IPC for older and fallback packages.
// One 32-bit state (0 idle, 1 offered, 2 requested) and a 60-byte version.
// No file reads, network calls or installer paths in the frame loop.
class UpdateOffer {
    struct Packet { LONG state; char version[60]; };
    static_assert(sizeof(Packet) == 64);
    Packet *packet = nullptr;
public:
    UpdateOffer() {
        const char *name = std::getenv("DC2_UPDATE_SESSION");
        if (!name || !std::string_view(name).starts_with("Local\\ChronicleTwo.Update.")) return;
        HANDLE mapping = OpenFileMappingA(FILE_MAP_WRITE, FALSE, name);
        if (!mapping) return;
        packet = static_cast<Packet *>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Packet)));
        CloseHandle(mapping);
    }
    ~UpdateOffer() { if (packet) UnmapViewOfFile(packet); }
    bool Connected() const { return packet != nullptr; }
    bool Available() const {
        if (!packet) return dc2::updates::Get().Available();
        return packet && InterlockedCompareExchange(&packet->state, 1, 1) == 1;
    }
    std::string Version() const {
        if (!Available()) return {};
        if (!packet) return dc2::updates::Get().version;
        std::string value(packet->version, strnlen(packet->version, sizeof(packet->version)));
        if (value.find_first_not_of("0123456789.-abcdefghijklmnopqrstuvwxyz") != std::string::npos) return {};
        return value;
    }
    bool Request() {
        if (!packet) return dc2::updates::Request();
        return packet && InterlockedCompareExchange(&packet->state, 2, 1) == 1;
    }
    void Undo() {
        if (packet) InterlockedCompareExchange(&packet->state, 1, 2);
        else dc2::updates::Undo();
    }
};

UpdateOffer &Offer() {
    static UpdateOffer offer;
    return offer;
}

bool updating = false;

std::string UpdateQuestion() {
    const auto &v = dc2::updates::Get();
    if (v.phase=="offer") return "Download v" + v.version + "?";
    return (v.phase=="rollback" ? "Restore v" : "Install v") + Offer().Version() + " and restart?";
}
bool floor_selection_drawn = false;

bool CanOfferRestart() {
    const auto loop = GetNowLoopNo();
    return (loop == LOOP_TITLE || loop == LOOP_EDIT) && Offer().Available();
}

MenuMouseRect UpdateButton() {
    if (GetNowLoopNo() == LOOP_TITLE) return {.x = 12, .y = 10, .w = 228, .h = 52};
    return {.x = 266, .y = 384, .w = 228, .h = 52};
}

struct UpgradeRegion {
    std::string name;
    std::vector<upgrade_tracking::Entry> entries;
};

std::vector<UpgradeRegion> upgrade_regions;
bool upgrades_open = false;
bool upgrades_ready = false;
bool upgrade_hint = false;
int upgrade_region = 0;
int upgrade_row = 0;
int upgrade_first = 0;
constexpr int kUpgradeRows = 5;

std::set<int> seen_upgrades;
bool upgrade_notice_initialized = false;
double next_upgrade_poll = 0;
double upgrade_notice_until = 0;
int upgrade_notice_count = 0;

double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Text(const char *text, int x, int y, int size = 14, bool gold = false) {
    CFont font;
    font.SetDrawSize(size, size + 4);
    font.SetClearance(size, size + 5);
    font.SetFuchi(FUCHI_SHADOW_BLACK);
    font.SetColor(128, gold ? 108 : 128, gold ? 64 : 128, 128);
    font.DrawDirect(const_cast<char *>(text), x, y);
}

void UpgradeText(std::string text, int x, int y, int width, int size = 13, bool gold = false, bool right = false,
                 int alpha = 128) {
    CFont font;
    font.SetFuchi(right ? FUCHI_OUTLINE : FUCHI_SHADOW_BLACK);
    font.SetColor(128, gold ? 108 : 128, gold ? 64 : 128, alpha);
    font.SetDrawSize(size, size + 4);
    font.SetClearance(size, size + 4);
    int measured = 0;
    int height = 0;
    font.CalcDrawWH(text.data(), &measured, &height);
    if (measured > width) {
        const int fitted = std::max(1, size * width / measured);
        font.SetDrawSize(fitted, size + 4);
        font.SetClearance(fitted, size + 4);
        if (right) font.CalcDrawWH(text.data(), &measured, &height);
    }
    if (right) x += width - measured;
    font.DrawDirect(text.data(), x, y);
}

// The trim and paper come from the same original plate as the autosave notice.
void NotificationQuad(gfx::TextureHandle texture, float x, float y, float width, float height,
                      float u0, float v0, float u1, float v1, int alpha = 128) {
    gfx::Vertex2D v[4]{};
    for (int i = 0; i < 4; ++i) {
        v[i].x = x + ((i & 1) ? width : 0);
        v[i].y = y + ((i & 2) ? height : 0);
        v[i].u = (i & 1) ? u1 : u0;
        v[i].v = (i & 2) ? v1 : v0;
        std::fill_n(v[i].color, 3, 128);
        v[i].color[3] = std::clamp(alpha,0,128);
    }
    gfx::Draw2D(gfx::Primitive::TriangleStrip, v, {.texture = texture}, {.blend = true});
}

std::array<gfx::TextureHandle,2> mod_preview{gfx::kNullTexture,gfx::kNullTexture};

void ReleaseModPreview() {
    for (auto &texture : mod_preview)
        if (texture != gfx::kNullTexture) gfx::DestroyTexture(std::exchange(texture,gfx::kNullTexture));
}

void DrawModPreview(dc2::ui::Rect box, bool browse = false) {
    DrawHomeTitlePlate(box.x,box.y,box.w,box.h,"");
    const bool single = browse && developer::Image(0).caption.empty();
    const int width = single ? box.w-36 : 176;
    for (int i=single ? 1 : 0; i<2; ++i) {
        const int x = box.x + 18 + (single ? 0 : i*188), y = box.y + 48;
        const auto &image = browse ? developer::Image(i) : mods::Image(i);
        UpgradeText(i ? (browse ? developer::Detail(0) : mods::Detail(0)) : "Original",x,box.y+19,width,15,true);
        DrawMenuFillBox(x,y,width,182,96,15,11,9);
        auto &texture = mod_preview[i];
        if (texture == gfx::kNullTexture && !image.rgba.empty()) {
            const gfx::InitialMip base{image.width,image.height,image.rgba.data()};
            texture = gfx::CreateInitializedTexture({base.width,base.height},{&base,1},gfx::UploadTiming::Immediate);
        }
        if (texture != gfx::kNullTexture) {
            // Menu units have a 5:4 pixel aspect at the native title viewport.
            const float scale = std::min((width-6)*1.25f/image.width,176.0f/image.height);
            const float w = image.width*scale/1.25f, h = image.height*scale;
            NotificationQuad(texture,x+(width-w)/2,y+(182-h)/2,w,h,0,0,image.width,image.height);
        }
        UpgradeText(image.caption,x,box.y+240,width);
    }
}

void DrawUpdatePlate(float x, float y, const std::string &hint) {
    const auto box = UpdateButton();
    if (save_art != gfx::kNullTexture) {
        NotificationQuad(save_art, x, y, 17, box.h, 274, 156, 410, 562);
        NotificationQuad(save_art, x+17, y, box.w-32, box.h, 877, 156, 927, 562);
        NotificationQuad(save_art, x+box.w-15, y, 15, box.h, 1780, 156, 1898, 562);
    } else {
        DrawMenuFillBox(x, y, box.w, box.h, 116, 38, 29, 17);
    }
    const bool art = update_art != gfx::kNullTexture;
    if (art) NotificationQuad(update_art, x+9, y+2, 50, 50, 0, 0, update_size, update_size);
    const float left = x + (art ? 62 : 13);
    const float width = x + box.w - 13 - left;
    static constexpr dc2::text::LetteringStyle style{
        .typeface = dc2::font::Typeface::Message, .rim = 0.25f, .shadow_x = 0.8f, .shadow_y = 1.0f,
        .shadow_floor = 0.85f, .fill = 250, .dark = {20, 14, 10}};
    mgCDrawPrim ink;
    ink.Initialize(nullptr, nullptr);
    ink.AlphaBlendEnable(true);
    ink.DepthTestEnable(false);
    ink.ZMask(MG_Z_MASK_MASKED);
    const auto line = [&](const std::string &text, float baseline, float size, bool gold) {
        ink.Begin(MG_PRIM_SPRITE);
        ink.Color(128, gold ? 108 : 120, gold ? 64 : 101, 128);
        const float advance = dc2::text::LetteringAdvance(style.typeface, text);
        const float em = advance > 0 ? std::min(size, width / advance) : size;
        const bool drawn = dc2::text::DrawLettering(ink, style, text, left, y+baseline, em, size, 1, 1);
        ink.End();
        if (!drawn) UpgradeText(text, int(left), int(y+baseline-size), int(width), 11, gold);
    };
    const auto &v = dc2::updates::Get();
    line((v.phase=="rollback" ? "Restore ready  v" : v.Ready() ? "Update ready  v" : "Update available  v")
         + Offer().Version(), 22, 14, true);
    line(hint, 38, 13, false);
}

MenuMouseRect UpgradeRow(int row) {
    return {.x = 55, .y = 143.0f + row * 29, .w = 402, .h = 26};
}

constexpr MenuMouseRect upgrade_previous{.x = 55, .y = 100, .w = 28, .h = 25};
constexpr MenuMouseRect upgrade_next{.x = 429, .y = 100, .w = 28, .h = 25};
constexpr MenuMouseRect upgrade_hint_button{.x = 55, .y = 341, .w = 195, .h = 26};
constexpr MenuMouseRect upgrade_back{.x = 300, .y = 341, .w = 157, .h = 26};

void UpgradeButton(const MenuMouseRect &box, const std::string &label) {
    DrawMenuFillBox(box.x, box.y, box.w, box.h, 128, 62, 46, 27);
    UpgradeText(label, static_cast<int>(box.x) + 7, static_cast<int>(box.y) + 5, static_cast<int>(box.w) - 12, 12, true);
}

using dc2::ui::HomePanel;
const dc2::ui::HomeLayout &Layout(HomePanel panel, int count) {
    const gfx::UiAnchorScope scope({.layer = gfx::UiLayer::Menu});
    const auto extent = mgPortVisibleUiExtent(gfx::kMainTarget);
    const dc2::ui::Rect viewport{int(std::round(extent.left)), int(std::round(extent.top)),
                                 int(std::round(extent.right - extent.left)), int(std::round(extent.bottom - extent.top))};
    const auto offset = dc2::ui::MenuOffset("title", "buttons");
    using Key = std::array<int, 7>;
    const Key key{viewport.x, viewport.y, viewport.w, viewport.h, count, offset.x, offset.y};
    struct Cache { Key key{}; dc2::ui::HomeLayout layout; };
    static Cache panels[int(HomePanel::Dialog) + 1];
    auto &cache = panels[int(panel)];
    if (key != cache.key) {
        cache.layout = dc2::ui::LayoutHome(viewport, panel, count, offset.x, offset.y);
        cache.key = key;
    }
    return cache.layout;
}

MenuMouseRect Choice(bool quit) {
    if (dc2::session::active.home && GetNowLoopNo() == LOOP_TITLE) {
        const auto box = Layout(HomePanel::Dialog, 2).rows[quit];
        return {float(box.x), float(box.y), float(box.w), float(box.h)};
    }
    return {.x = mgScreenWidth / 2.0f + (quit ? 12.0f : -136.0f), .y = mgScreenHeight / 2.0f + 27.0f, .w = 124, .h = 30};
}
} // namespace

namespace {
HomeFocus focus;
enum class HomeView { Main, Load, Settings, Gameplay, Custom, Profile, Mods, Extras, Updates, Notes, Credits, Information, Music, Developer };
HomeView page = HomeView::Main;
enum MainRow { GameplayRow = 4, ProfileRow, ModsRow, QuitRow, InformationRow };
int last_main_row = 0;
int title_unlocks = 0;
int spheda_row = -1, race_row = -1;
struct Line { std::string text; bool heading; };
std::vector<Line> lines;
constexpr int lines_per_page = 12;
int first_line = 0;
std::string displayed_offer;
std::string displayed_phase, displayed_status;
bool manage_updates = false;

bool Document() { return page == HomeView::Notes || page == HomeView::Credits || page == HomeView::Updates; }

void Paragraph(const std::string &text, bool heading = false) {
    CFont font;
    font.SetDrawSize(13, 17);
    font.SetClearance(13, 17);
    std::string line, word;
    std::istringstream words(text);
    while (words >> word) {
        auto candidate = line.empty() ? word : line + " " + word;
        int width = 0, height = 0;
        font.CalcDrawWH(candidate.data(), &width, &height);
        if (width > 354 && !line.empty()) {
            lines.push_back({line, heading});
            line = word;
        } else line = std::move(candidate);
    }
    lines.push_back({line, heading});
}

void ReadDocument() {
    lines.clear();
    first_line = 0;
    if (page == HomeView::Updates) {
        displayed_offer = Offer().Version();
        const auto &v = dc2::updates::Get();
        displayed_phase = v.phase;
        displayed_status = v.message;
        Paragraph("Chronicle Two for Windows", true);
        Paragraph("Installed   v" + (v.current.empty() ? std::string(release_version) : v.current));
        Paragraph("");
        if (!v.phase.empty()) {
            Paragraph("Channel   " + v.channel, true);
            if (manage_updates) {
                Paragraph("Select Channel to cycle Stable, Playtest and Experimental.");
                Paragraph("");
                if (v.previous.empty()) Paragraph("No previous release is available.");
                else {
                    Paragraph("Restore v" + v.previous, true);
                    Paragraph("Prepare the previous build offline. Back up your saves before playing an older version.");
                }
            } else {
                Paragraph(v.message);
                if (v.phase=="offer" || v.Ready()) {
                    Paragraph(std::format("Version {}    {:.1f} MiB",v.version,v.mib), true);
                    for (const auto &note : v.notes) Paragraph(note);
                }
            }
        } else if (!displayed_offer.empty()) {
            Paragraph("Version " + displayed_offer + " is ready", true);
            Paragraph("Choose Update below to review and confirm the restart.");
        } else if (Offer().Connected()) {
            Paragraph("No update offered yet", true);
            Paragraph("The launcher will notify you when an update is ready.");
        } else {
            Paragraph("Standalone session", true);
            Paragraph("Install a signed playtest package to enable updates. Development builds stay separate.");
        }
    } else if (page == HomeView::Credits) {
        Paragraph("Dark Chronicle   /   Dark Cloud 2", true);
        Paragraph("Developed by LEVEL-5");
        Paragraph("Published by Sony Computer Entertainment");
        Paragraph("Chronicle Two and Kazarov", true);
        Paragraph("TheMoonPeople and the decompilation and native port contributors");
        Paragraph("Special thanks to Adubbz, carrdylan52, drkm9743 and SirFancyBacon");
        Paragraph("Windows edition", true);
        Paragraph("Peap and the Windows playtesters");
        Paragraph("Home music", true);
        Paragraph("Covers by Duhemsounds");
        Paragraph("Flower Garden, Fading Consciousness and Garden of Memories");
    } else {
        for (const auto &release : nlohmann::ordered_json::parse(release_history)) {
            Paragraph("Version " + release.at("version").get<std::string>(), true);
            for (const auto &[heading, paragraphs] : release.at("sections").items()) {
                Paragraph(heading, true);
                for (const auto &paragraph : paragraphs) Paragraph(paragraph.get<std::string>());
            }
            Paragraph("");
        }
        if (!lines.empty()) lines.pop_back();
    }
}
std::string feedback;
int preferred_language = 1;
bool discord_enabled = false;
std::vector<std::string> labels;
struct HomeSave {
    std::string filename, chapter, location, clock;
    bool ready;
};
std::vector<HomeSave> home_saves;

HomeSave DescribeSave(const SaveSlot &slot) {
    HomeSave row{slot.path.filename().string(), {}, {}, {}, slot.state == SaveSlotState::Ready};
    if (!row.ready) {
        row.location = SaveSlotStatus(slot.state);
        return row;
    }
    const auto &info = slot.info;
    // Match the retail save picker, including its persisted 50 Hz clock.
    const auto minutes = info.play_time / (50 * 60);
    row.clock = std::format("{}:{:02}", minutes / 60, minutes % 60);
    const int chapter = info.progress >= 4 ? info.progress - 2 : info.progress >= 2 ? 1 : 0;
    row.chapter = info.progress == 100 ? "Game Clear" : chapter == 0 ? "Prologue" :
                  std::format("Chapter {}", chapter);
    constexpr int dungeon_maps[] = {55, 57, 58, 64, 79, 97, 160};
    const bool dungeon = info.program_loop_no == LOOP_DUNGEON && info.dungeon_no >= 0 &&
                         info.dungeon_no < int(std::size(dungeon_maps));
    const int map = dungeon ? dungeon_maps[info.dungeon_no] : info.map_no == 41 ? 11 : info.map_no;
    if (const auto *name = map >= 0 && map < 256 ? GetMapTitle(map) : nullptr)
        row.location = legacy_encoding::ReadableText(name).value_or("");
    if (row.location.empty()) row.location = "Unknown location";
    if (dungeon && info.floor_id > 0) row.location += std::format("   /   Floor {}", info.floor_id);
    if (slot.new_game_plus && info.play_time == 0) row.location = "Prologue";
    return row;
}

const dc2::ui::HomeLayout &PageLayout() {
    if (Document() || (page == HomeView::Developer && (developer::ViewingPreview() || !developer::Panel().empty())) ||
        (page == HomeView::Mods && (mods::ViewingPreview() || mods::ViewingReport())))
        return Layout(HomePanel::Document, int(labels.size()));
    if (page == HomeView::Main) return Layout(HomePanel::Main, InformationRow);
    const auto panel = page == HomeView::Load ? HomePanel::Saves :
                       page == HomeView::Extras ? HomePanel::Extras : HomePanel::List;
    return Layout(panel, std::min(int(labels.size()), HomeFocus::visible));
}

dc2::ui::Rect HomeRow(int index) {
    if (page == HomeView::Main && index == InformationRow) return Layout(HomePanel::Information, 1).rows[0];
    return PageLayout().rows[index];
}

int VisibleRows() {
    return page == HomeView::Main ? InformationRow + 1 : HomeFocus::visible;
}

void RefreshChoices() {
    const auto &rules = balance::Get();
    if (page == HomeView::Gameplay) {
        labels = {"Balance     " + rules.preset,
                  rules.fast_fishing ? "Fast Fishing     On" : "Fast Fishing     Off",
                  rules.guaranteed_spheda ? "Guaranteed Spheda     On" : "Guaranteed Spheda     Off"};
        if (rules.preset == "Custom") labels.emplace_back("Custom rules");
        labels.emplace_back("Back");
    } else if (page == HomeView::Custom) {
        labels = {std::format("Fishing points     {}%", rules.fp_percent),
                  std::format("Lure multiplier     {}x", rules.lure_multiplier),
                  std::format("ABS growth     {}%", rules.abs_growth_percent),
                  rules.abs_overflow ? "Carry excess ABS     On" : "Carry excess ABS     Off", "Back"};
    } else if (page == HomeView::Profile) {
        constexpr const char *languages[] = {"Ask in game", "English", "French", "German", "Italian", "Spanish"};
        labels = {std::format("Language     {}", languages[preferred_language]), "Back up saves", "Title music",
                  discord_enabled ? "Discord Rich Presence     On" : "Discord Rich Presence     Off", "Back"};
    } else if (page == HomeView::Music) {
        labels = {"Download from MEGA", "Import local folder", "Back"};
        feedback = dc2::home_music::Status();
    }
}

void HomePage(HomeView view, int selected = 0) {
    page = view;
    feedback.clear();
    focus = {.row = selected};
    labels.clear();
    home_saves.clear();
    if (dc2::session::active.home) {
        constexpr const char *names[] = {"main", "load", "settings", "gameplay", "custom", "profile", "mods", "extras",
                                         "updates", "notes", "credits", "information", "music", "developer"};
        std::fprintf(stderr, "home: page=%s frame=%d ms=%llu\n", names[static_cast<int>(view)], int(mgPortFrameCount()), SDL_GetTicks());
    }
    if (view == HomeView::Main) {
        using namespace dc2::text;
        for (auto button : {TitleButton::NewGame, TitleButton::Continue, TitleButton::Extras, TitleButton::Options})
            labels.emplace_back(TitleButtonText(button));
        labels.insert(labels.end(), {"Gameplay", "Profile", "GeoraMod", std::string(TitleQuitText()), "Information"});
        if (selected != InformationRow) last_main_row = selected;
        return;
    }
    if (view == HomeView::Information) {
        labels = {"Updates", "Release Notes", "Credits", "Developer Mode", "Back"};
        return;
    }
    if (view == HomeView::Developer) {
        developer::Open(focus,labels);
        return;
    }
    if (view == HomeView::Extras) {
        spheda_row = race_row = -1;
        if (title_unlocks & OMAKE_ENABLE_DUNGEON) {
            spheda_row = int(labels.size());
            labels.emplace_back(dc2::text::TitleButtonText(dc2::text::TitleButton::SphedaPractice));
        }
        if (title_unlocks & OMAKE_ENABLE_GYORACE) {
            race_row = int(labels.size());
            labels.emplace_back(dc2::text::TitleButtonText(dc2::text::TitleButton::FreeRace));
        }
        if (labels.empty()) feedback = "Unlock minigames by progressing through the story.";
        labels.emplace_back("Back");
        focus.Move(selected, int(labels.size()));
        return;
    }
    if (Document()) {
        ReadDocument();
        const auto &v = dc2::updates::Get();
        if (view==HomeView::Updates && !v.phase.empty()) {
            if (v.Busy()) labels.emplace_back("Cancel");
            else if (manage_updates) {
                labels.emplace_back("Channel");
                if (!v.previous.empty()) labels.emplace_back("Restore");
            } else if (v.Ready()) labels = {v.phase=="rollback" ? "Restore" : "Install", "Discard"};
            else labels = {v.phase=="offer" ? "Download" : "Check", "Manage"};
            labels.emplace_back("Back");
            focus.row = int(labels.size())-1;
            return;
        }
        if (page == HomeView::Updates && !displayed_offer.empty()) labels.emplace_back("Update");
        if (int(lines.size()) > lines_per_page) labels = {"Previous", "Next"};
        labels.emplace_back("Back");
        focus.row = labels.size() == 1 ? 0 : 1;
        return;
    }
    if (view == HomeView::Mods) {
        mods::Open(focus, labels);
        return;
    }
    if (view == HomeView::Settings) {
        options::OpenFromHome();
        return;
    }
    if (view != HomeView::Load) {
        if (view == HomeView::Profile) {
            preferred_language = dc2::profile::Language();
            discord_enabled = dc2::profile::DiscordEnabled();
        }
        RefreshChoices();
        return;
    }
    const auto catalog = SaveSlotScan(true);
    for (const auto &slot : catalog.saves) {
        home_saves.push_back(DescribeSave(slot));
        std::string label = slot.autosave ? "Autosave" :
            std::format("Card {}   Slot {}", slot.second_card ? 2 : 1, slot.number + 1);
        if (slot.new_game_plus) label += "   NG+";
        labels.push_back(label);
    }
    labels.push_back(catalog.read_failed ? "Read failed - Back" : home_saves.empty() ? "No saves - Back" : "Back");
}

void ParentPage() {
    switch (page) {
    case HomeView::Load: HomePage(HomeView::Main, TITLE_MENU_CONTINUE); break;
    case HomeView::Settings: HomePage(HomeView::Main, TITLE_MENU_OPTION); break;
    case HomeView::Extras: HomePage(HomeView::Main, TITLE_MENU_OMAKE); break;
    case HomeView::Gameplay: HomePage(HomeView::Main, GameplayRow); break;
    case HomeView::Profile: HomePage(HomeView::Main, ProfileRow); break;
    case HomeView::Music: HomePage(HomeView::Profile, 2); break;
    case HomeView::Mods: HomePage(HomeView::Main, ModsRow); break;
    case HomeView::Developer: HomePage(HomeView::Information, 3); break;
    case HomeView::Information: HomePage(HomeView::Main, InformationRow); break;
    case HomeView::Updates: HomePage(HomeView::Information); break;
    case HomeView::Notes: HomePage(HomeView::Information, 1); break;
    case HomeView::Credits: HomePage(HomeView::Information, 2); break;
    case HomeView::Custom: HomePage(HomeView::Gameplay, 3); break;
    case HomeView::Main: break;
    }
}

void EditChoice(int direction, bool confirm) {
    using namespace dc2::profile;
    if (focus.row == int(labels.size()) - 1) {
        if (confirm) ParentPage();
        return;
    }
    if (page == HomeView::Profile) {
        if (focus.row == 0) {
            const int next = (preferred_language + direction + 6) % 6;
            if (SetLanguage(next)) {
                preferred_language = next;
                feedback = "Language saved. Restart to apply.";
            } else feedback = "Could not save language.";
        } else if (confirm && focus.row == 2) {
            HomePage(HomeView::Music);
            return;
        } else if (focus.row == 3) {
            if (SetDiscordEnabled(!discord_enabled)) {
                discord_enabled = !discord_enabled;
                if (!discord_enabled) discord_presence::Stop();
                feedback = discord_enabled ? "Restart to share activity with Discord." : "Discord sharing is off.";
            } else feedback = "Could not save Discord preference.";
        } else if (confirm && focus.row == 1) {
            feedback = BackupSaves() ? "Saved ZIP in profile backups." : "No saves or backup failed.";
        }
    } else {
        if (page == HomeView::Gameplay && focus.row == 3) {
            if (confirm) HomePage(HomeView::Custom);
            return;
        }
        constexpr BalanceField basic[] = {BalanceField::Preset, BalanceField::FastFishing, BalanceField::GuaranteedSpheda};
        constexpr BalanceField custom[] = {BalanceField::FishingPoints, BalanceField::Lure, BalanceField::AbsGrowth, BalanceField::Overflow};
        const auto field = page == HomeView::Custom ? custom[focus.row] : basic[focus.row];
        feedback = StepBalance(field, direction) ? "Saved for the next game." : "Could not save balance settings.";
    }
    RefreshChoices();
}
} // namespace

void ResetHome(int unlocks, bool return_to_extras) {
    mods::StopAudioPreview();
    title_unlocks = unlocks;
    home_confirmed = false;
    save_notice = {};
    upgrade_notice_initialized = false;
    upgrade_notice_until = next_upgrade_poll = 0;
    seen_upgrades.clear();
    upgrade_regions.clear();
    upgrades_open = false;
    quit_dialog = {};
    updating = false;
    if (dc2::dev::returning) HomePage(HomeView::Developer);
    else if (return_to_extras) HomePage(HomeView::Extras, focus.row);
    else HomePage(HomeView::Main, dc2::session::active.outcome == dc2::session::Outcome::LoadFailed ?
                                  TITLE_MENU_CONTINUE : TITLE_MENU_NEW_GAME);
}

void DrawLabStatus() {
    UpgradeText(dc2::dev::Banner(), 178, 14, 286, 12, true);
}

int HomeTitleSelection() { return page == HomeView::Main && !quit_dialog.open ? focus.row : -1; }

HomeAction RunHome() {
    using namespace dc2::session;
    if (page == HomeView::Music) feedback = dc2::home_music::Status();
    // Home owns its rectangles. A generic mouse-to-Cross translation would
    // otherwise confirm the focused row even when clicking outside the list.
    MenuMouseTake();
    MenuMouseClaimButtons(0);
    if (page == HomeView::Settings) {
        if (!options::RunFromHome()) ParentPage();
        return HomeAction::None;
    }
    if (RunQuit(true)) return HomeAction::None;
    const auto &mouse = MenuMouseTake();
    if (!focus.Released(!GamePad__2.GetPadOn() && !mouse.held)) return HomeAction::None;
    const int down = GamePad__2.GetPadDown();
    if (page == HomeView::Mods && mods::IsLoader()) {
        if (!mods::Step(focus,labels,false,false)) ParentPage();
        return HomeAction::None;
    }
    const int count = static_cast<int>(labels.size());
    const int direction = !!(down & PAD_DOWN) - !!(down & PAD_UP);
    const int previous = focus.row;
    if (page == HomeView::Main) {
        if (focus.row == InformationRow) {
            if (down & PAD_RIGHT) focus.row = last_main_row;
        } else if (down & PAD_LEFT) {
            last_main_row = focus.row;
            focus.row = InformationRow;
        } else {
            focus.row = std::clamp(MenuMouseWheelStep(focus.row, mouse.wheel, InformationRow) + direction, 0, int(QuitRow));
        }
    } else if (Document()) {
        if (page == HomeView::Updates) {
            const auto &v = dc2::updates::Get();
            if (displayed_offer != Offer().Version() || displayed_phase != v.phase) {
                HomePage(HomeView::Updates);
                return HomeAction::None;
            }
            if (displayed_status != v.message) ReadDocument();
        }
        const int last = std::max(0, int(lines.size()) - lines_per_page);
        const int old = first_line;
        first_line = std::clamp(MenuMouseWheelStep(first_line, mouse.wheel, last + 1) + direction, 0, last);
        if (old != first_line) MenuMouseCursorSound();
        focus.Move(focus.row + !!(down & PAD_RIGHT) - !!(down & PAD_LEFT), count);
    } else focus.Move(MenuMouseWheelStep(focus.row, mouse.wheel, count) + direction, count);
    bool click = false;
    if (mouse.pointing && (mouse.moved || (mouse.clicked & 1))) {
        for (int i = 0; i < VisibleRows() && focus.first + i < count; ++i) {
            if (!HomeRow(i).Contains(mouse.x, mouse.y)) continue;
            focus.row = focus.first + i;
            click = mouse.clicked & 1;
        }
    }
    const bool back = (down & (LanguageCode ? PAD_CIRCLE : PAD_CROSS)) || (mouse.clicked & 2);
    const bool confirm = click || (down & (LanguageCode ? PAD_CROSS : PAD_CIRCLE)) ||
                         (page == HomeView::Main && (down & PAD_START));
    if (back) MenuSePlay(SYSTEM_SE_CANCEL);
    else if (confirm) MenuSePlay(SYSTEM_SE_DECIDE);
    else if (previous != focus.row) MenuMouseCursorSound();
    if (page == HomeView::Developer) {
        if (!developer::Step(focus, labels, back, confirm, !!(down & PAD_RIGHT) - !!(down & PAD_LEFT)))
            ParentPage();
        if (!developer::ViewingPreview()) ReleaseModPreview();
        return HomeAction::None;
    }
    if (page == HomeView::Mods) {
        if (!mods::Step(focus, labels, back, confirm))
            ParentPage();
        if (!mods::ViewingPreview()) ReleaseModPreview();
        return HomeAction::None;
    }
    if (back) {
        if (page==HomeView::Updates && manage_updates) {
            manage_updates=false;
            HomePage(HomeView::Updates);
            return HomeAction::None;
        }
        if (page == HomeView::Main) return HomeAction::Title;
        if (page == HomeView::Load) std::fprintf(stderr, "home: load cancelled\n");
        ParentPage();
        return HomeAction::None;
    }
    if (page == HomeView::Music) {
        if (confirm && focus.row == 2) ParentPage();
        else if (confirm && WindowHandle() && !(SDL_GetWindowFlags(WindowHandle()) & SDL_WINDOW_HIDDEN)) {
            if (focus.row == 0) SDL_OpenURL("https://mega.nz/folder/Xax1nSaT#brhjNAdBY9nKETIDlY0_tQ");
            else dc2::home_music::Choose();
        }
        return HomeAction::None;
    }
    if (page == HomeView::Gameplay || page == HomeView::Custom || page == HomeView::Profile) {
        if (confirm || (down & (PAD_LEFT | PAD_RIGHT))) EditChoice((down & PAD_LEFT) ? -1 : 1, confirm);
        return HomeAction::None;
    }
    if (!confirm) return HomeAction::None;
    if (Document()) {
        if (page==HomeView::Updates && !dc2::updates::Get().phase.empty()) {
            const auto &v = dc2::updates::Get();
            if (focus.row==count-1) {
                if (!manage_updates) { ParentPage(); return HomeAction::None; }
                manage_updates=false;
            } else if (v.Busy()) dc2::updates::Cancel();
            else if (manage_updates) {
                manage_updates=false;
                if (!focus.row) dc2::updates::NextChannel();
                else dc2::updates::Restore();
            } else if (v.Ready() && !focus.row) {
                OpenQuit();
                updating=true;
                return HomeAction::None;
            } else if (focus.row && !v.Ready()) manage_updates=true;
            else if (v.phase=="offer") dc2::updates::Download();
            else dc2::updates::Check();
            HomePage(HomeView::Updates);
        } else if (focus.row == count - 1) ParentPage();
        else if (page == HomeView::Updates) {
            if (CanOfferRestart() && !displayed_offer.empty()) {
                OpenQuit();
                updating = true;
            }
        } else {
            first_line = std::clamp(first_line + (focus.row ? lines_per_page : -lines_per_page),
                                    0, int(lines.size()) - lines_per_page);
            std::fprintf(stderr, "home: document offset=%d\n", first_line);
        }
        return HomeAction::None;
    }
    active.outcome.reset();
    if (page == HomeView::Load) {
        if (focus.row == count - 1) ParentPage();
        else {
            if (!home_saves[focus.row].ready) {
                std::fprintf(stderr, "home: unavailable slot ignored\n");
                return HomeAction::None;
            }
            active.Select({home_saves[focus.row].filename});
            return HomeAction::Load;
        }
    } else if (page == HomeView::Extras) {
        if (focus.row == spheda_row) return HomeAction::Spheda;
        else if (focus.row == race_row) return HomeAction::FreeRace;
        else ParentPage();
    } else if (page == HomeView::Information) {
        if (focus.row == 0) HomePage(HomeView::Updates);
        else if (focus.row == 1) HomePage(HomeView::Notes);
        else if (focus.row == 2) HomePage(HomeView::Credits);
        else if (focus.row == 3) HomePage(HomeView::Developer);
        else ParentPage();
    } else if (focus.row == TITLE_MENU_NEW_GAME) return HomeAction::NewGame;
    else if (focus.row == TITLE_MENU_CONTINUE) HomePage(HomeView::Load);
    else if (focus.row == TITLE_MENU_OMAKE) HomePage(HomeView::Extras);
    else if (focus.row == TITLE_MENU_OPTION) HomePage(HomeView::Settings);
    else if (focus.row == GameplayRow) HomePage(HomeView::Gameplay);
    else if (focus.row == ProfileRow) HomePage(HomeView::Profile);
    else if (focus.row == ModsRow) HomePage(HomeView::Mods);
    else if (focus.row == InformationRow) HomePage(HomeView::Information);
    else {
        std::fprintf(stderr, "home: quit dialog\n");
        OpenQuit();
    }
    return HomeAction::None;
}

void DrawHomeMusic(float logo_visibility, int alpha) {
    if (!alpha) return;
    const auto &session = dc2::session::active;
    const auto request = session.home_track.lock();
    if (!request || !request->Get() || session.home_song.empty()) return;
    const gfx::UiAnchorScope anchor(dc2::ui::HudAnchor(dc2::ui::Anchor::BottomRight));
    // Follow the legal notice as it fades away under the title menu.
    const int offset = int(48 * logo_visibility);
    UpgradeText(session.home_song, -208, (session.home_artist.empty() ? -29 : -45) - offset, 194, 14, true, true, alpha);
    if (!session.home_artist.empty()) UpgradeText(session.home_artist, -208, -27 - offset, 194, 12, false, true, alpha);
}

// Fit the supplied logo between the left edge and the menu, above Information.
// The menu layer has different horizontal and vertical pixel scales.
static void DrawHomeLogo(int alpha) {
    if (home_logo == gfx::kNullTexture) return;
    const auto viewport = mgPortVisibleUiExtent(gfx::kMainTarget);
    const auto map = gfx::GetUiMapping(gfx::kMainTarget);
    if (map.scale_x <= 0 || map.scale_y <= 0) return;
    const float left = viewport.left + 20, right = HomeRow(0).x - 42.f;
    const float top = viewport.top + 16, bottom = HomeRow(InformationRow).y - 32.f;
    const float ratio = 1152.f * map.scale_y / (864.f * map.scale_x);
    const float w = std::min({right-left, (bottom-top)*ratio, 340.f});
    if (w <= 0) return;
    const float h = w / ratio;
    NotificationQuad(home_logo,(left+right-w)*.5f,(top+bottom-h)*.5f,w,h,0,0,1152,864,alpha);
}

void DrawHome(int alpha, bool interactive) {
    constexpr const char *headings[] = {"", "Continue", "Options", "Gameplay", "Custom rules", "Profile", "", "Extras",
                                        "Updates", "Release Notes", "Credits", "Information", "Title music"};
    if (quit_dialog.open) {
        DrawMenuFillBox(0, 0, mgScreenWidth, mgScreenHeight, 54, 0, 0, 0);
        const auto question = updating ? UpdateQuestion() : "Quit to desktop?";
        const auto prompt = Layout(HomePanel::Dialog, 2).heading;
        DrawHomeTitlePlate(prompt.x, prompt.y, prompt.w, prompt.h, question.c_str());
        for (bool yes : {false, true}) {
            const auto box = Choice(yes);
            DrawHomeTitlePlate(box.x, box.y, box.w, box.h, yes ? (updating ? "Update" : "Quit") : "Cancel");
        }
        const auto selected = Choice(quit_dialog.quit_selected);
        DrawTitleCursor(selected.x, selected.y + (selected.h - TitleMenuLayout::Height) / 2);
        if (quit_failed) Text("Could not close. Please try again.", mgScreenWidth / 2 - 106, mgScreenHeight / 2 + 72);
        return;
    }
    if (page == HomeView::Main) {
        if (alpha > 0) {
            DrawHomeLogo(alpha);
            for (int i = 0; i < int(labels.size()); ++i) {
                const auto box = HomeRow(i);
                DrawHomeTitlePlate(box.x, box.y, box.w, box.h, labels[i].c_str(), alpha);
            }
            const auto cursor = HomeRow(focus.row);
            DrawTitleCursor(cursor.x, cursor.y + (cursor.h - TitleMenuLayout::Height) / 2);
        }
        if (!interactive) return;
        if (dc2::session::active.outcome == dc2::session::Outcome::LoadFailed)
            UpgradeText("Save missing or invalid. Choose Continue to retry.", HomeRow(InformationRow).x, HomeRow(InformationRow).y - 30, 300);
        DrawQuit();
        return;
    }
    if (page == HomeView::Settings) {
        if (options::g_screen.open) options::Draw();
        return;
    }
    if (page == HomeView::Mods && mods::IsLoader()) {
        mods::DrawLoader(loader_logo);
        return;
    }
    DrawMenuFillBox(0, 0, mgScreenWidth, mgScreenHeight, 48, 0, 0, 0);
    const auto first = PageLayout().heading;
    const auto heading = page == HomeView::Developer ? developer::Heading() :
        page == HomeView::Mods ? mods::Heading() : std::string(headings[static_cast<int>(page)]);
    UpgradeText(heading, first.x + 10, first.y, first.w - 78, 20, true);
    if (Document()) {
        const auto box = PageLayout().body;
        DrawHomeTitlePlate(box.x, box.y, box.w, box.h, "");
        const int end = std::min(first_line + lines_per_page, int(lines.size()));
        for (int i = first_line; i < end; ++i) {
            const auto &line = lines[i];
            UpgradeText(line.text, box.x + 22, box.y + 18 + (i - first_line) * 20, box.w - 44, 13, line.heading);
        }
        if (int(lines.size()) > lines_per_page)
            UpgradeText(std::format("{}-{} / {}", first_line + 1, end, lines.size()), first.Right() - 108, first.y + 7, 100, 13, false, true);
    }
    if (page == HomeView::Developer && developer::ViewingPreview()) {
        DrawModPreview(PageLayout().body, true);
    } else if (page == HomeView::Developer && !developer::Panel().empty()) {
        const auto box = PageLayout().body;
        DrawHomeTitlePlate(box.x, box.y, box.w, box.h, "");
        int y = box.y + 21;
        for (const auto &line : developer::Panel()) {
            const bool accent = line.ends_with("(ms)") || line == "Source" || line.starts_with("Controller   /") || y == box.y + 21;
            if (accent && y != box.y + 21) y += 10;
            UpgradeText(line, box.x + 24, y, box.w - 48, 16, accent);
            y += 24;
        }
    } else if (page == HomeView::Developer) {
        const auto footer = PageLayout().footer;
        UpgradeText(developer::Detail(focus.row), footer.x - 34, footer.y + 4, 400, 13, true);
        UpgradeText(developer::Hint(), footer.x - 34, footer.y + 26, 400);
    } else if (page == HomeView::Mods && mods::ViewingPreview()) {
        DrawModPreview(PageLayout().body);
    } else if (page == HomeView::Mods && mods::ViewingReport()) {
        const auto box = PageLayout().body;
        DrawHomeTitlePlate(box.x,box.y,box.w,box.h,"");
        int y = box.y + 21;
        for (const auto &line : mods::ReportLines()) {
            UpgradeText(line,box.x+24,y,box.w-48,16,y == box.y+21 || line == "Base  >  Mod");
            y += 24;
        }
    } else if (page == HomeView::Mods) {
        const auto footer = PageLayout().footer;
        UpgradeText(mods::Detail(focus.row), footer.x - 34, footer.y + 4, 400, 13, true);
        UpgradeText(mods::Hint(), footer.x - 34, footer.y + 26, 400);
    }
    if (int(labels.size()) > VisibleRows())
        UpgradeText(std::format("{} / {}", focus.row + 1, labels.size()), first.Right() - 65, first.y + 7, 60);
    for (int i = 0; i < VisibleRows() && focus.first + i < int(labels.size()); ++i) {
        const auto box = HomeRow(i);
        const int index = focus.first + i;
        if (page == HomeView::Load && index < int(home_saves.size())) {
            const auto &save = home_saves[index];
            DrawHomeTitlePlate(box.x, box.y, box.w, box.h, "");
            const int x = box.x + 18, y = box.y + 6;
            UpgradeText(labels[index], x, y, 172, 14, true);
            UpgradeText(save.chapter, x + 180, y, 118, 14, true);
            UpgradeText(save.clock, x + 308, y, 56, 14);
            UpgradeText(save.location, x, y + 18, 364, 14);
        } else {
            DrawHomeTitlePlate(box.x, box.y, box.w, box.h, labels[index].c_str());
        }
    }
    const auto selected = HomeRow(focus.row - focus.first);
    DrawTitleCursor(selected.x, selected.y + (selected.h - TitleMenuLayout::Height) / 2);
    if (!feedback.empty()) UpgradeText(feedback, PageLayout().footer.x + 8, PageLayout().footer.y + 6, 320);
}

void RequestRestart() { restart_requested = true; }

bool RestartRequested() { return restart_requested; }

bool CanQuit() { return !options::kAppPage; }

bool HomeConfirmed() { return home_confirmed; }

static bool ReturningToHome() {
    return dc2::session::active.home && GetNowLoopNo() != LOOP_TITLE && !updating;
}

void OpenQuit() {
    updating = false;
    quit_failed = false;
    quit_dialog.Step(CanQuit(), false, true, false, false);
}

bool RunQuit(bool enabled) {
    enabled = enabled && CanQuit();
    const auto &mouse = MenuMouseTake();
    const bool left = mouse.pointing && (mouse.clicked & 1) != 0;
    if (dc2::session::active.home && enabled && mouse.clicked)
        std::fprintf(stderr, "home: mouse=%u loop=%d x=%.0f y=%.0f frame=%d\n",
                     mouse.clicked, GetNowLoopNo(), mouse.x, mouse.y, int(mgPortFrameCount()));
    const auto down = GamePad__2.GetPadDown();
    const int confirm = LanguageCode > 0 ? PAD_CROSS : PAD_CIRCLE;
    const int cancel = LanguageCode > 0 ? PAD_CIRCLE : PAD_CROSS;
    const int shortcut = GetNowLoopNo() == LOOP_TITLE ? PAD_SQUARE : PAD_SELECT;
    const bool show_offer = !dc2::session::active.home || GetNowLoopNo() != LOOP_TITLE || page == HomeView::Main;
    const bool request = enabled && show_offer && !quit_dialog.open && !quit_dialog.draining && CanOfferRestart() &&
                         ((down & shortcut) || (left && UpdateButton().Contains(mouse.x, mouse.y)));
    if (request) {
        updating = true;
        quit_failed = false;
    }
    int choice = -1;
    if (quit_dialog.open && left) {
        if (Choice(false).Contains(mouse.x, mouse.y)) {
            choice = 0;
        } else if (Choice(true).Contains(mouse.x, mouse.y)) {
            choice = 1;
        }
    }
    const bool returning = quit_dialog.open && ReturningToHome();
    const auto result = quit_dialog.Step(enabled, GamePad__2.GetPadOn() == 0 && mouse.held == 0,
                                         request, (down & confirm) != 0, (down & cancel) != 0 || (mouse.clicked & 2) != 0,
                                         (down & PAD_RIGHT) != 0 ? 1 : (down & PAD_LEFT) != 0 ? -1 : 0, choice);
    if (returning && !quit_dialog.open) std::fprintf(stderr, "home: return cancelled\n");
    if (!quit_dialog.open) updating = false;
    if (result == QuitResult::Quit) {
        if (updating && dc2::updates::Get().phase=="offer") {
            dc2::updates::Download();
            updating=false;
            quit_dialog = {};
            if (GetNowLoopNo()==LOOP_TITLE) HomePage(HomeView::Updates);
            return true;
        }
        if (updating && (!CanOfferRestart() || !Offer().Request())) {
            quit_failed = true;
            return true;
        }
        if (ReturningToHome()) {
            std::fprintf(stderr, "home: confirmed frame=%d ms=%llu\n", int(mgPortFrameCount()), SDL_GetTicks());
            home_confirmed = true;
            quit_dialog = {};
            return true;
        }
        SDL_Event event{};
        event.type = SDL_EVENT_QUIT;
        if (GetNowLoopNo() == LOOP_TITLE) std::fprintf(stderr, "session: title quit confirmed\n");
        quit_failed = !SDL_PushEvent(&event);
        if (updating && quit_failed) Offer().Undo();
    }
    return result != QuitResult::Pass;
}

void DrawQuit() {
    if (!quit_dialog.visible || upgrades_open) return;
    if (!quit_dialog.open) {
        if (!CanOfferRestart()) return;
        const auto box = UpdateButton();
        const auto key = options::ButtonName(GetNowLoopNo() == LOOP_TITLE ? "square" : "select", ConfigGet());
        DrawUpdatePlate(box.x, box.y, key + (dc2::updates::Get().phase=="offer" ? "   Download update" : "   Update and restart"));
        return;
    }
    const int cx = mgScreenWidth / 2;
    const int cy = mgScreenHeight / 2;
    DrawMenuFillBox(static_cast<float>(cx - 218), static_cast<float>(cy - 58), 436, 124, 124, 38, 29, 17);
    if (updating) UpgradeText(UpdateQuestion(), cx - 206, cy - 46, 412, 17, true);
    else if (ReturningToHome()) Text("Return to Home?", cx - 104, cy - 46, 18, true);
    else Text("Quit to desktop?", cx - 104, cy - 46, 18, true);
    Text(quit_failed ? "Could not close. Please try again." : "Progress since your last save will be lost.", cx - 206, cy - 12, 12);
    for (int i = 0; i < 2; ++i) {
        const bool selected = quit_dialog.quit_selected == (i == 1);
        const auto rect = Choice(i == 1);
        DrawMenuFillBox(rect.x, rect.y, rect.w, rect.h, 128, selected ? 108 : 56, selected ? 83 : 43, 28);
        Text(i == 1 ? (updating ? "Update" : ReturningToHome() ? "Home" : "Quit") : "Cancel", static_cast<int>(rect.x) + 22, static_cast<int>(rect.y) + 5, 14, selected);
    }
}

void OpenUpgrades() {
    upgrade_regions.clear();
    for (auto &entry : upgrade_tracking::Available()) {
        auto region = std::ranges::find(upgrade_regions, entry.region, &UpgradeRegion::name);
        if (region == upgrade_regions.end()) {
            upgrade_regions.push_back({entry.region, {}});
            region = upgrade_regions.end() - 1;
        }
        region->entries.push_back(std::move(entry));
    }
    upgrades_open = true;
    upgrades_ready = false;
    upgrade_hint = false;
    upgrade_region = upgrade_row = upgrade_first = 0;
}

bool UpgradesOpen() { return upgrades_open; }

bool RunUpgrades(bool enabled) {
    if (!enabled) {
        upgrades_open = false;
    }
    if (!upgrades_open) {
        return false;
    }
    const auto &mouse = MenuMouseTake();
    if (!upgrades_ready) {
        upgrades_ready = GamePad__2.GetPadOn() == 0 && mouse.held == 0;
        return true;
    }
    const auto down = GamePad__2.GetPadDown();
    const bool click = mouse.pointing && (mouse.clicked & 1) != 0;
    const auto hit = [&](const MenuMouseRect &box) { return click && box.Contains(mouse.x, mouse.y); };
    const int cancel = LanguageCode > 0 ? PAD_CIRCLE : PAD_CROSS;
    const int decide = LanguageCode > 0 ? PAD_CROSS : PAD_CIRCLE;
    if ((down & cancel) != 0 || (mouse.clicked & 2) != 0 || hit(upgrade_back)) {
        upgrades_open = false;
        return true;
    }
    if (upgrade_regions.empty()) {
        return true;
    }
    const int region_change = ((down & PAD_RIGHT) != 0 || hit(upgrade_next)) -
                              ((down & PAD_LEFT) != 0 || hit(upgrade_previous));
    const int region = std::clamp(upgrade_region + region_change, 0, static_cast<int>(upgrade_regions.size()) - 1);
    if (region != upgrade_region) {
        upgrade_region = region;
        upgrade_row = upgrade_first = 0;
        upgrade_hint = false;
        return true;
    }
    const int count = static_cast<int>(upgrade_regions[upgrade_region].entries.size());
    const int direction = ((down & PAD_DOWN) != 0 || mouse.wheel < 0) -
                          ((down & PAD_UP) != 0 || mouse.wheel > 0);
    int selected = std::clamp(upgrade_row + direction, 0, count - 1);
    for (int row = 0; row < kUpgradeRows && upgrade_first + row < count; ++row) {
        if (hit(UpgradeRow(row))) {
            selected = upgrade_first + row;
            break;
        }
    }
    if (selected != upgrade_row) {
        upgrade_row = selected;
        upgrade_first = std::clamp(upgrade_first, std::max(0, selected - kUpgradeRows + 1), selected);
        upgrade_hint = false;
    }
    if ((down & decide) != 0 || hit(upgrade_hint_button)) {
        upgrade_hint = !upgrade_hint;
    }
    return true;
}

void DrawUpgrades() {
    if (!upgrades_open) {
        return;
    }
    gfx::UiAnchorScope anchor(gfx::UiAnchor{});
    ResetMenuScissor();
    DrawMenuFillBox(38, 64, 436, 319, 128, 106, 80, 46);
    DrawMenuFillBox(40, 66, 432, 315, 128, 29, 22, 17);
    UpgradeText("Permanent Upgrades", 55, 75, 402, 17, true);
    UpgradeButton(upgrade_back, "Back  " + options::ButtonName(LanguageCode > 0 ? "circle" : "cross", ConfigGet()));
    if (upgrade_regions.empty()) {
        UpgradeText("No unclaimed upgrades are available.", 55, 124, 402);
        return;
    }
    const auto &region = upgrade_regions[upgrade_region];
    if (upgrade_region > 0) {
        UpgradeButton(upgrade_previous, "<");
    }
    if (upgrade_region + 1 < static_cast<int>(upgrade_regions.size())) {
        UpgradeButton(upgrade_next, ">");
    }
    UpgradeText(std::format("{}  |  {} unclaimed", region.name, region.entries.size()), 90, 105, 330, 13, true);
    for (int row = 0; row < kUpgradeRows && upgrade_first + row < static_cast<int>(region.entries.size()); ++row) {
        const int index = upgrade_first + row;
        const auto box = UpgradeRow(row);
        const bool selected = index == upgrade_row;
        DrawMenuFillBox(box.x, box.y, box.w, box.h, 128, selected ? 62 : 43, selected ? 45 : 32, 23);
        const char *name = GetItemMessage(region.entries[index].item);
        UpgradeText(std::format("{}. {}", index + 1, name != nullptr ? name : "Permanent upgrade"),
                    63, static_cast<int>(box.y) + 5, 386, 13, selected);
    }
    if (upgrade_hint) {
        UpgradeText(region.entries[upgrade_row].location, 55, 303, 402, 13, true);
    }
    UpgradeButton(upgrade_hint_button, std::string(upgrade_hint ? "Hide location  " : "Show location  ") +
                  options::ButtonName(LanguageCode > 0 ? "cross" : "circle", ConfigGet()));
}

// The picker can be reached from a town or between dungeon floors. Only
// trust a picker drawn this frame, never a leftover menu mode or pointer.
void FloorSelectionDrawn() { floor_selection_drawn = true; }

void StepUpgradeNotice(bool in_game) {
    static UpdateNotice update;
    static std::string last_phase;
    if (last_phase != dc2::updates::Get().phase) {
        last_phase = dc2::updates::Get().phase;
        update = {};
    }
    const bool picker = std::exchange(floor_selection_drawn, false);
    const bool visible = in_game && Offer().Available() &&
                         (picker || (GetNowLoopNo() == LOOP_EDIT && PortTownFieldControl()));
    if (const float progress = update.Step(visible, Now()); progress > 0) {
        const auto corner = picker ? dc2::ui::Anchor::TopRight : dc2::ui::Anchor::TopLeft;
        gfx::UiAnchorScope anchor(dc2::ui::HudAnchor(corner));
        const float width = UpdateButton().w;
        const float x = picker ? std::lerp(0.0f, -width-12, progress) : std::lerp(-width, 12.0f, progress);
        DrawUpdatePlate(x, picker ? 12 : 92, picker ? "Update from the title menu" :
                        last_phase=="offer" ? "Pause to download" : "Pause to update and restart");
    }

    if (!in_game) {
        if (upgrade_notice_initialized) {
            seen_upgrades.clear();
            upgrade_notice_initialized = false;
        }
        next_upgrade_poll = upgrade_notice_until = 0;
        return;
    }
    const double now = Now();
    if (now >= next_upgrade_poll) {
        next_upgrade_poll = now + 1.0;
        int newly_available = 0;
        for (const auto &entry : upgrade_tracking::Available()) {
            if (seen_upgrades.insert(entry.id).second) {
                ++newly_available;
            }
        }
        if (upgrade_notice_initialized && newly_available > 0) {
            upgrade_notice_count = newly_available;
            upgrade_notice_until = now + 4.0;
        }
        upgrade_notice_initialized = true;
    }
    if (const auto message = dc2::floor::BackNotice(); !message.empty() && !upgrades_open) {
        gfx::UiAnchorScope anchor(dc2::ui::HudAnchor(dc2::ui::Anchor::BottomCenter));
        constexpr auto box = dc2::ui::AtViewportAnchor({425, 43}, dc2::ui::Anchor::BottomCenter, 0, -79);
        DrawMenuFillBox(box.x, box.y, box.w, box.h, 112, 38, 29, 17);
        UpgradeText(message, box.x + 8, box.y + 4, box.w - 16, 13, true);
        UpgradeText(dc2::floor::GateLocked() ? "Defeat monsters to find the Back Room Key" :
                    !dc2::floor::NearEntrance() ? "Return to the cyan exit" :
                    "Press " + options::ButtonName("square", ConfigGet()) +
                    (dc2::floor::BackFloor() ? " to return to the main floor" : " to choose the Back Room Key"),
                    box.x + 8, box.y + 22, box.w - 16, 11);
    }
    if (now < upgrade_notice_until && !upgrades_open) {
        gfx::UiAnchorScope anchor(dc2::ui::HudAnchor(dc2::ui::Anchor::TopRight));
        constexpr auto notice = dc2::ui::AtViewportAnchor({226, 44}, dc2::ui::Anchor::TopRight, -12, 66);
        DrawMenuFillBox(notice.x, notice.y, notice.w, notice.h, 112, 38, 29, 17);
        UpgradeText(upgrade_notice_count == 1 ? "Permanent upgrade available" :
                    std::format("{} permanent upgrades available", upgrade_notice_count), notice.x + 8, notice.y + 4, notice.w - 17, 13, true);
        UpgradeText("Pause menu: Upgrades", notice.x + 8, notice.y + 23, notice.w - 17, 10);
    }
}

void AutosaveCompleted(bool success) { save_notice.Complete(success, Now()); }

void LoadAutosaveArt() {
    const auto load = [](const char *file, int w, int h) {
        std::vector<uint8_t> pixels;
        int width = 0, height = 0;
        if (!imagefile::LoadPng(PathsExecutable().parent_path() / "notifications" / file, width, height, pixels) ||
            width != w || height != h) return gfx::kNullTexture;
        const gfx::InitialMip base{uint32_t(width), uint32_t(height), pixels.data()};
        return gfx::CreateInitializedTexture({base.width, base.height}, {&base, 1}, gfx::UploadTiming::Immediate);
    };
    if (home_logo == gfx::kNullTexture && std::getenv("DC2_NATIVE_HOME")) home_logo = load("chronicle2.png",1152,864);
    if (loader_logo == gfx::kNullTexture) loader_logo = load("georamod.png",128,128);
    if (save_art == gfx::kNullTexture) save_art = load("autosave.png", 2172, 724);
    if (update_art == gfx::kNullTexture && (std::getenv("DC2_NATIVE_HOME") || std::getenv("DC2_UPDATE_SESSION")))
        update_art = load("update.png", update_size, update_size);
}

void ReleaseAutosaveArt() {
    mods::StopAudioPreview();
    if (home_logo != gfx::kNullTexture) gfx::DestroyTexture(std::exchange(home_logo,gfx::kNullTexture));
    if (loader_logo != gfx::kNullTexture) gfx::DestroyTexture(std::exchange(loader_logo,gfx::kNullTexture));
    ReleaseModPreview();
    if (update_art != gfx::kNullTexture) gfx::DestroyTexture(std::exchange(update_art, gfx::kNullTexture));
    if (save_art != gfx::kNullTexture) gfx::DestroyTexture(std::exchange(save_art, gfx::kNullTexture));
}

void DrawAutosave(const SaveNotice &notice, double now) {
    const float visible = notice.VisibleFraction(now);
    if (visible <= 0) return;
    constexpr auto corner = dc2::ui::Anchor::BottomRight;
    const gfx::UiAnchorScope anchor(dc2::ui::HudAnchor(corner));
    constexpr int width = 146, height = 44, margin = 10;
    constexpr auto plate = dc2::ui::AtViewportAnchor({width, height}, corner, -margin, -margin);
    const float x = std::lerp(0.0f, float(plate.x), visible);
    const int y = plate.y;
    if (save_art != gfx::kNullTexture) {
        // Preserve the book and both frame ends. Stretch the unlettered middle
        // of the supplied plate so status text can report either write outcome.
        const auto strip = [&](float left, float right, float u0, float u1) {
            NotificationQuad(save_art, x+left, y, right-left, height, u0, 156, u1, 562);
        };
        strip(0, 55, 274, 877);
        strip(55, 135, 877, 927);
        strip(135, width, 1780, 1898);
    } else {
        DrawMenuFillBox(x, y, width, height, 122, 54, 37, 27);
    }
    const bool saved = notice.At(now) == SaveResult::Saved;
    const char *label = saved ? "Autosaved" : "Autosave failed";
    static constexpr dc2::text::LetteringStyle style{
        .typeface = dc2::font::Typeface::Message, .rim = 0.25f, .shadow_x = 0.8f, .shadow_y = 1.0f,
        .shadow_floor = 0.85f, .fill = 250, .dark = {20, 14, 10}};
    mgCDrawPrim ink;
    ink.Initialize(nullptr, nullptr);
    ink.AlphaBlendEnable(true);
    ink.DepthTestEnable(false);
    ink.ZMask(MG_Z_MASK_MASKED);
    ink.Begin(MG_PRIM_SPRITE);
    ink.Color(128, saved ? 120 : 92, saved ? 101 : 65, 128);
    const float advance = dc2::text::LetteringAdvance(style.typeface, label);
    const float em = advance > 0 ? std::min(18.0f, 78.0f / advance) : 18.0f;
    const bool drawn = dc2::text::DrawLettering(ink, style, label, x + 96, y + 29, em, 18, 1, 1,
                                                dc2::text::LetteringAlign::InkCentre);
    ink.End();
    if (!drawn) {
        UpgradeText(label, static_cast<int>(x + 55), static_cast<int>(y + 12), 80, 15, !saved);
    }
}

void DrawAutosave() { DrawAutosave(save_notice, Now()); }
} // namespace desktop_ui
