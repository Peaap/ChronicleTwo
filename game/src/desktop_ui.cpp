#include "object/dun/floor_snapshot.hpp"
#include "gfx/texture_init.hpp"
#include "common.h"

#include <SDL3/SDL.h>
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
#include "platform/session.hpp"
#include "save_slots.hpp"
#include "mapselect.hpp"
#include "platform/legacy_encoding.hpp"
#include "render/renderer.hpp"
#include "ui/hud_anchor.hpp"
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
#include "platform/gameplay_balance.hpp"
#include "platform/imagefile.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/paths.hpp"
#include "text/lettering.hpp"
#include "object/world/upgrade_tracking.hpp"

#define WIN32_LEAN_AND_MEAN
#define RECT WindowsRect
#include <windows.h>
#undef RECT

namespace desktop_ui {
namespace {
QuitDialog quit_dialog;
SaveNotice save_notice;
gfx::TextureHandle save_art = gfx::kNullTexture;
gfx::TextureHandle update_art = gfx::kNullTexture;
constexpr int update_size = 1254;
bool quit_failed = false;
bool home_confirmed = false;
bool restart_requested = false;

// The packaged launcher owns this session and the signed update plan.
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
    bool Available() const {
        return packet && InterlockedCompareExchange(&packet->state, 1, 1) == 1;
    }
    std::string Version() const {
        if (!Available()) return {};
        std::string value(packet->version, strnlen(packet->version, sizeof(packet->version)));
        if (value.find_first_not_of("0123456789.-abcdefghijklmnopqrstuvwxyz") != std::string::npos) return {};
        return value;
    }
    bool Request() {
        return packet && InterlockedCompareExchange(&packet->state, 2, 1) == 1;
    }
    void Undo() { InterlockedCompareExchange(&packet->state, 1, 2); }
};

UpdateOffer &Offer() {
    static UpdateOffer offer;
    return offer;
}

bool updating = false;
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
                      float u0, float v0, float u1, float v1) {
    gfx::Vertex2D v[4]{};
    for (int i = 0; i < 4; ++i) {
        v[i].x = x + ((i & 1) ? width : 0);
        v[i].y = y + ((i & 2) ? height : 0);
        v[i].u = (i & 1) ? u1 : u0;
        v[i].v = (i & 2) ? v1 : v0;
        std::fill_n(v[i].color, 4, 128);
    }
    gfx::Draw2D(gfx::Primitive::TriangleStrip, v, {.texture = texture}, {.blend = true});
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
    line("Update available  v" + Offer().Version(), 22, 14, true);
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

MenuMouseRect Choice(bool quit) {
    return {.x = mgScreenWidth / 2.0f + (quit ? 12.0f : -136.0f), .y = mgScreenHeight / 2.0f + 27.0f, .w = 124, .h = 30};
}
} // namespace

namespace {
HomeFocus focus;
enum class HomeView { Main, Load, Settings, Gameplay, Custom, Profile, Mods, Extras };
HomeView page = HomeView::Main;
std::string feedback;
int preferred_language = 1;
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

MenuMouseRect HomeRow(int index) {
    if (page == HomeView::Main) {
        const auto r = HomeTitleLayout.Row(mgScreenWidth, index);
        return {float(r.x), float(r.y), float(r.w), float(r.h)};
    }
    if (page == HomeView::Extras)
        return {mgScreenWidth / 2.0f - 123, 126.0f + index * 58, 246, 54};
    if (page == HomeView::Load)
        return {mgScreenWidth / 2.0f - 200, 74.0f + index * 54, 400, 52};
    return {mgScreenWidth / 2.0f - 166, 104.0f + index * 42, 332, 40};
}

int VisibleRows() {
    return page == HomeView::Main ? HomeTitleLayout.Rows() : HomeFocus::visible;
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
        labels = {std::format("Language     {}", languages[preferred_language]), "Back up saves", "Back"};
    }
}

void HomePage(HomeView view, int selected = 0) {
    page = view;
    feedback.clear();
    focus = {.row = selected};
    labels.clear();
    home_saves.clear();
    if (dc2::session::active.home) {
        constexpr const char *names[] = {"main", "load", "settings", "gameplay", "custom", "profile", "mods", "extras"};
        std::fprintf(stderr, "home: page=%s frame=%d\n", names[static_cast<int>(view)], int(mgPortFrameCount()));
    }
    if (view == HomeView::Main) {
        // The title atlas supplies the localized labels.
        labels.resize(HomeTitleLayout.Rows());
        return;
    }
    if (view == HomeView::Extras) {
        labels = {"Gameplay", "Profile", "Mods and datapacks", "Back"};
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
        if (view == HomeView::Profile) preferred_language = dc2::profile::Language();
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
    case HomeView::Gameplay: HomePage(HomeView::Extras); break;
    case HomeView::Profile: HomePage(HomeView::Extras, 1); break;
    case HomeView::Mods: HomePage(HomeView::Extras, 2); break;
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
        } else if (confirm) {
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

void ResetHome() {
    home_confirmed = false;
    save_notice = {};
    upgrade_notice_initialized = false;
    upgrade_notice_until = next_upgrade_poll = 0;
    seen_upgrades.clear();
    upgrade_regions.clear();
    upgrades_open = false;
    quit_dialog = {};
    updating = false;
    HomePage(HomeView::Main);
}

int HomeTitleSelection() { return page == HomeView::Main && !quit_dialog.open ? focus.row : -1; }

HomeAction RunHome() {
    using namespace dc2::session;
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
    const int count = static_cast<int>(labels.size());
    const int direction = !!(down & PAD_DOWN) - !!(down & PAD_UP);
    const int previous = focus.row;
    focus.Move(MenuMouseWheelStep(focus.row, mouse.wheel, count) + direction, count);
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
    if (page == HomeView::Mods) {
        if (!mods::Step(focus, labels, back, confirm, !!(down & PAD_RIGHT) - !!(down & PAD_LEFT)))
            ParentPage();
        return HomeAction::None;
    }
    if (back) {
        if (page == HomeView::Main) return HomeAction::Title;
        if (page == HomeView::Load) std::fprintf(stderr, "home: load cancelled\n");
        ParentPage();
        return HomeAction::None;
    }
    if (page == HomeView::Gameplay || page == HomeView::Custom || page == HomeView::Profile) {
        if (confirm || (down & (PAD_LEFT | PAD_RIGHT))) EditChoice((down & PAD_LEFT) ? -1 : 1, confirm);
        return HomeAction::None;
    }
    if (!confirm) return HomeAction::None;
    active.outcome.reset();
    if (page == HomeView::Load) {
        if (focus.row == count - 1) ParentPage();
        else {
            if (!home_saves[focus.row].ready) return HomeAction::None;
            active.Select({home_saves[focus.row].filename});
            return HomeAction::Load;
        }
    } else if (page == HomeView::Extras) {
        if (focus.row == 0) HomePage(HomeView::Gameplay);
        else if (focus.row == 1) HomePage(HomeView::Profile);
        else if (focus.row == 2) HomePage(HomeView::Mods);
        else ParentPage();
    } else if (focus.row == TITLE_MENU_NEW_GAME) return HomeAction::NewGame;
    else if (focus.row == TITLE_MENU_CONTINUE) HomePage(HomeView::Load);
    else if (focus.row == TITLE_MENU_OMAKE) HomePage(HomeView::Extras);
    else if (focus.row == TITLE_MENU_OPTION) HomePage(HomeView::Settings);
    else OpenQuit();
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

void DrawHome() {
    constexpr const char *headings[] = {"", "Continue", "Options", "Gameplay", "Custom rules", "Profile", "", "Extras"};
    if (quit_dialog.open) {
        DrawMenuFillBox(0, 0, mgScreenWidth, mgScreenHeight, 54, 0, 0, 0);
        const auto question = updating ? "Install v" + Offer().Version() + " and restart?" : "Quit to desktop?";
        DrawHomeTitlePlate(mgScreenWidth / 2 - 160, mgScreenHeight / 2 - 52, 320, 54, question.c_str());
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
        if (dc2::session::active.outcome == dc2::session::Outcome::LoadFailed)
            UpgradeText("Save missing or invalid. Choose Continue to retry.", 56, 401, 400);
        DrawQuit();
        return;
    }
    if (page == HomeView::Settings) {
        if (options::g_screen.open) options::Draw();
        return;
    }
    DrawMenuFillBox(0, 0, mgScreenWidth, mgScreenHeight, 48, 0, 0, 0);
    const auto first = HomeRow(0);
    const auto heading = page == HomeView::Mods ? mods::Heading() : std::string(headings[static_cast<int>(page)]);
    UpgradeText(heading, int(first.x) + 10, int(first.y) - 34, int(first.w) - 78, 20, true);
    if (page == HomeView::Mods) {
        UpgradeText(mods::Detail(focus.row), 56, 360, 400, 13, true);
        UpgradeText(mods::Hint(), 56, 382, 400);
    }
    if (int(labels.size()) > VisibleRows())
        UpgradeText(std::format("{} / {}", focus.row + 1, labels.size()), int(first.x + first.w) - 65, int(first.y) - 27, 60);
    for (int i = 0; i < VisibleRows() && focus.first + i < int(labels.size()); ++i) {
        const auto box = HomeRow(i);
        const int index = focus.first + i;
        if (page == HomeView::Load && index < int(home_saves.size())) {
            const auto &save = home_saves[index];
            DrawHomeTitlePlate(box.x, box.y, box.w, box.h, "");
            const int x = int(box.x) + 18, y = int(box.y) + 8;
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
    if (!feedback.empty()) UpgradeText(feedback, 99, 365, 320);
    DrawQuit();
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
    const bool request = enabled && !quit_dialog.open && !quit_dialog.draining && CanOfferRestart() &&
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
        if (updating && (!CanOfferRestart() || !Offer().Request())) {
            quit_failed = true;
            return true;
        }
        if (ReturningToHome()) {
            std::fprintf(stderr, "home: confirmed frame=%d\n", int(mgPortFrameCount()));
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
        DrawUpdatePlate(box.x, box.y, key + "   Update and restart");
        return;
    }
    const int cx = mgScreenWidth / 2;
    const int cy = mgScreenHeight / 2;
    DrawMenuFillBox(static_cast<float>(cx - 218), static_cast<float>(cy - 58), 436, 124, 124, 38, 29, 17);
    if (updating) UpgradeText("Install v" + Offer().Version() + " and restart?", cx - 206, cy - 46, 412, 17, true);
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
    const bool picker = std::exchange(floor_selection_drawn, false);
    const bool visible = in_game && Offer().Available() &&
                         (picker || (GetNowLoopNo() == LOOP_EDIT && PortTownFieldControl()));
    if (const float progress = update.Step(visible, Now()); progress > 0) {
        const auto corner = picker ? dc2::ui::Anchor::TopRight : dc2::ui::Anchor::TopLeft;
        gfx::UiAnchorScope anchor(dc2::ui::HudAnchor(corner));
        const float width = UpdateButton().w;
        const float x = picker ? std::lerp(0.0f, -width-12, progress) : std::lerp(-width, 12.0f, progress);
        DrawUpdatePlate(x, picker ? 12 : 92, picker ? "Update from the title menu" : "Pause to update and restart");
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
    if (save_art == gfx::kNullTexture) save_art = load("autosave.png", 2172, 724);
    if (update_art == gfx::kNullTexture && std::getenv("DC2_UPDATE_SESSION"))
        update_art = load("update.png", update_size, update_size);
}

void ReleaseAutosaveArt() {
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
