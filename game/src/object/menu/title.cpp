#include "platform/event_clock.hpp"
#include "ui/menu_layout.hpp"
#include "asset_directory.hpp"
#include "platform/native_60.hpp"
#include "common.h"
#include "mw_runtime.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>

#include "actionchara.hpp"
#include "dataread.hpp"
#include "desktop_ui.hpp"
#include "desktop_ui_state.hpp"
#include "present.hpp"
#include "font.hpp"
#include "gaiji.hpp"
#include "gamepad.hpp"
#include "gfx/gfx.hpp"
#include "hddinstall.hpp"
#include "log/game_output.hpp"
#include "mainloop.hpp"
#include "platform/session.hpp"
#include "platform/paths.hpp"
#include "vlgr_info.hpp"
#include "scenevillager.hpp"
#include "gameutil.hpp"
#include "collision.hpp"
#include "map.hpp"
#include "mapjump.hpp"
#include "mapload.hpp"
#include "mapselect.hpp"
#include "memcard.hpp"
#include "save_slots.hpp"
#include "campaign_save.hpp"
#include "memory/tracked_copy.hpp"
#include "menuaqua.hpp"
#include "menucls1.hpp"
#include "menucommon.hpp"
#include "menu_mouse.hpp"
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menuop.hpp"
#include "menusys.hpp"
#include "mg_camera.hpp"
#include "mg_math.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "movie.hpp"
#include "nd_meswin.hpp"
#include "pal_timing.hpp"
#include "prespr.hpp"
#include "savedata.hpp"
#include "sceneload.hpp"
#include "snd_mngr.hpp"
#include "sound.hpp"
#include "sysmes.hpp"
#include "text/title_lettering.hpp"
#include "title.hpp"
#include "userdata.hpp"
#include "wavetable.hpp"

/**
 *
 * Records whether an extra was selected during the current title session.
 *
 */
static s16 TitleOmakeFlag;

TITLE_INFO    *TitleInfo;
static float   TitleProjection = 480.0f;
void           TitleMCCheckDraw();
void           TitleCopyRightDraw();
void           RushMovieDraw();
void           TitleModeDraw();
void           TitleMapDraw();
s32            DCTitleStep(s32 phase);
int            TitleMCCheckKey();
static int     TitleModeKey();
void           TitleCopyRightInit();
int            TitleCopyRightStep();
void           TitleHDDInstallInit();
int            TitleHDDInstallKey();
int            CheckHDDInstall();
int            RushMovieKey();
void           TitleDraw();
void           DrawMenuDl(int x, int y, int width, int alpha, float rate);
int            GetSelectLanguageNo();
void           TitleHDDInstallDraw();
static CScene *TitleScene;

/**
 *
 * Selects the title screen input and transition phase.
 *
 */
s16 TitlePhase;

/**
 *
 * Identifies the memory card port selected for the title save menu.
 *
 */
static s16 TitleMCActivePort;

/**
 *
 * Holds the E3 trial menu selection.
 *
 */
static int E3Select;

/**
 *
 * Holds the vertical position of the E3 title sprite.
 *
 */
static float E3_Title_SpriteY;

/**
 *
 * Holds the vertical position of the E3 trial sprite.
 *
 */
static float E3_Trial_SpriteY;

/**
 *
 * Controls drawing of the E3 trial information board.
 *
 */
static int E3ModeBoardDrawFlag;

/**
 *
 * Holds the E3 trial information board alpha.
 *
 */
static int E3ModeBoardDrawAlpha;

/**
 *
 * Holds the trial title black overlay alpha.
 *
 */
static int Trial_TitleBlackFadeAlpha;

/**
 *
 * Selects the attract movie requested by the demo runner.
 *
 */
static s8 DCSelectedMovie;

/**
 *
 * Records whether the shortened first-boot attract delay has been applied.
 *
 */
static u8 TitleRushWaitCountBoot;

/**
 *
 * Selects the title map camera movement phase.
 *
 */
static int TitleCameraPhase;

static u8               TitleMCFuncFlag;
static u8               TitleMCCheckNow;
static s16              TitleMainMCCheckPhase;
static mgCCameraFollow *TitleCamera;
static mgCCamera       *TitleCamera2;
static CWaveTable      *WaveTable__3;
static CMap            *TitleMap;
static s8               DCRuncherMode;
static int              DCRuncherCounter;
static u_int            TitleEventSound;
static mgCTexture      *Tex_TitleBG;
static mgCTexture      *Tex_Chronicle;
static mgCTexture      *Tex_Logo;
static mgCTexture      *Tex_Plate;
static mgCTexture      *Tex_TitleLight;
static mgCTexture      *Tex_TitleCursor;
static mgCTexture      *Tex_TrialMsg;
static mgCTexture      *Tex_TitleBG2;

static MC_ICON_DATA MC_ICON_Data[3] = {
    {.name = "dc2_ic.gltf",   .resource = {}},
    {.name = "dc2_ic_c.gltf", .resource = {}},
    {.name = "dc2_ic_d.gltf", .resource = {}},
};
void               TitleModeInit();
void               CalcPushAlpha(int index, float *alpha);
void               TitleMCCheckInit(int boot_mode);
int                CheckAppInstallForTitle();
static mgCTexture *RushStart;
static s8          TitleBootEventNo;
u8                 GameBootInit;
u8                 TitleHDDCheckFlag = 1;
static void        TitleBootInit();

/**
 *
 * Memory stack the title screen allocates its scene, resources and buffers from.
 *
 */
static mgCMemory DataBuffer;

/**
 *
 * Memory stack the title map loads into.
 *
 */
static mgCMemory TitleMapBuffer;

/**
 *
 * Work memory stack of the title scene.
 *
 */
static mgCMemory TitleWorkBuffer;

namespace {
/**
 *
 * Owns the title event sound metadata while the title scene is active.
 *
 */
mgCMemory title_sound_buffer;

/**
 *
 * Keeps the title menu storage live until the menu closes or the title scene exits.
 *
 */
mgCMemory title_menu_buffer;
} // namespace

/**
 *
 * Memory stack the title scene reads files through.
 *
 */
static mgCMemory Stack_ReadBuff;

/**
 *
 * Memory stack the menu loads character data into while the title screen runs.
 *
 */
static mgCMemory Stack_MenuCharaBuff_Fix;

/**
 *
 * Hard disk state shown and acted on by the title screen.
 *
 */
static HDD_INFO HDDINFO;

/**
 *
 * Memory stack reserved for the language selection screen.
 *
 */
static mgCMemory   lang_stack;
static CMovie     *RushMovie;
static mgCTexture *RushWork;

/**
 *
 * Holds the attract movie playback, skip and fade state.
 *
 */
static RUSH_INFO RushInfo;

/**
 *
 * Records whether the attract movie START debug indicator is drawn.
 *
 */
static s8 debug_start_drawflag;

/**
 *
 * Selects the copyright and publisher logo display phase.
 *
 */
static s8 TitleCopyRightDispPhase;

/**
 *
 * Counts frames during the copyright and publisher logo display.
 *
 */
static s16 TitleCopyRightDispCounter;

/**
 *
 * Selects the rising or falling half of the PUSH START alpha pulse.
 *
 */
static s16 TitlePushStart_AlphaPlus;

/**
 *
 * Points to the installation progress bar texture.
 *
 */
static mgCTexture *HDDDlBar;

/**
 *
 * Selects the hard disk installation screen phase.
 *
 */
static s16 HDDPhase;

/**
 *
 * Selects the hard disk installation confirmation action.
 *
 */
static s16 HDDConfirmType;

/**
 *
 * Identifies the current hard disk installation slideshow image.
 *
 */
static s16 HDDnowDisplayImageNo;

/**
 *
 * Enables drawing of the installation progress bar.
 *
 */
static u8 HDDDlBarDrawFlag;

/**
 *
 * Selects the installation dialog in place of the slideshow overlay.
 *
 */
static u8 HDDMesDrawFlag;

/**
 *
 * Points to the installation confirmation and status dialog.
 *
 */
static CDC2Mes *HDDMes;

/**
 *
 * Points to the installation progress caption dialog.
 *
 */
static CDC2Mes *HDDMes2;

/**
 *
 * Points to the installation screen background texture.
 *
 */
static mgCTexture *HDDBGTex;

/**
 *
 * Points to the installation screen controls and cursor texture.
 *
 */
static mgCTexture *HDDSysImage;

/**
 *
 * Holds the installation menu selection.
 *
 */
static s16 HDDModeSelect;

/**
 *
 * Holds the ten installation slideshow textures.
 *
 */
static mgCTexture *HDDImage[10];

/**
 *
 * Holds the alpha of each installation slideshow image.
 *
 */
static int HDDImageAlpha[10];

/**
 *
 * Counts frames in the current title map camera phase.
 *
 */
static int TitleCameraPhaseCounter;

/**
 *
 * Accumulates the title map camera rotation.
 *
 */
static float TitleCameraAddAngle;

/**
 *
 * Records a request to skip the publisher logo display.
 *
 */
static s8 TitleSkipLogoFlag;

/**
 *
 * Points to the title memory card check message window.
 *
 */
ClsMes *TitleMCCheckMes;

static CMemoryCardManager *TitleMCCheck;

/**
 *
 * Selects the boot-specific memory card check behavior.
 *
 */
static u8 TitleMCCheckBootMode;

/**
 *
 * Identifies the memory card port currently being checked.
 *
 */
static s16 TitleMCCheckPort;

/**
 *
 * Selects the current memory card check operation.
 *
 */
static s16 TitleMCCheckPhase;

/**
 *
 * Holds the extras and costume unlock bits collected from memory cards.
 *
 */
static s32 OmakePlayEnableAttr;

/**
 *
 * Points to the language menu row and cursor texture.
 *
 */
static mgCTexture *lang_tex;

/**
 *
 * Counts frames for the language menu cursor wobble.
 *
 */
static int title_lang_cursor_cnt;

/**
 *
 * Holds the black overlay alpha for language menu transitions.
 *
 */
static int title_lang_fadealpha;

/**
 *
 * Selects the language menu fade and input phase.
 *
 */
static int title_lang_phase;

/**
 *
 * Holds the selected language menu row.
 *
 */
static int title_lang_select;

/**
 *
 * Holds the eased language menu cursor coordinates.
 *
 */
static float title_lang_curxy[2];

/**
 *
 * Rounds a byte count up to the number of 16-byte memory blocks it occupies.
 *
 */
static inline u_int Align16Blocks(u_int size) {
    if (size & 0xF) {
        return (size >> 4) + 1;
    }

    return size >> 4;
}

/**
 *
 * Records whether a boot memory card contains the debug unlock code.
 *
 */
u8 MasterDebugModeOn;

/**
 *
 * Holds the costume bits unlocked by the memory cards.
 *
 */
u_long CostumeOptionEnv;

/**
 *
 * Sets the number of idle title frames before the attract movie starts.
 *
 */
static int TitleRushWaitCount = 750;

namespace {
// The title owns one map and its decorative actors. Do not enter a town,
// run its scripts, register villagers, or change the campaign's current map.
enum class Visit { Chat, Meet, Leave, Watch };
struct TitleView {
    char map[8];
    float x = 0, y = 0, z = 0, yaw = 0;
    int visitors[2]{};
    float camera_side = 0; // Offset along local right, independent of playlist order.
    float camera_scale = 1;
    float hour = 20;
    Visit visit = Visit::Chat;
    int passerby = 0;
};
constexpr TitleView views[] = {
    {"s19"}, // Cave of Ancient Murals, original title camera
    {"m01", -420, 0, 95, 1.57f, {51, 54}, 110, 0.5f, 20.35f, Visit::Meet, 56}, // Palm Brinks, inside the festival arch
    {"g01", 320, 0, 180, -1.57f, {52, 55}, -226, 1, 21, Visit::Leave, 53}, // Sindain
    {"f01", -80, 0, 930, 0.0f, {53, 56}, 226, 1, 19, Visit::Chat, 52}, // Jurak Mall
    {"g02", 0, 0, -1510, 0, {54, 52}, 870, 1, 20.6f, Visit::Meet}, // Balance Valley
    {"f02", 930, 214, 910, 3.9f, {55, 51}, 226, 1, 0, Visit::Leave, 54}, // Starlight Temple
    {"g03", 1300, 0, 420, -1.15f, {56, 53}, -226, 1, 19.5f, Visit::Meet, 51}, // Veniccio
    {"f03", -1080, 190, -120, 2.5f, {51, 52}, 226, 1, 0, Visit::Chat, 55}, // Luna Lab
    {"g04", 0, 0, 0, 1.7f, {53, 55}, -226, 1, 20.2f, Visit::Leave, 51}, // Heim Rada
    {"f04", 0, 0, 0, 0.5f, {52, 54}, 226, 1, 22, Visit::Meet, 56}, // Gundorada Workshop
    {"s12", 0, 190, 1300, 0.13f, {55, 56}, -226, 1, 0, Visit::Watch}, // Moon Flower Palace
    {"s52", 0, 0, 0, 0.0f, {51, 53}, 226, 1, 21, Visit::Leave}, // Zelmite Mine
    {"m05", -6640, 360, 3250, 1.57f, {54, 56}, -226, 1, 22, Visit::Chat, 51}, // Palm Brinks Park
    {"s04", -100, 36, 0, -1.57f, {52, 54}, 226, 1, 19, Visit::Meet, 53}, // Balance Valley Station
    {"s02", -450, 0, -320, 3.1f, {53, 55}, -226, 1, 21.5f, Visit::Leave, 52}, // Sindain Station
    {"s10", 2450, 105, 920, -1.57f, {51, 56}, 226, 1, 20.2f, Visit::Chat, 54}, // Heim Rada Stop
    {"g05", 0, 0, 320, 0.0f, {54, 52}, -226, 1, 21, Visit::Meet, 56}, // Palace grounds
    {"s11", 120, 0, 160, 0.0f, {51, 56}, -226, 1, 20.7f, Visit::Watch}, // Kazarov Stonehenge
    {"s21", -34, 8, 80, 0.0f, {54, 53}, 172, 1, 21, Visit::Chat}, // Garden
    {"s56", 500, 155, -860, 0.0f, {55, 52}, -226, 1, 20.4f, Visit::Watch}, // Destroyed Lighthouse
    {"s20", -3020, 105, 10, 1.57f, {53, 54}, -226, 1, 21, Visit::Watch}, // Mount Gundor Peak
    {"s03", -150, 0, 180, 0.0f, {56, 51}, 226, 1, 22, Visit::Chat, 54}, // Forest Tunnel
};
constexpr int visitor_block = 0x6C;
// Coordinates are relative to the featured pair, mirrored across the camera
// axis for shots with the pair on the right. Keep both wings of the menu busy.
struct Gathering {
    int a, b;
    float side, depth;
};
struct Walk {
    int model;
    float from_side, from_depth, to_side, to_depth;
    float start, speed;
};
struct Crowd {
    const char *map;
    Gathering groups[3];
    Walk walks[4];
};
constexpr Crowd crowds[] = {
    // Palm Brinks market street. Keep the stalls clear and follow the street
    // towards the bridge, with a crossing between the two groups.
    {"m01", {{59, 70, 196, 30}, {63, 75, -49, -94}, {57, 40, 254, -150}},
            {{12, 148, 76, 148, -220, 0, 32}, {17, 14, -230, 14, -44, 2, 34},
             {41, 191, -61, -56, -61, 1, 36}, {65, 110, -184, 202, -174, 6, 29}}},
    {"g01", {{63, 59, 446, 81}, {70, 40, -75, -110}},
            {{75, 506, -120, 355, -112, 2, 34}, {42, 384, 151, 43, 142, 0, 41}}},
    {"f01", {{70, 59, 442, 67}, {72, 41, 32, 108}, {63, 57, 526, -118}},
            {{65, 546, 17, 228, 17, 0, 35}, {75, 79, 138, 431, 138, 1, 39}}},
    {"g02", {{75, 59, 1610, 12}, {63, 40, 245, -1430}, {41, 70, 1700, -1540}},
            {{72, -230, 102, 144, 102, 1, 32}, {57, 1970, 78, 1635, 78, 2, 39}}},
    {"f02", {{63, 75, -51, 78}, {59, 57, 44, -62}}, {{70, 96, -30, 95, 114, 2, 29}}},
    {"g03", {{70, 42, 435, 54}, {75, 57, -42, -145}},
            {{41, 456, 129, 65, 120, 0, 39}, {59, 258, -174, 548, -174, 2, 35}}},
    {"f03", {{57, 75, -62, -98}, {65, 42, 19, 116}}, {{63, -81, 80, -81, -41, 4, 30}}},
    {"g04", {{75, 59, 440, 95}, {70, 41, -68, -104}, {57, 40, 486, -151}},
            {{72, 425, 24, 78, 24, 0, 40}, {63, 16, 134, 348, 151, 2, 39}}},
    {"f04", {{70, 63, 440, 102}, {59, 75, -47, -117}},
            {{41, 480, 159, 106, 153, 1, 40}, {40, 64, 113, -94, 91, 5, 34}}},
    {"s12", {{63, 40, 457, 70}, {57, 75, -70, -138}, {59, 70, 515, -172}}, {}},
    {"s52", {{63, 57, -70, -56}, {59, 40, 433, 120}}, {{41, 378, 156, 79, 156, 0, 33}}},
    {"m05", {{42, 75, 441, 42}, {70, 63, -65, -137}},
            {{40, 535, 97, 302, 75, 1, 32}, {59, 98, -134, 343, -108, 3, 38}}},
    {"s04", {{63, 75, 459, 39}, {41, 57, 21, 71}, {59, 40, 369, 105}},
            {{70, 510, 78, 169, 78, 0, 37}, {72, 493, 4, 156, 4, 3, 40}}},
    {"s02", {{75, 59, -86, -96}, {70, 41, 16, 88}, {57, 40, 280, -116}},
            {{72, 294, 138, 7, 134, 0, 36}, {63, -39, -156, 231, -158, 2, 40}}},
    {"s10", {{40, 57, 21, -132}, {59, 70, -37, 56}}, {{75, 26, -93, 18, -28, 2, 26}}},
    {"g05", {{70, 59, 430, 84}, {75, 63, -78, -116}, {40, 41, 478, -154}},
            {{65, 483, 16, 168, 13, 2, 36}, {72, 88, 155, 468, 154, 0, 40}}},
    {"s11", {{63, 75, -40, -145}, {70, 59, 370, 97}}, {{41, 266, -161, -18, -96, 1, 33}}},
    {"s21", {{57, 63, 34, -156}, {70, 41, -12, 110}}, {{59, 48, 174, 48, -72, 1, 30}}},
    {"s56", {{59, 75, 54, 79}}, {{63, 224, 145, 69, 112, 2, 28}}},
    {"s20", {{57, 40, -47, -79}}, {{75, 102, -29, -69, -26, 3, 30}}},
    {"s03", {{63, 59, 423, 88}, {75, 41, -87, -105}},
            {{70, -42, 112, 68, 127, 0, 34}, {72, 488, 11, 321, 12, 5, 36}}},
};
constexpr int visitor_count = 3 + 2 * std::size(crowds[0].groups) + std::size(crowds[0].walks);
constexpr int visitor_space = 0x60000;
constexpr int view_frames = 12 * 60;
constexpr int fade_frames = 45;
mgCMemory visitor_memory;
struct TitleTour {
    int index = 0;
    int frame = 0;
    int duration = view_frames;
    int preview = 0;
    int light_sets = 0;
    bool failed = false;
} tour;
desktop_ui::HomeIdle home_idle;
desktop_ui::HomeMusicCredit home_credit;

float Ease(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float HomeVisibility() {
    return Ease(home_idle.Visibility());
}

float TourVisibility() {
    if (tour.failed) return 1.f;
    return Ease(float(std::min(tour.frame, tour.duration - tour.frame)) / fade_frames);
}

bool StepHomeIdle() {
    const bool eligible = (TitlePhase == TITLE_PHASE_PUSH_START || TitlePhase == TITLE_PHASE_MENU) &&
                          desktop_ui::HomeTitleSelection() >= 0 && !dc2::session::active.pending &&
                          dc2::session::active.outcome != dc2::session::Outcome::LoadFailed;
    if (!eligible) {
        home_idle = {};
        PresentHideOverlay(false);
        return false;
    }
    const auto &mouse = MenuMouseTake();
    const bool held = GamePad__2.GetPadOn() || GamePad__2.GetPadDown() || mouse.held || mouse.clicked ||
                      GamePad__2.GetLX() || GamePad__2.GetLY() || GamePad__2.GetRX() || GamePad__2.GetRY();
    const bool motion = mouse.moved || mouse.wheel != 0;
    const bool consumed = home_idle.Step(eligible, held, motion);
    if (held || motion) {
        if (TitleInfo->idle_count >= TitleRushWaitCount) TitleScene->fade.FadeIn(12);
        TitleInfo->idle_count = 0;
    }
    if (consumed) MenuMouseClaimButtons(0);
    PresentHideOverlay(home_idle.Visibility() == 0);
    return consumed;
}

// Bake short routes once at the cut. Unsupported terrain keeps the pair
// stationary and rules out the optional pedestrian, without per-tick raycasts.
struct Spot { float x, y, z; };
struct Visitor {
    Spot start{}, end{};
    static constexpr int steps = 32;
    float height[steps + 1]{};
    float begin = 0, duration = 0, heading = 0;
    int model = 0;
    float phase = 0;
    int motion = VILLAGER_MOTION_NONE;
};
Visitor visitors[visitor_count];

Spot Offset(const TitleView &shot, float side, float depth) {
    const float c = std::cos(shot.yaw), s = std::sin(shot.yaw);
    return {shot.x + side * c + depth * s, shot.y, shot.z - side * s + depth * c};
}

bool Ground(Spot &p) {
    float from[4]{p.x, p.y + 100, p.z, 1}, hit[4]{};
    mgVu0FBOX box{{p.x + 1, from[1], p.z + 1, 1}, {p.x - 1, p.y - 150, p.z - 1, 1}};
    CCPoly polys[128];
    int count = TitleScene->GetColPoly(polys, box, 128);
    if (count <= 0 || CheckHitVertical(polys, count, from, -250, hit, 0) < 0) return false;
    p.y = hit[1];
    return true;
}

bool Route(Visitor &v, Spot a, Spot b, float begin, float speed) {
    constexpr int steps = Visitor::steps;
    const float length = std::hypot(b.x - a.x, b.z - a.z);
    for (int i = 0; i <= steps; ++i) {
        float u = float(i) / steps;
        Spot sample{a.x + u * (b.x - a.x), a.y, a.z + u * (b.z - a.z)};
        if (!Ground(sample) || std::abs(sample.y - a.y) > 28 ||
            (i && std::abs(sample.y - v.height[i - 1]) > 3)) return false;
        v.height[i] = sample.y;
    }
    // Reject paths that pass through a railing or a wall above continuous floor.
    mgVu0FBOX box{{std::max(a.x, b.x) + 1, a.y + 60, std::max(a.z, b.z) + 1, 1},
                  {std::min(a.x, b.x) - 1, a.y - 30, std::min(a.z, b.z) - 1, 1}};
    CCPoly polys[256];
    int count = TitleScene->GetColPoly(polys, box, 256);
    float from[4]{a.x, v.height[0] + 20, a.z, 1}, to[4]{b.x, v.height[steps] + 20, b.z, 1}, hit[4]{};
    if (count >= 256 || (count > 0 && (CheckHit(polys, count, from, to, hit, 0, 0) >= 0 ||
                                       CheckHit(polys, count, to, from, hit, 0, 0) >= 0))) return false;
    v.start = a;
    v.end = b;
    v.heading = std::atan2(b.x - a.x, b.z - a.z);
    v.begin = begin;
    v.duration = length / speed;
    return true;
}

void ClearVisitors() {
    for (int i = 0; i < visitor_count; ++i) {
        TitleScene->DeleteChara(i + 1);
        mgTexManager.DeleteBlock(visitor_block + i);
        visitors[i] = {};
    }
    visitor_memory.stReset();
}

void PlaceCrowd(const TitleView &shot, float sign) {
    int next = 3;
    for (const auto &cast : crowds) {
        if (std::string_view(shot.map) != cast.map) continue;
        for (const auto &group : cast.groups) {
            if (!group.a) break;
            const float stagger = next == 5 ? -10.f : 9.f;
            Spot left = Offset(shot, sign * (group.side - 22), group.depth - stagger);
            Spot right = Offset(shot, sign * (group.side + 22), group.depth + stagger);
            // The palace courtyard is a cinematic set with no floor collision.
            if (std::string_view(shot.map) != "s12" &&
                (!Ground(left) || !Ground(right) || std::abs(left.y - right.y) > 10 ||
                 std::abs(left.y - shot.y) > 32)) continue;
            auto &a = visitors[next++];
            auto &b = visitors[next++];
            a.start = left;
            b.start = right;
            a.model = group.a;
            b.model = group.b;
            a.heading = std::atan2(right.x - left.x, right.z - left.z);
            b.heading = a.heading + 3.14159265f;
            a.phase = 0.63f * next;
            b.phase = a.phase + 3.7f;
        }
        for (const auto &walk : cast.walks) {
            if (!walk.model) break;
            auto &v = visitors[next];
            if (Route(v, Offset(shot, sign * walk.from_side, walk.from_depth),
                      Offset(shot, sign * walk.to_side, walk.to_depth), walk.start, walk.speed)) {
                v.model = walk.model;
                ++next;
            }
        }
        break;
    }
}

void PlaceVisitors(const TitleView &shot) {
    auto bytes = TitleScene->GetReadBufferBytes();
    const float sign = shot.camera_side > 0 ? 1.f : -1.f;
    PlaceCrowd(shot, sign);
    for (int i = 0; i < 3; ++i) {
        auto &v = visitors[i];
        if (i == 2) {
            if (!shot.passerby) continue;
            // Cross behind the conversation, on the opposite side of the menu.
            Spot a = Offset(shot, 98 * sign, -68);
            Spot b = Offset(shot, shot.camera_side * 2.25f, -48);
            if (shot.visit == Visit::Leave) std::swap(a, b);
            // Narrow streets often have no clear crosswalk. Follow the street instead.
            const float lane = shot.camera_side * 1.7f;
            // Keep the station walk on the grass beside the train. In close
            // shots, walk away from the lens to leave the footer clear.
            const bool station = std::string_view(shot.map) == "s02";
            const float start = shot.visit == Visit::Meet ? 3.5f : 1.f;
            if (!Route(v, a, b, 1.3f, 48) &&
                (station || !Route(v, Offset(shot, lane, -160), Offset(shot, lane, 100), 2, 36)) &&
                !Route(v, Offset(shot, 68 * sign, 40), Offset(shot, 68 * sign, -110), start, 32)) continue;
        } else {
            const float side = i ? 29.f : -29.f;
            v.start = Offset(shot, side, 0);
            // Some cinematic sets have no walk mesh and use the shot's authored elevation.
            if (Ground(v.start) && side * sign > 0) {
                const Spot away = Offset(shot, side + sign * 126, 0);
                if (shot.visit == Visit::Meet) Route(v, away, v.start, 0.35f, 42);
                if (shot.visit == Visit::Leave) Route(v, v.start, away, 8.4f, 42);
            }
        }
        v.model = i == 2 ? shot.passerby : shot.visitors[i];
    }
    for (int i = 0; i < visitor_count; ++i) {
        if (!visitors[i].model) continue;
        auto path = GetVillagerModelName(visitors[i].model);
        if (!path || !LoadFile2(path->data(), bytes, nullptr, LOAD_FILE_READ)) continue;
        int slot = TitleScene->LoadChara(i + 1, reinterpret_cast<u32 *>(bytes.data()), "info",
            &visitor_memory, &visitor_memory, &visitor_memory, visitor_block + i, 0);
        if (slot >= 0) TitleScene->SetActive(SCENE_DATA_CHARA, slot);
    }
}

// Ease only the first and last fraction of a stride. Feet travel at a
// constant speed during the walk loop.
float Stride(float t) {
    constexpr float ramp = 0.07f;
    if (t < ramp) return t * t / (2 * ramp * (1 - ramp));
    if (t > 1 - ramp) return 1 - (1 - t) * (1 - t) / (2 * ramp * (1 - ramp));
    return (t - ramp / 2) / (1 - ramp);
}

void StepVisitor(const TitleView &shot, int i, float seconds) {
    auto *actor = TitleScene->GetCharacter(i + 1);
    if (!actor) return;
    auto &v = visitors[i];
    Spot p = v.start;
    const float facing = i ? -1.f : 1.f;
    const float turn = Ease((seconds - 3.2f - i * 0.6f) / 0.9f) - Ease((seconds - 8.f - i * 0.45f) / 1.1f);
    float angle = shot.yaw + facing * (shot.visit == Visit::Watch ? 2.8f - 1.5f * turn : 1.3f);
    const float beat = seconds - (shot.visit == Visit::Meet ? 3.4f : 0.f);
    const bool speaking = i == 0 ? (beat >= 0 && beat < 2.7f) || (beat > 6.3f && beat < 8.2f)
                                 : (beat > 3.1f && beat < 5.9f);
    int motion = (i != 2 && speaking && (shot.visit != Visit::Watch || turn > 0.7f))
        ? VILLAGER_MOTION_TALK : VILLAGER_MOTION_STAND;
    if (i >= 3) {
        const float local = std::fmod(seconds + v.phase, 7.4f);
        const float glance = Ease((local - 3.2f) / 0.7f) - Ease((local - 5.8f) / 0.9f);
        angle = v.heading + 0.44f * glance;
        motion = local < 2.9f ? VILLAGER_MOTION_TALK : VILLAGER_MOTION_STAND;
    }
    if (v.duration > 0) {
        const float t = (seconds - v.begin) / v.duration;
        const float u = Stride(std::clamp(t, 0.f, 1.f));
        constexpr int steps = Visitor::steps;
        const int k = std::min(int(u * steps), steps - 1);
        p.x += (v.end.x - p.x) * u;
        p.z += (v.end.z - p.z) * u;
        p.y = v.height[k] + (v.height[k + 1] - v.height[k]) * (u * steps - k);
        const float weight = i >= 2 ? 1.f : shot.visit == Visit::Meet
            ? 1 - Ease((seconds - v.begin - v.duration) / 0.55f)
            : Ease((seconds - v.begin + 0.65f) / 0.65f);
        angle += weight * std::remainder(v.heading - angle, 6.2831853f);
        if (t >= 0 && t < 1) motion = VILLAGER_MOTION_WALK;
        else if (weight > 0) motion = VILLAGER_MOTION_STAND;
    }
    actor->SetPosition(p.x, p.y, p.z);
    actor->SetRotation(0, angle, 0);
    if (motion != v.motion) {
        SetCharaMotion(actor, motion, v.motion == VILLAGER_MOTION_NONE ? CHARA_MOTION_RESTART : 0);
        v.motion = motion;
    }
    TitleScene->StepChara(i + 1);
    if (tour.duration != view_frames && (tour.frame == 10 || tour.frame == 30 || tour.frame == 42 || tour.frame == 70)) {
        std::fprintf(stderr, "home: motion=%d frame=%.2f clip=%d pos=%.1f,%.1f,%.1f model=%d\n",
            i + 1, actor->GetNowFrame(), GetMotionID(actor->GetNowMotionName()), p.x, p.y, p.z, v.model);
    }
}

bool PlaceScenery(char *model, Spot p, float yaw, mgCMemory *stack) {
    float pos[4]{p.x, p.y, p.z, 1}, rot[4]{0, yaw, 0, 0}, scale[4]{1, 1, 1, 1};
    auto *part = TitleMap->PlaceParts(model, pos, rot, scale, stack);
    if (!part) return false;
    // PlacePartsEnd already attached the map water. Extend only the
    // live range here so existing water surfaces are never rebound.
    const int end = int(part - TitleMap->PlacedParts().data()) + 1;
    TitleMap->place_parts_num = std::max<int>(TitleMap->place_parts_num, end);
    return true;
}

// Decorative placements only. Copy from the map's own Georama packs after
// baking the walks, without entering edit mode or loading any town save.
int DressTown(const TitleView &shot, mgCMemory *stack) {
    struct Prop {
        char model[20];
        float side, depth, turn = 0;
    };
    struct Town { const char *map; Prop props[14]; };
    // Side is relative to the camera centre, depth to the featured pair.
    // The back street leaves the foreground open for the walking routes.
    static constexpr Town towns[] = {
        {"g01", { // Sindain cottages, orchard and village well
            {"p01_a0101", -418, -390, .3f}, {"p01_a0201", 400, -420, -.26f},
            {"p01_g010701", -140, -520}, {"p02_a0201", 130, -530},
            {"p06_a0101", -555, -254}, {"p06_a0101", 558, -233},
            {"p06_a0401", 265, -239}, {"p09_a0201", -309, -224},
            {"p04_a0101", -408, -235}, {"p04_a0101", 425, -248}}},
        {"g03", { // Veniccio beach front
            {"p01_a0201", -398, -412, .37f}, {"p01_a0101", 379, -390, -.32f},
            {"p03_a0201", 90, -522}, {"p02_a0101", -148, -515},
            {"p01_g0304", -350, -204}, {"p01_g0304", 313, -230},
            {"p09_a0401", 456, -235}, {"p09_a0401", 488, -251}}},
        {"g04", { // Heim Rada workshop district
            {"p01_a0501", -424, -435, .22f}, {"p01_a0401", 383, -414, -.25f},
            {"p01_g0405", -636, -700}, {"p03_a0501", 144, -507},
            {"p03_a0201", 699, -707, -.52f}, {"p01_a0501", -385, -805},
            {"p01_g0407", -545, -286}, {"p09_a0201", 495, -263},
            {"p07_a0401", -361, -211}, {"p07_a0401", 312, -210}}},
        {"g05", { // Preserve the palace vista between the two gardens
            {"p15_g0503", -485, -358}, {"p15_g0503", 478, -362},
            {"p01_g0503", -300, -420}, {"p01_g0503", 300, -420},
            {"p08_g0503", -430, -215, .4f}, {"p08_g0503", 430, -215, -.4f},
            {"p05_g0503", -580, -272}, {"p05_g0503", 580, -272}}},
    };
    int placed = 0;
    if (std::string_view(shot.map) == "g02") {
        // The two pairs are level in this title tableau. Use the four
        // anchors from GroundBalance without invoking campaign balancing.
        struct Pillar { const char *anchor; Prop props[6]; };
        static constexpr Pillar pillars[] = {
            {"p09_g0201", {{"p01_a070101", -257, 204, 1.35f}, {"p02_a0201", 108, -135},
                           {"p01_g0205", 212, 216}, {"p08_a0201", -180, -178}}},
            {"p09_g0201-1", {{"p01_a0401", -130, -98, -.34f}, {"p01_a0201", 159, -91, -.43f},
                             {"p01_g0205", -291, 208}, {"p06_a0101", 286, 106}, {"p09_a0201", 120, 113}}},
            {"p08_g0201", {{"p01_a2001", 165, -135, -.4f}, {"p01_a1201", -175, -125},
                           {"p01_g0205", -302, 240}, {"p06_a0401", 145, 200}}},
            {"p08_g0201-1", {{"p01_a0201", -195, -130, .42f}, {"p01_a0101", 155, -137, .2f},
                             {"p01_g0205", 254, 125}, {"p06_a0101", -415, 40}, {"p06_a0401", -140, 66}}},
        };
        for (const auto &pillar : pillars) {
            auto *anchor = TitleMap->GetPlaceParts(pillar.anchor);
            if (!anchor) continue;
            float centre[4];
            anchor->GetPosition(centre);
            for (auto prop : pillar.props) {
                if (!prop.model[0]) break;
                Spot p{centre[0] + prop.side, centre[1], centre[2] + prop.depth};
                if (PlaceScenery(prop.model, p, prop.turn, stack)) ++placed;
            }
        }
        return placed;
    }
    for (const auto &town : towns) {
        if (std::string_view(shot.map) != town.map) continue;
        for (auto prop : town.props) {
            if (!prop.model[0]) break;
            auto p = Offset(shot, shot.camera_side + prop.side, prop.depth);
            if (!Ground(p)) continue;
            if (PlaceScenery(prop.model, p, shot.yaw + prop.turn, stack)) ++placed;
        }
        break;
    }
    return placed;
}

bool OpenView(int index) {
    auto shot = views[index];
    const int map = SearchMapNo(shot.map);
    SCN_LOADMAP_INFO2 info{};
    if (map < 0 || !GetLoadMapInfo(&info, map)) return false;
    info.sky_tex_block = 0x6B;
    info.load_sky = 1;
    info.place_parts_max = 0x400;
    ClearVisitors();
    TitleScene->DeleteSky(0);
    mgTexManager.DeleteBlock(info.sky_tex_block);
    TitleScene->DeleteMap(0, 1);
    TitleMap = nullptr;
    if (TitleScene->LoadMap(0, &info, 0) < 0) return false;
    TitleMap = TitleScene->GetMap(0);
    if (!TitleMap) return false;
    // The loader reserves sixteen slots even for maps with only one light.
    // ApplyLightSet writes the ambient W component on populated sets.
    tour.light_sets = 0;
    while (auto *light = TitleMap->GetLightingInfo(tour.light_sets)) {
        if (light->ambient[3] == 0.f) break;
        ++tour.light_sets;
    }
    if (index) {
        // Only the title's copy of the map changes. Some sets have an
        // authored fixed hour even though they ship a full day of lighting.
        TitleMap->now_time = shot.hour;
        auto &lighting = TitleMap->map_info;
        if (!TitleMap->GetTimeEnable()) {
            // Stations and caves can declare four bands but ship just one set.
            // Jurak Mall has evening and night but no morning set to blend.
            if (tour.light_sets >= lighting.time_light_num && lighting.time_light_num > 1) {
                lighting.fixed_time_enable = 1;
                lighting.fixed_time = shot.hour;
            } else {
                lighting.fixed_time_enable = 0;
                const int band = GetTimeBand(shot.hour);
                if (band < tour.light_sets) lighting.active_light_no = band;
            }
        }
    }
    TitleScene->SetActive(SCENE_DATA_MAP, 0);
    TitleScene->active_camera = index ? 1 : 0;
    if (std::string_view(shot.map) == "g02") {
        // Fixed Georama ground 51 and 50, including the rotated near cap.
        char small[] = "p16_g0201", large[] = "p15_g0201";
        PlaceScenery(small, {243, 0, -3140}, 0, info.stack);
        PlaceScenery(small, {1728, 0, -1680}, 0, info.stack);
        PlaceScenery(large, {1738, 0, -3300}, 0, info.stack);
        PlaceScenery(large, {-10, 0, -1666}, -1.5707963f, info.stack);
    }
    if (std::string_view(shot.map) == "g01") {
        // Sindain's central lawn is fixed Georama part 48, omitted from
        // the base map. Restore it before sampling paths and foundations.
        char lawn[] = "p07_g010107";
        PlaceScenery(lawn, {0, 0, 0}, 0, info.stack);
    }
    if (index) PlaceVisitors(shot);
    const int props = DressTown(shot, info.stack);
    tour.index = index;
    if (tour.duration != view_frames) {
        int count = 0;
        for (int i = 1; i <= visitor_count; ++i) count += TitleScene->GetCharacter(i) != nullptr;
        std::fprintf(stderr, "home: view=%s visitors=%d used=%d hour=%.2f bands=%d props=%d\n", shot.map, count,
            visitor_memory.stGetUsed(), TitleMap->GetNowTime(), tour.light_sets, props);
    }
    return true;
}

void AdvanceTour() {
    if (tour.failed) return;
    if (++tour.frame >= tour.duration || tour.preview) {
        const int next = tour.preview ? tour.preview : (tour.index + 1) % std::size(views);
        tour.preview = tour.frame = 0;
        if (!OpenView(next)) {
            std::fprintf(stderr, "home: unavailable view %s\n", views[next].map);
            tour.failed = true;
            OpenView(0);
            return;
        }
    }
    if (!tour.index) return;
    const auto &shot = views[tour.index];
    TitleMap->Step();
    const float progress = float(tour.frame) / tour.duration;
    const float pan = Ease(progress) - 0.5f;
    const float drift = shot.visit == Visit::Leave || shot.visit == Visit::Watch ? -pan : pan;
    const float side = shot.camera_side + drift * 64 * shot.camera_scale;
    const float c = std::cos(shot.yaw), s = std::sin(shot.yaw);
    const float x = shot.x + side * c, z = shot.z - side * s;
    const float distance = (540 - drift * 44) * shot.camera_scale;
    const float focus_y = shot.y + 20 + 80 * shot.camera_scale;
    TitleCamera2->SetPos(x + distance * s, focus_y + (45 + drift * 40) * shot.camera_scale, z + distance * c);
    TitleCamera2->SetRef(x, focus_y, z);
    if (std::string_view(shot.map) == "g02") {
        TitleCamera2->SetPos(910 + pan * 245, 1210 - pan * 130, -217);
        TitleCamera2->SetRef(910, 118, -2310);
    }
    // Home is authored at one field per update, town actors at two.
    // Sample their poses every field without doubling the clip rate. Routes
    // already use seconds, independent of the character animation clock.
    const native60::ScopedSimulationScale visitor_clock(native60::authored_fields / 2.f);
    for (int i = 0; i < visitor_count; ++i) StepVisitor(shot, i, progress * (view_frames / 60.f));
}

int continue_frame = 0;
constexpr int depart_frames = 36;
float title_volume = 1;
} // namespace

/**
 *
 * Holds the number of save files found on each memory card.
 *
 */
static s16 TitleMCCheckFileFind[2] = {0, 0};

/**
 *
 * Holds the inserted-card state captured for each memory card port.
 *
 */
static u8 TitleMCCheckInport[2] = {0, 0};

/**
 *
 * Seeds title-screen random choices from the current vertical sync count.
 *
 */
void title_init_rand() {
    srand(mgGetVSyncCount());
}

/**
 *
 * Applies the saved sound channel setting to the sound manager.
 *
 */
void SetSoundMode() {
    CSaveData *save = GetSaveData();

    if (save != nullptr) {
        SV_CONFIG_OPTION *config = &save->config;

        if (config != nullptr) {
            if (config->sound_mode == 0) {
                CSnd.SetStereoMode(1);
                return;
            }
        }

        CSnd.SetStereoMode(0);
    }
}

/**
 *
 * Clears the title extras flags before processing title input.
 *
 */
void InitTitleOmakeFlag() {
    TitleOmakeFlag = 0;
    OmakeFlag = 0;
}

/**
 *
 * Marks a title extra as selected.
 *
 */
void TitleOmakeOn() {
    TitleOmakeFlag = 1;
}

int CheckOmakeFlag() {
    return TitleOmakeFlag;
}

void InitOmakeEnv(int type, INIT_LOOP_ARG *arg, int *loop_no) {
    int map_no = -1;
    int mode = 0;
    int item_mode = 0;
    int event_no = 0;
    int floor_no = 0;

    if (type == OMAKE_TYPE_GYORACE) {
        item_mode = 0x10;
        event_no = 0x64;
        map_no = SearchMapNo("i03h04");
        mode = 1;
    }

    if (type == OMAKE_TYPE_DUNGEON) {
        event_no = 6000;
        map_no = 0;
        floor_no = 0;
        item_mode = 0xF;
        mode = 2;
    }

    if (loop_no != nullptr) {
        *loop_no = mode;
    }

    if (arg != nullptr) {
        arg->event_no = event_no;
        arg->map_no = map_no;
        arg->floor_no = floor_no;
    }

    OmakeFlag = 1;
    DebugGetItem(&GetSaveData()->user_data, item_mode);
}

void TitleInit(INIT_LOOP_ARG arg) {
    mgInitFont();
    mgInitLighting();
    mgInitActiveLighting();
    SetCurrentDir(nullptr);
    TitleScene = GetMainScene();
    TitleScene->Initialize();
    DNG_BATTLE_AREA *area = &TitleScene->battle_area;

    if (area != nullptr) {
        area->battle_clear = 1;
        area->battle_bgm_state = DNG_BGM_MAP;
        area->battle_bgm_vol = 0.0f;
        area->camera_mode = DNG_CAMERA_FOLLOW;
        area->pause_flag = 0;
        area->timer = 0;
        area->minimap_reveal = 0;
        area->quake_count = 0;
        area->script.running = 0;
        area->subject_counter = 0;
        area->practice_actions = 0;
        area->floor_status = 0;
        area->weather = DNG_WEATHER_NORMAL;
        area->lock_on_mode = DNG_LOCK_ON_NEAREST;
    }

    InitTitleOmakeFlag();
    PlayTimeCount(0);
    TitleHDDCheckFlag = 1;

    if (LanguageCode > 0) {
        TitleHDDCheckFlag = 0;
    }

    TitleBootEventNo = arg.event_no;
    mgCMemory *main_stack = GetMainStack();
    main_stack->stClearUsed();
    main_stack->stSetLocked(false);
    mgCMemory  packet0;
    mgCMemory  packet1;
    mgCMemory  data0;
    mgCMemory  data1;
    u_long128 *vif0 = main_stack->stAlloc64(10000);
    u_long128 *vif1 = main_stack->stAlloc64(10000);
    mgInitVif1Packet(vif0, vif1, 160000);
    packet0.stSetBuffer(main_stack->stAlloc64(30000), 30000);
    packet1.stSetBuffer(main_stack->stAlloc64(30000), 30000);
    data0.stSetBorrowedBuffer(*main_stack, std::span(main_stack->stAlloc64(60000), 60000));
    data1.stSetBorrowedBuffer(*main_stack, std::span(main_stack->stAlloc64(60000), 60000));
    const int title_size = dc2::session::active.home ? 3100000 : 1300000;
    DataBuffer.stSetBuffer(main_stack->stAlloc64(title_size), title_size);
    mgSetPacketBuffer(&packet0, &packet1);
    mgSetDataBuffer(&data0, &data1, 1);
    mgSetBackGround(0.0f, 0.0f, 0.0f, 128.0f);
    if (dc2::session::active.home) SetTextureTable(visitor_block + visitor_count, 512, &DataBuffer);
    else SetTextureTable(0x73, 0x60, &DataBuffer);
    DataBuffer.Align64();
    TitleInfo = new (DataBuffer.Alloc(0x1C)) TITLE_INFO;
    GamePad__2.SetAutoRepeat(PAD_UP | PAD_DOWN, 0xF, 4);
    GamePad__2.MenuModeOn(0x78);

    if (GameBootInit == 0) {
        TitleBootEventNo = 0;
        TitleBootInit();
        TitleInfo->mode = TITLE_MODE_MC_CHECK;
        TitleInfo->next_mode = TITLE_MODE_NONE;
        return;
    }

    TitleBootInit();
}

/**
 *
 * Loads the title scene, menu resources, sound, and boot-time memory card state.
 *
 */
static void TitleBootInit() {
    RushMovie = new (DataBuffer.Alloc(Align16Blocks(sizeof(CMovie)) + 2)) CMovie;
    TitleMCFuncFlag = 1;
    TitleMCCheckNow = 0;
    TitleMainMCCheckPhase = 0;
    TitleMCCheck = dc2::mc::CreateManager(DataBuffer, TitleMCCheck);
    if (TitleMCCheck == nullptr) {
        return;
    }
    TitleMCCheck->Initialize(&DataBuffer);
    TitleCamera = new (DataBuffer.Alloc(0xE)) mgCCameraFollow(40.0f, 30.0f, 0.0f, 8.0f);
    TitleCamera2 = new (DataBuffer.Alloc(9)) mgCCamera(8.0f);
    WaveTable__3 = new (DataBuffer.Alloc(0x123)) CWaveTable;
    mgCTextureManager *textures = &mgTexManager;
    DataBuffer.Align64();
    const bool home = dc2::session::active.home;
    const int map_size = home ? 0x180000 : 0x40000;
    u_long128 *map_top = DataBuffer.Alloc(home ? map_size : 0x60000);
    TitleMapBuffer.stSetChildBuffer(DataBuffer, map_top, map_size);
    if (home) visitor_memory.stSetChildBuffer(DataBuffer, DataBuffer.Alloc(visitor_space), visitor_space);
    tour = {};
    continue_frame = 0;
    if (home && std::filesystem::is_regular_file(PathsSaveRoot() / "home.fixture")) {
        if (const char *view = std::getenv("DC2_TITLE_VIEW")) {
            for (int i = 1; i < int(std::size(views)); ++i)
                if (std::string_view(view) == views[i].map) tour.preview = i;
            if (std::string_view(view) == "cycle") tour.duration = 2 * fade_frames;
        }
    }
    TitleWorkBuffer.stSetChildBuffer(DataBuffer, DataBuffer.Alloc(0x2800), 0x2800);
    TitleProjection = 800.0f;
    TitleScene->read_buffer_storage = dc2::memory::ArenaBuffer::Bind(TitleMapBuffer, dc2::memory::RemainingBytes(TitleMapBuffer), &DataBuffer);
    TitleScene->AssignCamera(0, TitleCamera, nullptr);
    TitleScene->AssignCamera(1, TitleCamera2, nullptr);
    TitleScene->active_camera = 0;
    TitleScene->before_camera = 0;
    TitleScene->SetStack(1, &TitleMapBuffer);
    TitleScene->work_stack = &TitleWorkBuffer;
    int map_no = {};
    u8 *map_buffer = reinterpret_cast<u8 *>(DataBuffer.stGetTop());
    map_no = SearchMapNo("s19");
    TitleScene->active_map = 0;
    MapJumpMapInfo    main_map;
    SCN_LOADMAP_INFO2 load_info;
    main_map.stack_no = 1;
    main_map.map_no = 0;
    main_map.efp_tex_block = 0x64;
    main_map.tex_block = 0;
    main_map.load_buf = map_buffer;
    SetMainMapInfo(&main_map);
    GetLoadMapInfo(&load_info, map_no);
    load_info.sky_tex_block = 0x6B;
    load_info.load_sky = 1;
    load_info.place_parts_max = 0x190;
    TitleScene->DeleteMap(0, 1);
    TitleScene->LoadMap(0, &load_info, 0);
    TitleScene->SetNowMapNo(map_no);
    TitleScene->SetActive(SCENE_DATA_MAP, 0);
    TitleMap = TitleScene->GetMap(TitleScene->active_map);
    int file_size = {};
    int logo_file_size = {};

    if (LoadFile2("textures/img/water_ref.json", dc2::memory::RemainingBytes(DataBuffer), &logo_file_size, 0) != 0) {
        textures->EnterIMGFile(reinterpret_cast<u_char *>(DataBuffer.Alloc(Align16Blocks(logo_file_size))), 0x6A, nullptr, nullptr);
    }

    textures->EnterTexture(0x6A, "water_work", nullptr, mgScreenWidth, mgScreenHeight, 0x20, nullptr, 0, 0);
    char lang_file[0x40];
    std::snprintf(lang_file, sizeof(lang_file), "textures/title/title%d.json", LanguageCode);
    LoadFile2(lang_file, dc2::memory::AvailableFrom(DataBuffer, map_buffer), &file_size, 0);
    DataBuffer.Alloc(Align16Blocks(file_size));
    textures->EnterIMGFile(map_buffer, 0x40, nullptr, nullptr);
    Tex_TitleBG = textures->GetTexture("bg", -1);
    Tex_Chronicle = textures->GetTexture("chro", -1);
    Tex_Logo = textures->GetTexture("moji", -1);
    Tex_Plate = textures->GetTexture("plate", -1);
    Tex_TitleLight = textures->GetTexture("kage", -1);
    Tex_TitleCursor = textures->GetTexture("mnmain", -1);
    Tex_TrialMsg = textures->GetTexture("tr_mes", -1);
    Tex_TitleBG2 = textures->GetTexture("bg2", -1);
    DataBuffer.Align64();
    const auto save_directory = dc2::menu::ReadMenuFile("save.pac");
    for (auto &icon : MC_ICON_Data) {
        icon.resource = dc2::assets::ReadDirectoryMember(save_directory, icon.name);
    }

    TitleMCCheck->SetIconData(MC_ICON_Data, 0);
    textures->DeleteBlock(0x43);
    RushWork = textures->EnterTexture(0x43, "moviework", nullptr, mgScreenWidth, mgScreenHeight, mgScreenDepth, nullptr, 0, 0);
    DataBuffer.Align64();
    u_long128 *push_start_img = DataBuffer.stGetTop();

    if (LoadFile2("textures/meswin/pushstart.json", dc2::memory::AvailableFrom(DataBuffer, push_start_img), &file_size, 0) != 0) {
        textures->EnterIMGFile(reinterpret_cast<u_char *>(push_start_img), 0x43, nullptr, nullptr);
    }

    RushStart = textures->GetTexture("pushstart", 0x43);
    DataBuffer.Alloc(Align16Blocks(file_size));
    auto *sound_workspace = DataBuffer.Alloc(0x280);
    title_sound_buffer.stSetChildBuffer(DataBuffer, sound_workspace, 0x280);
    DataBuffer.Align64();
    textures->EnterIMGFile(GetGaijiImgPtr(), 0x46, nullptr, nullptr);
    ReLoadFontTexture(0x46);
    DataBuffer.Align64();
    MenuArg.mes_tex_block = 0x46;
    MenuArg.scene = TitleScene;
    MenuArg.tex_block_top = 0x54;
    MenuArg.tex_block_num = 0x10;
    MenuArg.pack = reinterpret_cast<u_int *>(DataBuffer.stGetTop());
    file_size = LoadFileMenu("men0.pac", dc2::memory::AvailableFrom(DataBuffer, MenuArg.pack), MENU_FILE_LOAD_DIRECT);
    DataBuffer.Alloc(Align16Blocks(file_size));
    DataBuffer.Align64();
    CActionChara *chara = new (DataBuffer.Alloc(Align16Blocks(sizeof(CActionChara)) + 2)) CActionChara;
    chara->Initialize(nullptr);
    TitleScene->AssignChara(0, dc2::scene::CharacterResource::FromArena(DataBuffer, *chara), "mm");
    DataBuffer.Align64();
    u_long128 *sound_buffer = DataBuffer.stGetTop();
    TitleScene->LoadSound(0x1F4, dc2::memory::AvailableFrom(DataBuffer, sound_buffer));
    TitleScene->StopEnvBGM();
    sndWaitTransBd();
    LoadFile2("snd2/event/EV_600_000.sound.json", dc2::memory::AvailableFrom(DataBuffer, sound_buffer), &file_size, 0);
    sndInitPort(4);
    TitleEventSound = sndLoadSound(SND_PORT_EVENT, reinterpret_cast<u_int *>(sound_buffer), &title_sound_buffer);
    DataBuffer.Align64();
    int        read_capacity = DataBuffer.stGetRest();
    u_long128 *read_top = DataBuffer.stGetTop();
    Stack_ReadBuff.stSetBorrowedBuffer(DataBuffer, std::span<u_long128>(read_top, static_cast<std::size_t>(read_capacity)));
    BindReadBuffer(dc2::memory::RemainingBytes(Stack_ReadBuff), Stack_ReadBuff, GetMainStack());
    TitleScene->read_buffer_storage = ReadBufferLease();
    TitleScene->fade.Initialize();
    DCRuncherMode = 0;
    DCRuncherCounter = 0;

    if (TitleBootEventNo == 1) {
        TitleInfo->mode = TITLE_MODE_RUSH_MOVIE;
        TitleInfo->next_mode = TITLE_MODE_NONE;
    } else if (TitleBootEventNo == 0) {
        if (GameBootInit == 0) {
            TitleInfo->mode = TITLE_MODE_MC_CHECK;
            TitleInfo->next_mode = TITLE_MODE_NONE;

            if (TitleHDDCheckFlag != 0) {
                HDDINFO.connect = HddConectCheck(&HDDINFO.hdd_state);
                HDDINFO.app_install = CheckAppInstallForTitle();
                HDDINFO.install_space = CheckInstallSpace();
            }

            TitleMCCheck->InitForMC();
            TitleMCCheckInit(1);
            GameBootInit = 1;
        } else {
            TitleInfo->mode = TITLE_MODE_TITLE;
            TitleInfo->next_mode = TITLE_MODE_NONE;
            TitleModeInit();
            TitleInfo->select = TitleSelectInit;
        }
    }
}

void TitleExit() {
    home_idle = {};
    home_credit = {};
    PresentHideOverlay(false);
    if (dc2::session::active.home && tour.index) ClearVisitors();
    if (CheckOmakeFlag() != 0) {
        OmakeFlag = 1;
    }

    dc2::log::PrintGame("OMAKE : %d\n", OmakeFlag);
    sndSeAllStop(-1);
    GamePad__2.AutoRepeatOff();
    GamePad__2.MenuModeOff();
    mgFrameRate = native60::FieldsPerFrame(2);
    mgCloseFont();
}

// Only consume a launcher selection once. Never interpret it as an arbitrary
// path or rely on row order, which can change when autosaves are refreshed.
static bool ContinueSessionSave() {
    campaign::Destination target{};
    if (!dc2::session::active.Continue(target)) return false;
    MenuArg.result[0] = target.loop;
    MenuArg.result[1] = target.map;
    MenuArg.result[2] = target.dungeon;
    MenuArg.result[3] = target.floor;
    MenuArg.result[4] = target.tree;
    return true;
}

int TitleLoop() {
    if (DebugFlag != 0 && GamePad__2.On(PAD_START) != 0 && GamePad__2.On(PAD_SELECT) != 0) {
        mgCloseFont();

        if (TitleInfo->mode == TITLE_MODE_RUSH_MOVIE) {
            RushMovie->Term();
            RushMovie->SwitchThread();
        }

        return 1;
    }

    int result = 0;
    int next_loop = 0;
    int menu_closed = 0;

    switch (TitleInfo->mode) {
        case TITLE_MODE_LANG_SELECT:
            if (TitleLangSelKey() != 0) {
                TitleInfo->next_mode = TITLE_MODE_MC_CHECK;
            }

            break;
        case TITLE_MODE_MC_CHECK:
            if (TitleMCCheckKey() != 0) {
                TitleMCCheck->FinishForMC();
                TitleInfo->next_mode = TITLE_MODE_COPYRIGHT;
            }

            break;
        case TITLE_MODE_COPYRIGHT:
            if (TitleCopyRightStep() != 0) {
                TitleInfo->next_mode = TITLE_MODE_TITLE;
            }

            break;
        case TITLE_MODE_RUSH_MOVIE: {
            int rush = RushMovieKey();

            if (rush != 0) {
                TitleInfo->next_mode = TITLE_MODE_TITLE;

                if (rush == TITLE_KEY_RUSH_MOVIE) {
                    next_loop = 3;
                    TitleInfo->next_mode = TITLE_MODE_NONE;
                }

                if (rush == TITLE_KEY_DEMO_TIMEOUT) {
                    next_loop = 5;
                }
            }

            break;
        }
        case TITLE_MODE_TITLE: {
            const bool home = dc2::session::active.home;
            const bool in_home = home && TitlePhase == TITLE_PHASE_MENU;
            if (home && StepHomeIdle()) {
                AdvanceTour();
                break;
            }
            const auto action = in_home && !dc2::session::active.pending ? desktop_ui::RunHome() : desktop_ui::HomeAction::None;
            if (action == desktop_ui::HomeAction::Load) {
                continue_frame = 1;
                title_volume = TitleScene->GetEnvBGMVol();
            }
            if (continue_frame && continue_frame <= depart_frames) {
                // Keep the selected tile and the moving world until the last black frame.
                // Never start another map load while departing.
                if (tour.frame + 1 < tour.duration) AdvanceTour();
                TitleScene->SetEnvBGMVol(title_volume * (1 - Ease(float(continue_frame) / depart_frames)));
                ++continue_frame;
                break;
            }
            if (ContinueSessionSave()) {
                if (continue_frame) dc2::session::active.arrival_seconds = dc2::session::arrival_duration;
                continue_frame = 0;
                TitleMCCheck->FinishForMC();
                next_loop = 2;
                break;
            }
            if (continue_frame) {
                continue_frame = 0;
                TitleScene->SetEnvBGMVol(title_volume);
                TitleScene->fade.FadeIn(20);
                desktop_ui::ResetHome(OmakePlayEnableAttr);
                break;
            }
            if (home && TitlePhase <= TITLE_PHASE_MENU) AdvanceTour();
            if (in_home) {
                TitlePushStart_AlphaPlus = 0;
                CalcMenuAdd(&TitleInfo->title_alpha, -8.0f, 0.0f);
                CalcMenuAdd(&TitleInfo->menu_alpha, 12.0f, 128.0f);
                CalcMenuAdd(&TitleInfo->cursor_alpha, 12.0f, 128.0f);
                CalcPushAlpha(0, &TitleInfo->push_alpha);
                if (action == desktop_ui::HomeAction::Title) {
                    TitlePhase = TITLE_PHASE_PUSH_START;
                    TitlePushStart_AlphaPlus = 1;
                    TitleInfo->idle_count = 0;
                } else if (action == desktop_ui::HomeAction::Spheda || action == desktop_ui::HomeAction::FreeRace) {
                    TitleInfo->omake_num = !!(OmakePlayEnableAttr & OMAKE_ENABLE_DUNGEON) +
                                           !!(OmakePlayEnableAttr & OMAKE_ENABLE_GYORACE);
                    TitleInfo->omake_select = TitleInfo->omake_num == 2 && action == desktop_ui::HomeAction::FreeRace;
                    std::fprintf(stderr, "home: extra=%s\n", action == desktop_ui::HomeAction::FreeRace ? "race" : "spheda");
                    TitlePhase = TITLE_PHASE_OMAKE;
                    TitleScene->fade.FadeOut(0x1E, 0.0f, 0.0f, 0.0f);
                } else if (action == desktop_ui::HomeAction::NewGame) {
                    std::fprintf(stderr, "home: new game\n");
                    TitlePhase = TITLE_PHASE_NEW_GAME;
                    TitleScene->fade.FadeOut(0x28, 0.0f, 0.0f, 0.0f);
                }
            } else {
                result = TitleModeKey();
            }

            if (result != 0) {
                TitleMCCheck->FinishForMC();
            }

            if (result == TITLE_KEY_START_GAME) {
                next_loop = 1;
            }

            if (result == TITLE_KEY_RUSH_MOVIE) {
                result = 0;
                TitleInfo->next_mode = TITLE_MODE_RUSH_MOVIE;
                RushInfo.movie_no = 0;
            }

            if (result == TITLE_KEY_CONTINUE || result == TITLE_KEY_OPTION || result == TITLE_KEY_NEW_GAME) {
                TitleInfo->next_mode = TITLE_MODE_MENU;

                if (result == TITLE_KEY_NEW_GAME) {
                    InitSaveData();
                    DebugGetItem(nullptr, 1);
                    MenuArg.param[0] = 0;
                    MenuArg.open_type = MENU_OPEN_COSTUME;
                    GetUserDataMan()->SetChrEquipDirect(1, 0x7F);
                    GetUserDataMan()->SetChrEquipDirect(1, 0x85);
                    GetUserDataMan()->SetChrEquipDirect(1, 0x10A);
                    GetUserDataMan()->SetChrEquipDirect(1, 0x6E);
                    GetUserDataMan()->SetChrEquipDirect(1, 0x5B);

                    if (OmakePlayEnableAttr & OMAKE_ENABLE_COSTUME) {
                        MenuArg.param[0] = 1;
                        GetUserDataMan()->SetCostumeBit(CostumeOptionEnv);
                    }
                }

                if (result == TITLE_KEY_CONTINUE) {
                    MenuArg.open_type = MENU_OPEN_TITLE_SAVE;
                }

                if (result == TITLE_KEY_OPTION) {
                    MenuArg.open_type = MENU_OPEN_OPTION;
                }

                result = 0;
            }

            if (result == TITLE_KEY_HDD_INSTALL) {
                result = 0;
                TitleInfo->next_mode = TITLE_MODE_HDD_INSTALL;
            }

            if (result == TITLE_KEY_OMAKE) {
                MenuArg.param[0] = 0;
                result = 0;
                MenuArg.open_type = MENU_OPEN_TITLE_SUBGAME_SAVE;
                TitleInfo->next_mode = TITLE_MODE_SUBGAME_MENU;
            }

            if (result == TITLE_KEY_DEMO_QUIT) {
                next_loop = 4;
            }

            if (result == TITLE_KEY_DEMO_TIMEOUT) {
                next_loop = 5;
            }

            break;
        }
        case TITLE_MODE_MENU:
        case TITLE_MODE_SUBGAME_MENU:
            result = MenuMainKey();

            if (result != 0) {
                if (TitleInfo->mode != TITLE_MODE_SUBGAME_MENU) {
                    TitleScene->StopBGM(0);
                    TitleScene->LoadBGM(TitleInfo->bgm_status.load_no, dc2::memory::RemainingBytes(Stack_ReadBuff));
                    TitleScene->SetActiveBgmStatus(&TitleInfo->bgm_status);
                    TitleScene->PlayEnvBgm();
                }

                result = 0;

                if (MenuArg.end_code == MENU_END_LOAD) {
                    next_loop = 2;
                } else if (MenuArg.end_code == MENU_END_COSTUME) {
                    next_loop = 1;
                } else if (MenuArg.end_code == MENU_END_SUBGAME_LOAD) {
                    next_loop = 11;
                } else {
                    dc2::memory::CopyTrackedBytes(&TitleInfo->config, &GetSaveData()->config, sizeof(SV_CONFIG_OPTION));
                    TitleInfo->next_mode = TITLE_MODE_TITLE_RETURN;
                }

                menu_closed = 1;
            }

            break;
        case TITLE_MODE_HDD_INSTALL:
            result = TitleHDDInstallKey();

            if (result != 0) {
                TitleInfo->next_mode = TITLE_MODE_TITLE_RETURN;
                result = 0;
                TitleScene->PlayEnvBgm();
            }

            break;
    }

    if (dc2::session::active.home && TitleInfo->mode == TITLE_MODE_TITLE) {
        const auto &session = dc2::session::active;
        if (!session.home_track.expired()) home_credit.Step(session.home_recording);
        else home_credit = {};
        // Let the reverb tail decay during the last half second of s19.
        constexpr int tail = 30;
        const float exit_gain = tour.failed ? 1.f : Ease(float(tour.duration - tour.frame - tail) / fade_frames);
        SoundSetHomeCaveGain(tour.index == 0 ? std::min(TourVisibility(), exit_gain) : 0.f);
    }
    TitleScene->fade.FadeStep();
    TitleDraw();
    TitleScene->fade.Draw();
    if (continue_frame || dc2::session::active.arrival_seconds > 0)
        DrawMenuFillBox(continue_frame ? int(128 * Ease(float(continue_frame - 1) / depart_frames)) : 128, 0, 0, 0);

    if (0 < next_loop) {
        title_init_rand();
    }

    if (menu_closed != 0) {
        MenuMainExit();
        GamePad__2.SetAutoRepeat(PAD_UP | PAD_DOWN, 0xF, 4);
        GamePad__2.MenuModeOn(0x78);
    }

    const bool plus = next_loop == 2 && campaign::BeginPlus();
    if (next_loop == 1 || plus) {
        TitleScene->skip_load_bgm = 1;
        TitleScene->StopEnvBGM();
        INIT_LOOP_ARG arg;
        arg.event_no = 0x3F2;
        arg.map_no = 0;
        arg.floor_no = 0x14;
        NextLoop(LOOP_DUNGEON, arg);
        PlayTimeCount(1);
        dc2::memory::CopyTrackedBytes(&GetSaveData()->config, &TitleInfo->config, sizeof(SV_CONFIG_OPTION));
        CUserDataManager *user = GetUserDataMan();
        if (!plus) {
            user->SetChrEquipDirect(0, MenuArg.result[0]);
            user->SetChrEquipDirect(0, MenuArg.result[1]);
            user->SetChrEquipDirect(0, MenuArg.result[2]);
        }
        user->LeavePartyMember(0);
        user->JoinPartyMember(1);
        user->EnableCharaChange(1);
        user->SetActiveChrNo(1);

        if (CheckHDDInstall() != 0) {
            ChangeHddFile();
        }

        return 1;
    }

    if (next_loop == 2) {
        INIT_LOOP_ARG arg;
        CSaveData    *save = GetSaveData();
        int           loop_no = MenuArg.result[0];
        int           event_no = 100;
        int           floor_no = 0;
        int           map_no = MenuArg.result[1];
        int           dng_map_no = -1;

        if (map_no == 10) {
            map_no = save->sub_map_no;

            if (map_no < 10 || map_no > 14) {
                map_no = 10;
            }
        }

        if (loop_no == 2) {
            map_no = MenuArg.result[2];
            floor_no = MenuArg.result[3];

            if (MenuArg.result[4] == 1) {
                event_no = 1000;
                dng_map_no = GetDngMapNo(map_no);
            } else {
                arg.mc_load = 1;
                event_no = 0x3F2;
            }
        }

        if (loop_no == 1) {
            arg.mc_load = 1;
        }

        if (CheckStartChapter8(save) != 0) {
            map_no = SearchMapNo("m02");
        }

        if (static_cast<s8>(save->skip_load_bgm) != 0) {
            TitleScene->skip_load_bgm = 1;
            save->skip_load_bgm = 0;
        }

        SetSoundMode();
        PlayTimeCount(1);
        TitleScene->StopEnvBGM();
        arg.map_no = map_no;
        arg.event_no = event_no;
        arg.floor_no = floor_no;
        NextLoop(loop_no, arg);

        if (CheckHDDInstall() != 0) {
            ChangeHddFile();
        }

        TitleScene->SetNowMapNo(save->prev_map_no);

        if (0 <= dng_map_no) {
            TitleScene->SetNowMapNo(dng_map_no);
        }

        return 1;
    }

    if (next_loop == 3) {
        if (RushInfo.skipped == 0) {
            demoAttractComplete();
        }

        if (RushInfo.skipped == 1) {
            demoAttractInterrupted();
        }

        return 1;
    }

    if (next_loop == 4) {
        demQuit();
        return 1;
    }

    if (next_loop == 5) {
        demoQuitTimeOut();
        return 1;
    }

    if (next_loop == 11) {
        int omake_type = OMAKE_TYPE_DUNGEON;

        if (TitleInfo->omake_num == 2) {
            if (TitleInfo->omake_select == 1) {
                omake_type = OMAKE_TYPE_GYORACE;
            }
        } else {
            if (OmakePlayEnableAttr & OMAKE_ENABLE_DUNGEON) {
                omake_type = OMAKE_TYPE_DUNGEON;
            }

            if (OmakePlayEnableAttr & OMAKE_ENABLE_GYORACE) {
                omake_type = OMAKE_TYPE_GYORACE;
            }
        }

        InitSaveData();
        dc2::memory::CopyTrackedBytes(&GetSaveData()->config, &TitleInfo->config, sizeof(SV_CONFIG_OPTION));
        SetSoundMode();
        PlayTimeCount(1);
        TitleScene->StopEnvBGM();
        INIT_LOOP_ARG arg;
        int           loop_no = {};
        InitOmakeEnv(omake_type, &arg, &loop_no);
        if (dc2::session::active.home)
            std::fprintf(stderr, "home: start extra loop=%d event=%d\n", loop_no, int(arg.event_no));
        GyoraceSubGameInitData();

        if (omake_type == OMAKE_TYPE_DUNGEON) {
            TitleScene->skip_load_bgm = 1;
        }

        TitleOmakeOn();
        NextLoop(loop_no, arg);
        return 1;
    }

    if (TitleInfo->next_mode > TITLE_MODE_NONE) {
        u_long128 *language_buffer = {};
        switch (TitleInfo->next_mode) {
            case TITLE_MODE_RUSH_MOVIE:
                RushInfo.phase = RUSH_PHASE_INIT;
                break;
            case TITLE_MODE_COPYRIGHT:
                TitleCopyRightInit();
                break;
            case TITLE_MODE_MC_CHECK:
                TitleBootEventNo = 0;
                GetMainScene()->read_buffer_storage = dc2::memory::ArenaBuffer::Bind(DataBuffer, dc2::memory::RemainingBytes(DataBuffer), GetMainStack());
                language_buffer = DataBuffer.stGetTop();
                BindReadBuffer(dc2::memory::RemainingBytes(DataBuffer), DataBuffer, GetMainStack());
                LanguageChange(GetSelectLanguageNo(), language_buffer);
                TitleBootInit();
                TitleInfo->next_mode = TITLE_MODE_MC_CHECK;
                break;
            case TITLE_MODE_TITLE:
            case TITLE_MODE_TITLE_RETURN: {
                s16 select = TitleInfo->select;
                TitleModeInit();
                TitleInfo->select = TitleSelectInit;

                if (TitleInfo->next_mode == TITLE_MODE_TITLE_RETURN) {
                    TitleInfo->select = select;
                    TitleInfo->menu_alpha = 128.0f;
                    TitleInfo->cursor_alpha = 128.0f;
                    TitleInfo->title_alpha = 0.0f;
                    TitlePhase = TITLE_PHASE_MENU;
                }

                TitleInfo->next_mode = TITLE_MODE_TITLE;
                break;
            }
            case TITLE_MODE_MENU:
            case TITLE_MODE_SUBGAME_MENU: {
                TitleScene->StopEnvBGM();

                if (TitleInfo->next_mode == TITLE_MODE_MENU) {
                    TitleScene->GetActiveBgmStatus(&TitleInfo->bgm_status);
                    TitleScene->StopBGM(0);
                    TitleScene->LoadBGM(0x30, TitleScene->GetReadBufferBytes());
                    TitleScene->PlayBGM(0, -1, 1.0f);
                } else {
                    CSubGameData *sub_game = GetSubGameSaveData();

                    if (sub_game != nullptr) {
                        sub_game->Initialize();
                    }
                }

                TitleProjection = 800.0f;
                dc2::memory::CopyTrackedBytes(&GetSaveData()->config, &TitleInfo->config, sizeof(SV_CONFIG_OPTION));
                Stack_ReadBuff.stReset();
                int        rest = Stack_ReadBuff.stGetRest();
                u_long128 *top = Stack_ReadBuff.stGetTop();
                title_menu_buffer.stSetBorrowedBuffer(Stack_ReadBuff, std::span(top, static_cast<std::size_t>(rest)));
                Stack_ReadBuff.Alloc(0x40000);
                MenuArg.stack = &title_menu_buffer;
                MenuArg.chara_stack = &Stack_MenuCharaBuff_Fix;
                MenuArg.base_chara_stack = TitleInfo->chara_stack;
                MenuMainInit(&MenuArg);
                break;
            }
            case TITLE_MODE_HDD_INSTALL:
                TitleScene->StopEnvBGM();
                TitleHDDInstallInit();
                break;
        }

        mgSetBackGround(0.0f, 0.0f, 0.0f, 128.0f);
        TitleInfo->mode = TitleInfo->next_mode;
        TitleInfo->next_mode = TITLE_MODE_NONE;
    }

    return result;
}

/**
 *
 * Draws the title phase currently selected by the title state.
 *
 */
void TitleDraw() {
    mgSetRenderInfo(TitleProjection, 3.0f, 30000.0f);

    switch (TitleInfo->mode) {
        case TITLE_MODE_LANG_SELECT:
            TitleLangSelDraw();
            break;
        case TITLE_MODE_MC_CHECK:
            TitleMCCheckDraw();
            break;
        case TITLE_MODE_COPYRIGHT:
            TitleCopyRightDraw();
            break;
        case TITLE_MODE_RUSH_MOVIE:
            RushMovieDraw();
            break;
        case TITLE_MODE_TITLE:
            TitleModeDraw();
            if (dc2::session::active.home) {
                const float hud = HomeVisibility();
                const float credit = std::max(hud, Ease(home_credit.Visibility()));
                desktop_ui::DrawHomeMusic(hud * Ease(TitleInfo->title_alpha / 128.0f), int(128 * credit));
            }
            break;
        case TITLE_MODE_MENU:
        case TITLE_MODE_SUBGAME_MENU:
            MenuMainDraw();
            break;
        case TITLE_MODE_HDD_INSTALL:
            TitleHDDInstallDraw();
            break;
    }
}

/**
 *
 * Loads and starts the opening movie and resets its skip and fade state.
 *
 */
void InitRushMovie(int movie_no) {
    mgFrameRate = native60::FieldsPerFrame(2);
    TitleScene->StopEnvBGM();
    mgTexManager.ReloadTexture(0x43, (sceVif1Packet *) nullptr);
    RushMovie->Load("movie/RUSH.mp4", 512, 416, true, false);
    RushMovie->Play("moviework");
    RushMovie->SwitchThread();

    while (RushMovie->IsStarted() == 0) {
        RushMovie->SwitchThread();
    }

    RushInfo.count = 0;
    RushInfo.unk_10 = 0x3FFF;
    RushInfo.skipped = 0;
    RushInfo.unk_c = 0;
    TitleScene->fade.Initialize();
    RushInfo.push_alpha = 0.0f;
    TitlePushStart_AlphaPlus = 1;
    debug_start_drawflag = 0;
}

/**
 *
 * Advances the opening movie and handles skip input and its exit result.
 *
 */
int RushMovieKey() {
    switch (RushInfo.phase) {
        case RUSH_PHASE_INIT:
            InitRushMovie(RushInfo.movie_no);
            break;
        case RUSH_PHASE_PLAY: {
            int end = 0;
            int pressed = 0;

            if (GamePad__2.Down(PAD_START) || GamePad__2.Down(PAD_CIRCLE) || GamePad__2.Down(PAD_CROSS)) {
                pressed = 1;
                RushInfo.skipped = pressed;
                DCSelectedMovie = pressed;
            }

            if ((RushInfo.count > 0 && pressed) || RushMovie->EndCheck()) {
                end = 1;
            }

            if (DebugFlag != 0 && GamePad__2.Down(PAD_R1 | PAD_R2)) {
                debug_start_drawflag ^= 1;
            }

            if (end) {
                TitleScene->fade.Initialize();
                TitleScene->fade.FadeOut(50, 0.0f, 0.0f, 0.0f);
                RushInfo.phase = RUSH_PHASE_FADE_OUT;
            }

            break;
        }
        case RUSH_PHASE_FADE_OUT:
            if (TitleScene->fade.FadeCheck() || RushMovie->EndCheck()) {
                RushInfo.phase = RUSH_PHASE_END;

                if (DCRuncherMode != 0) {
                    if (DCSelectedMovie == 0 && LanguageCode == 1) {
                        return TITLE_KEY_DEMO_TIMEOUT;
                    }

                    if (DCSelectedMovie == 1) {
                        DCRuncherCounter = 0;
                    }
                }

                if (TitleBootEventNo == 1) {
                    return TITLE_KEY_RUSH_MOVIE;
                }

                return TITLE_KEY_START_GAME;
            }

            break;
        case RUSH_PHASE_END:
            break;
    }

    RushInfo.count++;

    if (RushInfo.count > PAL_TIMING(750, 900)) {
        CalcPushAlpha(1, &RushInfo.push_alpha);
    }

    return 0;
}

/**
 *
 * Draws the opening movie and its overlays for the current movie phase.
 *
 */
void RushMovieDraw() {
    mgTexManager.ReloadTexture(0x43, (sceVif1Packet *) nullptr);
    RushMovie->SwitchThread();

    switch (RushInfo.phase) {
        case RUSH_PHASE_INIT:
            RushInfo.phase = RUSH_PHASE_PLAY;
            break;
        case RUSH_PHASE_FADE_OUT:
        case RUSH_PHASE_PLAY:
        case RUSH_PHASE_END: {
            CPreSprite sprite;
            sprite.Initialize(nullptr, nullptr);
            sprite.Preset2D();
            sprite.AlphaBlendEnable(0);
            sprite.TextureMapEnable(1);
            sprite.Begin(MG_PRIM_SPRITE);
            sprite.Color(0, 0, 0, 128);
            sprite.SetIRect(0, 0, mgScreenWidth, mgScreenHeight, 0, 0);
            sprite.Texture(RushWork);
            sprite.Color(128, 128, 128, 128);
            sprite.SetIStretch(0, 0, mgScreenWidth, mgScreenHeight, 0, 0, mgScreenWidth, 416);
            sprite.End();
            break;
        }
    }

    if (RushInfo.phase == RUSH_PHASE_END) {
        RushInfo.phase = RUSH_PHASE_INIT;
        RushMovie->Term();
        RushMovie->SwitchThread();
    }
}

/**
 *
 * Sets up the title menu, its scene, cursor, and initial fade.
 *
 */
void TitleModeInit() {
    home_idle = {};
    home_credit = {};
    PresentHideOverlay(false);
    if (dc2::session::active.home) {
        CostumeOptionEnv = 0;
        OmakePlayEnableAttr = SaveSlotScan(true).TitleUnlocks(&CostumeOptionEnv) | SubGameUnlocks();
        desktop_ui::ResetHome(OmakePlayEnableAttr, TitleInfo->mode == TITLE_MODE_SUBGAME_MENU);
        std::fprintf(stderr, "home: unlocks=%d\n", OmakePlayEnableAttr);
        TitleInfo->config = GetSaveData()->config;
    }
    TitleScene->PlayEnvBgm();
    mgFrameRate = native60::FieldsPerFrame(1);
    TitleInfo->select = 0;
    TitlePhase = TITLE_PHASE_WAIT;
    TitleInfo->idle_count = 0;
    TitleScene->fade.Initialize();
    TitleScene->fade.FadeIn(100);
    TitleScene->fade.FadeStep();
    TitleInfo->menu_alpha = 0.0f;
    TitleInfo->cursor_alpha = 0.0f;
    TitleInfo->wait_count = PAL_TIMING(200, 240);
    TitleInfo->title_alpha = 0.0f;
    TitleInfo->omake_alpha = 0.0f;
    TitleInfo->push_alpha = 0.0f;
    if (dc2::session::active.resume_menu) {
        dc2::session::active.resume_menu = false;
        TitlePhase = TITLE_PHASE_MENU;
        TitleScene->fade.FadeIn(12);
    }
    Stack_ReadBuff.stClearUsed();
    TitlePushStart_AlphaPlus = 0;
    Stack_ReadBuff.stSetLocked(false);
    BindReadBuffer(dc2::memory::RemainingBytes(Stack_ReadBuff), Stack_ReadBuff, GetMainStack());
    TitleScene->read_buffer_storage = ReadBufferLease();
    TitleMCCheck->InitForMC();
    TitleMCActivePort = 0;
    TitleMCCheck->port = 0;
    TitleMCCheck->SetFuncNo(MC_FUNC_SEARCH_TYPE);
    E3Select = 0;
    E3_Title_SpriteY = 34.0f;
    E3ModeBoardDrawFlag = 0;
    E3_Trial_SpriteY = 236.0f;
    E3ModeBoardDrawAlpha = 0;
    TitleRushWaitCount = PAL_TIMING(1250, 1500);
    Trial_TitleBlackFadeAlpha = 0;
    DCSelectedMovie = 0;

    if (TitleRushWaitCountBoot == 0) {
        TitleRushWaitCount = PAL_TIMING(750, 900);
        TitleRushWaitCountBoot = 1;
    }

    if (dc2::session::active.home) TitleRushWaitCount = view_frames * int(std::size(views));
    TitleCameraPhase = TITLE_CAMERA_APPROACH;
    TitleProjection = 480.0f;

    if (TitleCamera != nullptr) {
        TitleCamera->FollowOn();
        sceVu0FVECTOR position = {1.2f, 2.3f, 550.0f, 1.0f};
        sceVu0FVECTOR follow = {-70.1f, 280.8f, -493.0f, 1.0f};
        TitleCamera->SetPos(position);
        TitleCamera->SetNextPos(position);
        TitleCamera->SetFollow(follow[0], follow[1], follow[2]);
        TitleCamera->SetDistance(1300.0f);
        TitleCamera->SetHeight(-214.0f);
        TitleCamera->SetAngle(0.0f);
        TitleCamera->Resume();
        TitleCamera->Step(-1);
    }

    if (TitleCamera2 != nullptr) {
        TitleCamera2->Resume();
    }
}

/**
 *
 * Updates card detection, title menu input, fades, and attract-movie timing.
 *
 */
static int TitleModeKey() {
    if (desktop_ui::RunQuit(TitlePhase == TITLE_PHASE_MENU && TitleMCCheckNow == 0)) {
        return TITLE_KEY_NONE;
    }
    int start_pushed = {};
    int start = {};
    int push = {};
    int result = TITLE_KEY_NONE;
    int step = DCTitleStep(1);

    if (TitleInfo->idle_count > TitleRushWaitCount || step == 2) {
        if (TitleScene->fade.FadeCheck() != 0) {
            result = TITLE_KEY_RUSH_MOVIE;
        }

        return result;
    }

    if (step == 1) {
        TitleScene->fade.FadeOut(0x28, 0.0f, 0.0f, 0.0f);
        return TITLE_KEY_NONE;
    }

    const bool home = dc2::session::active.home;
    if (!home && (TitlePhase <= TITLE_PHASE_MENU || TitlePhase == TITLE_PHASE_PUSH_START ||
                  TitlePhase == TITLE_PHASE_OMAKE_MENU || TitlePhase == TITLE_PHASE_MC_MESSAGE)) {
        CMemoryCardManager *card_manager = TitleMCCheck;
        MC_CARD_INFO       *cards[2];
        u8                  inport[2];
        cards[0] = &card_manager->card[0];
        cards[1] = &card_manager->card[1];
        inport[0] = TitleMCCheckInport[0];
        inport[1] = TitleMCCheckInport[1];

        if (TitleMCCheckNow != 0) {
            switch (TitleMainMCCheckPhase) {
                case 0:
                    TitleMCCheckInit(0);
                    TitleMainMCCheckPhase = 1;
                    break;
                case 1:
                    if (TitleMCCheckKey() != 0) {
                        TitleMCCheckMes = nullptr;
                        TitleMCCheckNow = 0;
                        TitleMCActivePort = 0;
                        TitleMCCheck->port = 0;
                        TitleMCCheck->SetFuncNo(MC_FUNC_SEARCH_TYPE);
                        TitleInfo->omake_select = 0;

                        if (TitlePhase == TITLE_PHASE_OMAKE_MENU) {
                            TitlePhase = TITLE_PHASE_MENU;
                            TitleInfo->select = TITLE_MENU_OMAKE;
                            TitleInfo->omake_alpha = 0.0f;
                        }
                    }

                    break;
            }

            return TITLE_KEY_NONE;
        }

        int port_done = card_manager->Step();
        int card_lost = 0;

        if (inport[0] != McCheckMCPs2(cards[0])) {
            TitleMCCheckInport[0] = 0;
            card_lost = 1;
        }

        if (inport[1] != McCheckMCPs2(cards[1])) {
            memset(cards[1], 0, sizeof(MC_CARD_INFO));
            TitleMCCheckInport[1] = 0;
            card_lost = 1;
        }

        if (card_lost != 0) {
            TitleMainMCCheckPhase = 0;
            TitleMCCheckNow = 1;
            TitleMCActivePort = 0;
            return TITLE_KEY_NONE;
        }

        if (port_done != 0) {
            if (TitleMCActivePort == 0) {
                TitleMCActivePort = 1;
            } else {
                TitleMCActivePort = 0;
            }

            TitleMCCheck->port = TitleMCActivePort;
            TitleMCCheck->SetFuncNo(MC_FUNC_SEARCH_TYPE);
        }
    }

    push = ConvertCheckPushButton(MenuCheckPushButton());

    const float elapsed = event_clock::StepFraction();
    const float previous_idle = TitleInfo->idle_count;
    if (TitlePhase <= TITLE_PHASE_PUSH_START) {
        TitleInfo->idle_count += elapsed;
    }

    start = push & MENU_PUSH_BUTTON_START;
    start_pushed = 0;

    if (start != 0) {
        start_pushed = 1;
    }

    int fade_done = TitleScene->fade.FadeCheck();

    // The same camera, logo, pulsing prompt and idle movie run until the user enters Home.
    if (home && TitlePhase <= TITLE_PHASE_PUSH_START &&
        (start_pushed || (GamePad__2.GetPadDown() & (LanguageCode ? PAD_CROSS : PAD_CIRCLE)) ||
         (MenuMouseTake().clicked & 1))) {
        sndSePlay(TitleEventSound, 0, 0);
        TitlePhase = TITLE_PHASE_MENU;
        TitleInfo->idle_count = 0;
        TitlePushStart_AlphaPlus = 0;
        if (!fade_done) TitleScene->fade.FadeIn(12);
        return TITLE_KEY_NONE;
    }

    switch (TitlePhase) {
        case TITLE_PHASE_WAIT:
            TitlePushStart_AlphaPlus = 0;

            if (start_pushed != 0) {
                TitlePhase = TITLE_PHASE_PUSH_START;
                TitleInfo->title_alpha = 128.0f;
                TitlePushStart_AlphaPlus = 1;
                sndSePlay(TitleEventSound, 0, 0);
            }

            TitleInfo->wait_count -= elapsed;

            if (TitleInfo->wait_count <= 0) {
                TitlePhase = TITLE_PHASE_FADE_IN;
            }

            break;
        case TITLE_PHASE_FADE_IN:
            TitlePushStart_AlphaPlus = 0;

            if (TitleInfo->title_alpha < 128.0f) {
                CalcMenuAdd(&TitleInfo->title_alpha, 0.53f, 128.0f);
            }

            if (start_pushed != 0) {
                sndSePlay(TitleEventSound, 0, 0);
                TitleInfo->title_alpha = 128.0f;
            }

            if (128.0f <= TitleInfo->title_alpha) {
                TitlePhase = TITLE_PHASE_PUSH_START;
                TitlePushStart_AlphaPlus = 1;
            }

            break;
        case TITLE_PHASE_PUSH_START:
            CalcMenuAdd(&TitleInfo->menu_alpha, -12.0f, 0.0f);
            CalcMenuAdd(&TitleInfo->cursor_alpha, -12.0f, 0.0f);
            CalcMenuAdd(&TitleInfo->title_alpha, 8.0f, 128.0f);
            CalcMenuAdd(&TitleInfo->omake_alpha, -8.0f, 0.0f);

            if (start_pushed != 0) {
                sndSePlay(TitleEventSound, 0, 0);
                TitlePhase = TITLE_PHASE_MENU;
                TitleInfo->idle_count = 0;
            }

            break;
        case TITLE_PHASE_MENU: {
            const TitleMenuLayout layout{.has_installer = TitleHDDCheckFlag != 0, .has_quit = desktop_ui::CanQuit()};
            TitlePushStart_AlphaPlus = 0;
            int old_select = TitleInfo->select;
            CalcMenuAdd(&TitleInfo->title_alpha, -8.0f, 0.0f);
            CalcMenuAdd(&TitleInfo->menu_alpha, 12.0f, 128.0f);
            CalcMenuAdd(&TitleInfo->cursor_alpha, 12.0f, 128.0f);

            if (GamePad__2.Down(PAD_UP) != 0) {
                TitleInfo->select--;
            }

            if (GamePad__2.Down(PAD_DOWN) != 0) {
                TitleInfo->select++;
            }

            if (TitleInfo->select < 0) {
                TitleInfo->select = 0;
            }

            if (TitleInfo->select >= layout.Rows()) {
                TitleInfo->select = layout.Rows() - 1;
            }

            if (old_select != TitleInfo->select) {
                MenuSePlay(SYSTEM_SE_CURSOR);
                TitleInfo->idle_count = 0;
            }

            if ((push & MENU_PUSH_BUTTON_DECIDE) || start != 0) {
                if (layout.IsQuit(TitleInfo->select)) {
                    MenuSePlay(SYSTEM_SE_DECIDE);
                    TitleInfo->idle_count = 0;
                    desktop_ui::OpenQuit();
                } else if (TitleInfo->select == TITLE_MENU_NEW_GAME) {
                    TitlePhase = TITLE_PHASE_NEW_GAME;
                    TitleScene->fade.FadeOut(0x28, 0.0f, 0.0f, 0.0f);
                    MenuSePlay(SYSTEM_SE_DECIDE);
                    TitleInfo->menu_alpha = 128.0f;
                    TitleInfo->cursor_alpha = 128.0f;
                } else if (TitleInfo->select == TITLE_MENU_CONTINUE) {
                    TitlePhase = TITLE_PHASE_CONTINUE;
                    TitleScene->fade.FadeOut(0x1E, 0.0f, 0.0f, 0.0f);
                    MenuSePlay(SYSTEM_SE_DECIDE);
                } else if (TitleInfo->select == TITLE_MENU_HDD_INSTALL) {
                    if (0 < HDDINFO.connect) {
                        TitlePhase = TITLE_PHASE_HDD_INSTALL;
                        TitleScene->fade.FadeOut(0x1E, 0.0f, 0.0f, 0.0f);
                        MenuSePlay(SYSTEM_SE_DECIDE);
                    } else {
                        MenuSePlay(SYSTEM_SE_CANCEL);
                    }
                } else if (TitleInfo->select == TITLE_MENU_OPTION) {
                    TitlePhase = TITLE_PHASE_OPTION;
                    TitleScene->fade.FadeOut(0x1E, 0.0f, 0.0f, 0.0f);
                    MenuSePlay(SYSTEM_SE_DECIDE);
                } else if (TitleInfo->select == TITLE_MENU_OMAKE && OmakePlayEnableAttr != 0) {
                    TitlePhase = TITLE_PHASE_OMAKE_MENU;
                    TitleInfo->omake_alpha = 128.0f;
                    TitleInfo->omake_select = 0;
                    TitleInfo->omake_num = 0;
                    TitleInfo->omake_dungeon = 0;
                    TitleInfo->omake_gyorace = 0;

                    if (OmakePlayEnableAttr & OMAKE_ENABLE_DUNGEON) {
                        TitleInfo->omake_num++;
                        TitleInfo->omake_dungeon = 1;
                    }

                    if (OmakePlayEnableAttr & OMAKE_ENABLE_GYORACE) {
                        TitleInfo->omake_num++;
                        TitleInfo->omake_gyorace = 1;
                    }

                    MenuSePlay(SYSTEM_SE_DECIDE);
                } else {
                    MenuSePlay(SYSTEM_SE_CANCEL);
                }
            } else if (push & MENU_PUSH_BUTTON_CANCEL) {
                TitlePhase = TITLE_PHASE_PUSH_START;
                MenuSePlay(SYSTEM_SE_CANCEL);
            }

            break;
        }
        case TITLE_PHASE_NEW_GAME:
            TitlePushStart_AlphaPlus = 0;

            if (fade_done != 0) {
                return TITLE_KEY_NEW_GAME;
            }

            break;
        case TITLE_PHASE_CONTINUE:
            TitlePushStart_AlphaPlus = 0;

            if (fade_done != 0) {
                return TITLE_KEY_CONTINUE;
            }

            break;
        case TITLE_PHASE_OPTION:
        case TITLE_PHASE_UNUSED_6:
        case TITLE_PHASE_OMAKE:
            TitlePushStart_AlphaPlus = 0;

            if (fade_done != 0) {
                if (TitlePhase == TITLE_PHASE_OPTION) {
                    return TITLE_KEY_OPTION;
                }

                if (TitlePhase == TITLE_PHASE_OMAKE) {
                    return TITLE_KEY_OMAKE;
                }
            }

            break;
        case TITLE_PHASE_HDD_INSTALL:
            TitlePushStart_AlphaPlus = 0;

            if (fade_done != 0) {
                return TITLE_KEY_HDD_INSTALL;
            }

            break;
        case TITLE_PHASE_OMAKE_MENU: {
            TitlePushStart_AlphaPlus = 0;
            CalcMenuAdd(&TitleInfo->menu_alpha, -8.0f, 0.0f);
            CalcMenuAdd(&TitleInfo->cursor_alpha, 3.0f, 128.0f);
            int old_select = TitleInfo->omake_select;

            if (GamePad__2.Down(PAD_UP) != 0) {
                TitleInfo->omake_select--;
            }

            if (GamePad__2.Down(PAD_DOWN) != 0) {
                TitleInfo->omake_select++;
            }

            if (TitleInfo->omake_select < 0) {
                TitleInfo->omake_select = 0;
            }

            if (TitleInfo->omake_num <= TitleInfo->omake_select) {
                TitleInfo->omake_select = TitleInfo->omake_num - 1;
            }

            if (old_select != TitleInfo->omake_select) {
                MenuSePlay(SYSTEM_SE_CURSOR);
                TitleInfo->idle_count = 0;
            }

            if (push & MENU_PUSH_BUTTON_DECIDE) {
                MenuSePlay(SYSTEM_SE_DECIDE);
                TitlePhase = TITLE_PHASE_OMAKE;
                TitleScene->fade.FadeOut(0x1E, 0.0f, 0.0f, 0.0f);
            } else if (push & MENU_PUSH_BUTTON_CANCEL) {
                TitlePhase = TITLE_PHASE_MENU;
                TitleInfo->omake_alpha = 0.0f;
                MenuSePlay(SYSTEM_SE_CANCEL);
            }

            break;
        }
        case TITLE_PHASE_MC_MESSAGE:
            if ((push & MENU_PUSH_BUTTON_CANCEL) || (push & MENU_PUSH_BUTTON_DECIDE)) {
                TitlePhase = TITLE_PHASE_MENU;
                TitleMCCheckMes = nullptr;
                MenuSePlay(SYSTEM_SE_CANCEL);
            }

            break;
    }

    CalcPushAlpha(0, &TitleInfo->push_alpha);

    if (previous_idle < TitleRushWaitCount && TitleInfo->idle_count >= TitleRushWaitCount) {
        TitleScene->fade.FadeOut(0x1E, 0.0f, 0.0f, 0.0f);
    }

    return TITLE_KEY_NONE;
}

dc2::ui::Rect TitleMenuLayout::Row(int screen_width, int row) const {
    const auto offset = dc2::ui::MenuOffset("title", "buttons");
    return {(screen_width - Width) / 2 + offset.x, (has_installer ? 76 : 100) + 58 * row + offset.y, Width, Height};
}

dc2::ui::Rect TitleMenuLayout::ExtraRow(int screen_width, int count, int row) {
    const auto offset = dc2::ui::MenuOffset("title", "buttons");
    return {(screen_width - Width) / 2 + offset.x, 208 - 27 * count + 60 * row + offset.y, Width, Height};
}

void TitleModeDraw() {
    // PUSH START texture rectangles indexed by the selected language.
    static MENU_SHORT_RECT start_button_tbl[7] = {
        {0, 22, 196, 18},
        {0, 22, 196, 18},
        {0, 18, 196, 22},
        {0, 18, 196, 22},
        {0, 20, 196, 20},
        {0, 18, 196, 22},
        {0, 22, 196, 18},
    };

    // Texture origins for the five title menu rows.
    static s16 btn_tblxy[5][2] = {
        {302, 40 },
        {302, 94 },
        {302, 256},
        {302, 204},
        {302, 148},
    };

    TitleMapDraw();
    if (dc2::session::active.home && TourVisibility() < 1.f)
        DrawMenuFillBox(int(128 * (1 - TourVisibility())), 0, 0, 0);
    const float visibility = HomeVisibility();
    if (visibility == 0) return;
    const gfx::UiAnchorScope page({.layer = gfx::UiLayer::Menu});
    mgTexManager.ReloadTexture(0x40, (sceVif1Packet *) nullptr);
    mgCDrawPrim prim;
    SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
    float left = 0.0f;
    float top = 24.0f;
    const int title_alpha = fptosi(TitleInfo->title_alpha * visibility);
    const int prompt_alpha = fptosi(TitleInfo->push_alpha * visibility);
    PrimQuad(Tex_Chronicle, 0.0f, top, mgRect<int>(0, 0, 0x200, 0x1A0), title_alpha, 0x80, 0x80, 0x80);
    mgRect<int> start_rect(start_button_tbl[LanguageCode].left, start_button_tbl[LanguageCode].top,
                           start_button_tbl[LanguageCode].right, start_button_tbl[LanguageCode].bottom);

    if (LanguageCode == 0) {
        prim.Bilinear(1);
        prim.Begin(6);
        prim.Texture(Tex_Logo);
        prim.Color(0x80, 0x80, 0x80, prompt_alpha);
        if (!dc2::text::DrawTitleStartPrompt(prim, 162.0f, 338.0f)) {
            PrimQuad(&prim, 162.0f, 338.0f, start_rect);
        }
        prim.Color(0x80, 0x80, 0x80, title_alpha);
        if (!dc2::text::DrawTitleLegalNotice(prim, 84.0f, 384.0f)) {
            PrimQuad(&prim, 84.0f, 384.0f, mgRect<int>(0, 0, 0x166, 0x16));
        }
        prim.End();
    } else {
        prim.Bilinear(0);
        prim.Begin(6);
        prim.Texture(Tex_Logo);
        prim.Color(0x80, 0x80, 0x80, prompt_alpha);
        const float prompt_y = static_cast<float>(mgScreenHeight - 0x6C);
        if (!dc2::text::DrawTitleStartPrompt(prim, 162.0f, prompt_y)) {
            PrimQuad(&prim, 162.0f, prompt_y, start_rect);
        }
        prim.Color(0x80, 0x80, 0x80, title_alpha);
        const float notice_y = static_cast<float>(mgScreenHeight - 0x38);
        if (!dc2::text::DrawTitleLegalNotice(prim, left, notice_y)) {
            PrimQuad(&prim, left, notice_y, mgRect<int>(0, 0x180, 0x200, 0x30));
        }
        prim.End();
    }

    const int menu_alpha = fptosi(TitleInfo->menu_alpha * visibility);
    if (dc2::session::active.home) {
        desktop_ui::DrawHome(menu_alpha, TitlePhase == TITLE_PHASE_MENU);
        return;
    }
    const TitleMenuLayout layout{.has_installer = TitleHDDCheckFlag != 0, .has_quit = desktop_ui::CanQuit()};
    const int x = layout.Row(mgScreenWidth, 0).x;
    mgRect<int> button_rect(0x12E, 0x28, TitleMenuLayout::Width, TitleMenuLayout::Height);
    float       cursor_goal_y = 0.0f;
    int         fallback_quit_y = -1;

    prim.Bilinear(1);
    prim.Begin(6);
    prim.Texture(Tex_Logo);

    using dc2::text::TitleButton;
    constexpr TitleButton main_buttons[] = {TitleButton::NewGame, TitleButton::Continue, TitleButton::Extras,
                                            TitleButton::Options, TitleButton::Install};
    for (int i = 0; i < layout.Rows(); ++i) {
        const int y = layout.Row(mgScreenWidth, i).y;
        if (i == TitleInfo->select) {
            cursor_goal_y = static_cast<float>(y);
        }

        prim.Color(0, 0, 0, menu_alpha / 3);
        if (layout.IsQuit(i)) {
            dc2::text::DrawTitleQuitButton(prim, static_cast<float>(x + 4), static_cast<float>(y + 4));
            prim.Color(0x80, 0x80, 0x80, menu_alpha);
            if (!dc2::text::DrawTitleQuitButton(prim, static_cast<float>(x), static_cast<float>(y))) {
                fallback_quit_y = y;
            }
            continue;
        }
        button_rect.left = btn_tblxy[i][0];
        button_rect.top = btn_tblxy[i][1];
        if (!dc2::text::DrawTitleButton(prim, static_cast<float>(x + 4), static_cast<float>(y + 4), main_buttons[i])) {
            PrimQuad(&prim, static_cast<float>(x + 4), static_cast<float>(y + 4), button_rect);
        }

        if ((i == TITLE_MENU_HDD_INSTALL && HDDINFO.connect == 0) || (i == TITLE_MENU_OMAKE && OmakePlayEnableAttr == 0)) {
            prim.Color(0x48, 0x48, 0x48, menu_alpha);
        } else {
            prim.Color(0x80, 0x80, 0x80, menu_alpha);
        }

        if (!dc2::text::DrawTitleButton(prim, static_cast<float>(x), static_cast<float>(y), main_buttons[i])) {
            PrimQuad(&prim, static_cast<float>(x), static_cast<float>(y), button_rect);
        }

    }

    prim.End();

    if (fallback_quit_y >= 0 && menu_alpha > 0) {
        CFont font;
        char label[] = "Quit to Desktop";
        int width = 0, height = 0;
        font.SetDrawSize(20, 26);
        font.SetClearance(20, 26);
        font.SetFuchi(FUCHI_SHADOW_BLACK);
        font.SetColor(108, 108, 108, menu_alpha);
        font.CalcDrawWH(label, &width, &height);
        font.DrawDirect(label, x + (TitleMenuLayout::Width - width) / 2, fallback_quit_y + 14);
    }

    if (0.0f < TitleInfo->omake_alpha) {
        prim.TextureMapEnable(1);
        prim.Begin(6);
        prim.Texture(Tex_Logo);
        int row = 0;
        cursor_goal_y = static_cast<float>(layout.ExtraRow(mgScreenWidth, TitleInfo->omake_num, TitleInfo->omake_select).y);
        prim.Color(0x80, 0x80, 0x80, static_cast<int>(TitleInfo->omake_alpha));

        if (OmakePlayEnableAttr & 2) {
            mgRect<int> dungeon_rect(0x5C, 0x100, 0xD2, 0x36);
            const auto bounds = layout.ExtraRow(mgScreenWidth, TitleInfo->omake_num, row++);
            if (!dc2::text::DrawTitleButton(prim, bounds.x, bounds.y, TitleButton::SphedaPractice)) {
                PrimQuad(&prim, static_cast<float>(bounds.x), static_cast<float>(bounds.y), dungeon_rect);
            }
        }

        if (OmakePlayEnableAttr & 1) {
            mgRect<int> gyorace_rect(0x5C, 0xCA, 0xD2, 0x36);
            const auto bounds = layout.ExtraRow(mgScreenWidth, TitleInfo->omake_num, row);
            if (!dc2::text::DrawTitleButton(prim, bounds.x, bounds.y, TitleButton::FreeRace)) {
                PrimQuad(&prim, static_cast<float>(bounds.x), static_cast<float>(bounds.y), gyorace_rect);
            }
        }

        prim.End();
    }

    DrawTitleCursor(x, cursor_goal_y);
    if (TitleMCCheckNow != 0 || TitlePhase == TITLE_PHASE_MC_MESSAGE) TitleMCCheckDraw();
    desktop_ui::DrawQuit();
}

void DrawHomeTitlePlate(int x, int y, int width, int height, const char *label, int alpha) {
    mgCDrawPrim prim;
    SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
    prim.Bilinear(1);
    prim.Begin(MG_PRIM_SPRITE);
    prim.Texture(Tex_Logo);
    prim.Color(0, 0, 0, alpha / 3);
    dc2::text::DrawTitlePlate(prim, x + 4, y + 4, width, height, {});
    prim.Color(128, 128, 128, alpha);
    const bool drawn = dc2::text::DrawTitlePlate(prim, x, y, width, height, label);
    prim.End();
    if (!drawn) {
        CFont font;
        std::string text(label);
        int w = 0, h = 0;
        font.SetDrawSize(15, 20);
        font.SetClearance(15, 20);
        font.SetFuchi(FUCHI_SHADOW_BLACK);
        font.SetColor(108, 108, 108, alpha);
        font.CalcDrawWH(text.data(), &w, &h);
        font.DrawDirect(text.data(), x + (width - w) / 2, y + (height - h) / 2);
    }
}

void DrawTitleCursor(int x, float cursor_goal_y) {
    // Do not sweep the cursor through empty space when jumping to Information.
    if (dc2::session::active.home && std::abs(TitleInfo->cursor_x - (x - 0x20)) > 100.f)
        TitleInfo->cursor_y = cursor_goal_y;
    TitleInfo->cursor_x = static_cast<float>(x - 0x20);
    CalcMenu1(cursor_goal_y, &TitleInfo->cursor_y, 4.0f, 0.0f, 0);

    if (TitleInfo->cursor_y <= 60.0f) {
        TitleInfo->cursor_y = cursor_goal_y;
    }

    float sway_x = mgAngleLimit(0.05235988f * static_cast<float>(TitleInfo->cursor_count));
    float sway_y = mgAngleLimit(0.10471976f * static_cast<float>(TitleInfo->cursor_count));
    float cursor_x = TitleInfo->cursor_x + 6.0f * cosf(sway_x);
    float cursor_y = 11.0f + TitleInfo->cursor_y + 4.0f * sinf(sway_y);

    if (TitleMCCheckNow == 0) {
        PrimQuad(Tex_Logo, cursor_x, cursor_y, mgRect<int>(0, 0x28, 0x28, 0x18),
                 fptosi(TitleInfo->cursor_alpha * HomeVisibility()), 0x80, 0x80, 0x80);
    }

    TitleInfo->cursor_count++;

    if (TitleInfo->cursor_count > 10000000) {
        TitleInfo->cursor_count = 0;
    }
}

void TitleMapDraw() {
    float              pos[4];
    float              ref[4];
    float              view[4][4];
    mgCTextureManager *textures = &mgTexManager;

    mgFogEnable(1);
    if (dc2::session::active.home) mgPlightEnable(0);
    mgCCamera *camera = TitleScene->GetCamera(TitleScene->active_camera);
    if (!tour.index) camera->Step(1);
    camera->GetCameraMatrix(view);
    camera->GetPos(pos);
    camera->GetRef(ref);
    mgSetViewMatrix(view, pos);
    CMapLightingInfo  info;
    CMapLightingInfo *lighting = &info;

    if (TitleMap != nullptr) {
        TitleMap->GetLightInfo(lighting);

        // The park clears directly to solid daylight blue even in its night
        // preset. Cool its lights and the enclosed mall's daytime foliage
        // locally so the emissive windows and the menu stay bright.
        const std::string_view location = views[tour.index].map;
        if (location == "m05" || location == "f01") {
            const bool park = location == "m05";
            const float tint[3] = {park ? 0.42f : 0.70f, park ? 0.53f : 0.72f, 0.88f};
            constexpr float night_sky[3] = {19.f, 29.f, 62.f};
            for (int channel = 0; channel < 3; ++channel) {
                if (park) lighting->bg_color[channel] = night_sky[channel];
                lighting->ambient[channel] *= tint[channel];
                for (auto &light : lighting->light_color) light[channel] *= tint[channel];
            }
        }

        if (!tour.index || tour.light_sets == 1) {
            lighting->ambient[0] *= 1.5f;
            lighting->ambient[1] *= 1.5f;
            lighting->ambient[2] *= 1.5f;

            if (255.0f < lighting->ambient[0]) {
                lighting->ambient[0] = 255.0f;
            }

            if (255.0f < lighting->ambient[1]) {
                lighting->ambient[1] = 255.0f;
            }

            if (255.0f < lighting->ambient[2]) {
                lighting->ambient[2] = 255.0f;
            }
        }

        if (lighting != nullptr) {
            mgFogEnable(lighting->fog_enable);

            if (lighting->fog_enable != 0) {
                mgSetFogParam(lighting->fog.near_dist, lighting->fog.far_dist, lighting->fog.r, lighting->fog.g, lighting->fog.b, lighting->fog.far_value, lighting->fog.near_value);
            }

            mgSetLight(lighting->light_dir, lighting->light_color);
            mgSetAmbient(lighting->ambient);

            if (lighting->plight_enable != 0) {
                mgPlightEnable(1);

                for (int light = 0; light < 4; light++) {
                    mgSetPlight(light, &lighting->point_light[light]);
                }
            }

            mgSetBackGround(lighting->bg_color);
        }
    }

    if (tour.index) TitleScene->DrawSky(-1);
    int texture_group = {};

    if (TitleMap != nullptr) {
        int texture_order[72];
        TitleWorkBuffer.stClearUsed();
        TitleWorkBuffer.stSetLocked(false);

        for (int block = 0; block < 64; block++) {
            texture_order[block] = block;
        }

        texture_order[64] = -1;
        mgBeginDraw(&TitleWorkBuffer, texture_order, nullptr);
        float view_pos[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        int   texture_blocks[128];
        TitleMap->PreDraw(tour.index ? pos : view_pos);
        TitleMap->Draw();
        mgCTexture *water = textures->GetTexture("water", -1);
        int         water_block = -1;

        if (water != nullptr) {
            water_block = water->block;
            WaveTable__3->GetEffect();
        }

        mgPreEndDraw(nullptr);

        for (int group = 0; group < 6; group++) {
            int i = {};
            int block = {};
            int block_count = {};
            block_count = TitleScene->GetTextureBlockNo(group, texture_blocks, 128);

            for (i = 0; block_count > i; i++) {
                int index = block_count - i - 1;
                block = texture_blocks[index];

                if (0 != mgEndDrawReloadTexture(block, nullptr) && texture_blocks[index] == water_block) {
                    WaveTable__3->CreateTexture(water);
                }

                mgEndDraw(block, nullptr);
            }
        }

        mgSetPkTextureRepeat(0);
    }

    if (tour.index) {
        for (int slot = 1; slot <= visitor_count; ++slot) {
            if (TitleScene->GetCharacter(slot)) TitleScene->DrawChara(slot, 1);
        }
    }
    for (texture_group = 6; texture_group < 16; texture_group++) {
        int later_blocks[128];
        int i = {};
        int block = {};
        int block_count = {};
        block_count = TitleScene->GetTextureBlockNo(texture_group, later_blocks, 128);

        for (i = 0; block_count > i; i++) {
            block = later_blocks[i];
            mgEndDrawReloadTexture(block, nullptr);
            mgEndDraw(block, nullptr);
        }
    }

    mgSetPkTextureRepeat(0);
    mgCTexture      *screen = textures->GetTexture("water_work", 0x6A);
    mgCTexture      *overlay = textures->GetTexture("ref", 0x6A);
    mgCCamera       *water_camera = TitleScene->GetCamera(TitleScene->active_camera);

    if (TitleMap != nullptr) {
        TitleMap->DrawWater(water_camera, screen, overlay);
    }

    if (tour.index) return;
    mgCCameraFollow *follow = TitleCamera;
    switch (TitleCameraPhase) {
        case TITLE_CAMERA_APPROACH: {
            follow->AddDistance(-0.25f);
            float distance = follow->GetDistance();

            if (distance < 1100.0f) {
                follow->AddHeight(0.04f);
            }

            if (distance < 1000.0f) {
                follow->AddHeight(0.05f);
            }

            if (distance < 900.0f) {
                follow->AddHeight(0.05f);
            }

            if (distance < 800.0f) {
                TitleCameraPhaseCounter = 0;
                TitleCameraAddAngle = 0.0f;
                TitleCameraPhase++;
            }

            break;
        }
        case TITLE_CAMERA_HOLD:
            TitleCameraPhaseCounter++;

            if (static_cast<u_int>(TitleCameraPhaseCounter) > PAL_TIMING(250, 300)) {
                follow->FollowOff();
                TitleCameraPhaseCounter = 0;
                TitleCameraAddAngle = 0.0f;
                TitleCameraPhase++;
            }

            break;
        case TITLE_CAMERA_ORBIT: {
            float follow_pos[4];
            float follow_ref[4];
            float distance = follow->GetDistance();
            follow->GetPos(follow_pos);
            follow->GetRef(follow_ref);
            float angle = mgAngleLimit(TitleCameraAddAngle);
            follow_ref[0] = follow_pos[0] + distance * sinf(angle);
            follow_ref[2] = follow_pos[2] - distance * cosf(angle);
            follow->SetAngle(angle);
            follow->SetRef(follow_ref);
            TitleCameraAddAngle += 0.0008726647f;

            if (!(TitleCameraAddAngle < TWO_PI)) {
                TitleCameraPhaseCounter = 0;
                TitleCameraPhase = TITLE_CAMERA_HOLD;
                TitleScene->active_camera = 0;
                follow->FollowOn();
            }

            break;
        }
    }
}

/**
 *
 * Updates the pulsing alpha used by the title start prompt.
 *
 */
void CalcPushAlpha(int index, float *alpha) {
    // Sets the rising alpha pulse speed for the title and attract movie prompts.
    static s8 cnttbl[2] = {2, 4};

    if (TitlePushStart_AlphaPlus != 0) {
        *alpha += cnttbl[index];

        if (128.0f <= *alpha) {
            *alpha = 128.0f;
            TitlePushStart_AlphaPlus = 0;
        }
    } else {
        *alpha -= cnttbl[index] + 2;

        if (*alpha < 0.0f) {
            *alpha = 0.0f;
            TitlePushStart_AlphaPlus = 1;
        }
    }
}

/**
 *
 * Starts the title memory card check for the selected boot mode.
 *
 */
void TitleMCCheckInit(int boot_mode) {
    if (TitleMCCheck == nullptr) {
        return;
    }
    TitleMCCheckBootMode = boot_mode != 0;
    OmakePlayEnableAttr = 0;
    CostumeOptionEnv = 0;

    if (&TitleMCCheck->card[0] != nullptr) {
        memset(&TitleMCCheck->card[0], 0, sizeof(MC_CARD_INFO));
    }

    if (&TitleMCCheck->card[1] != nullptr) {
        memset(&TitleMCCheck->card[1], 0, sizeof(MC_CARD_INFO));
    }

    TitleMCCheckPort = 0;
    TitleMCCheck->port = 0;
    TitleMCCheck->SetFuncNo(MC_FUNC_SEARCH_TYPE);
    TitleMCCheckFileFind[0] = 0;
    TitleMCCheckInport[0] = 0;
    TitleMCCheckPhase = TITLE_MC_PHASE_CARD_1;
    TitleMCCheckFileFind[1] = 0;
    TitleMCCheckInport[1] = 0;
    TitleMCCheckMes = GetSystemMessage(0);
    TitleMCCheckMes->texture_block = 0x46;
    TitleMCCheckMes->Preset(MES_PRESET_WINDOW);
    TitleMCCheckMes->SetWindowMode(4);
    TitleMCCheckMes->fukidashi_pos = 8;
    TitleMCCheckMes->mes_no = -1;

    if (TitleMCCheckMes != nullptr) {
        TitleMCCheckMes->MakeMesWin(0x66);
    }
}

int TitleMCCheckKey() {
    if (TitleMCCheck == nullptr) {
        return 1;
    }
    MC_CARD_INFO *cards[2];
    u8            inserted[2];
    cards[0] = &TitleMCCheck->card[0];
    cards[1] = &TitleMCCheck->card[1];
    int busy = TitleMCCheck->Step();
    inserted[0] = McCheckMCPs2(cards[0]) != 0;
    inserted[1] = McCheckMCPs2(cards[1]) != 0;
    int result = -1;

    switch (TitleMCCheckPhase) {
        case TITLE_MC_PHASE_CARD_1:
        case TITLE_MC_PHASE_CARD_2:
            if (busy) {
                if (inserted[TitleMCCheckPort] == 1) {
                    TitleMCCheckInport[TitleMCCheckPort] = 1;
                    TitleMCCheckPhase++;
                    TitleMCCheck->port = TitleMCCheckPort;
                    TitleMCCheck->InitPlayDataInfo();
                    TitleMCCheck->SetFuncNo(MC_FUNC_GET_ALL_FILE_INFO);
                } else {
                    TitleMCCheckInport[TitleMCCheckPort] = 0;
                    TitleMCCheck->InitPlayDataInfo();
                    TitleMCCheckPort++;
                    TitleMCCheckPhase += 3;

                    if (TitleMCCheckPort > 1) {
                        result = TITLE_MC_PHASE_END;
                    } else {
                        TitleMCCheck->port = TitleMCCheckPort;
                        TitleMCCheck->SetFuncNo(MC_FUNC_SEARCH_TYPE);
                    }
                }
            }

            break;
        case TITLE_MC_PHASE_FILES_1:
        case TITLE_MC_PHASE_FILES_2:
            if (busy) {
                TitleMCCheckFileFind[TitleMCCheckPort] = TitleMCCheck->CheckDataFileNum();
                u_long costume_bit = 0;
                OmakePlayEnableAttr |= TitleMCCheck->CheckOmake(&costume_bit);
                CostumeOptionEnv |= costume_bit;

                if (TitleMCCheckBootMode != 0 && MasterDebugModeOn == 0) {
                    MasterDebugModeOn = TitleMCCheck->CheckDebugCode() != 0;
                }

                TitleMCCheck->SetFuncNo(MC_FUNC_CHECK_OMAKE);
                TitleMCCheckPhase++;
            }

            break;
        case TITLE_MC_PHASE_OMAKE_1:
        case TITLE_MC_PHASE_OMAKE_2:
            if (busy) {
                CMemoryCardManager *manager = TitleMCCheck;
                int                *found = &manager->file_exists;

                if (*found != 0) {
                    if (found[1] & 1) {
                        OmakePlayEnableAttr |= 2;
                    }

                    if (found[1] & 2) {
                        OmakePlayEnableAttr |= 1;
                    }
                }

                TitleMCCheckPort++;

                if (TitleMCCheckPort > 1) {
                    result = TITLE_MC_PHASE_END;
                } else {
                    TitleMCCheck->port = TitleMCCheckPort;
                    TitleMCCheck->SetFuncNo(MC_FUNC_SEARCH_TYPE);
                }

                TitleMCCheckPhase++;
            }

            break;
        case TITLE_MC_PHASE_END:
            if (TitleMCCheckBootMode == 1) {
                int push = MenuCheckPushButton();

                if (push & MENU_PUSH_BUTTON_DECIDE) {
                    if (LanguageCode == 0) {
                        MenuSePlay(SYSTEM_SE_DECIDE);
                    }

                    return 1;
                }

                if (push & MENU_PUSH_BUTTON_CANCEL) {
                    result = 0;
                    MenuSePlay(SYSTEM_SE_CANCEL);
                }
            } else {
                return 1;
            }

            break;
    }

    switch (result) {
        case 0:
            TitleMCCheckPort = 0;
            TitleMCCheck->port = 0;
            TitleMCCheck->SetFuncNo(MC_FUNC_SEARCH_TYPE);
            TitleMCCheckPort = 0;
            TitleMCCheckPhase = 0;
            TitleMCCheckMes->MakeMesWin(0x66);
            break;
        case TITLE_MC_PHASE_END:
            if (!inserted[0] && !inserted[1]) {
                if (TitleMCCheckBootMode != 0) {
                    TitleMCCheckMes->MakeMesWin(0x64);
                }
            } else {
                int need_size = TitleMCCheck->GetSaveDataSize(MC_SIZE_SAVE_TOTAL) / 1024 + 3;
                int has_space = 0;

                for (int i = 0; i < 2; i++) {
                    if ((inserted[i] && McCheckMCPs2Boot(cards[i], need_size) != 0) || 0 < TitleMCCheckFileFind[i]) {
                        has_space = 1;
                    }
                }

                int unformatted = 0;

                if ((cards[0]->present != 0 && cards[0]->type == 2 && cards[0]->formatted == 0) ||
                    (cards[1]->present != 0 && cards[1]->type == 2 && cards[1]->formatted == 0)) {
                    unformatted = 1;
                }

                if (TitleMCCheckFileFind[0] != 0 || TitleMCCheckFileFind[1] != 0) {
                    TitleSelectInit = 1;
                }

                if (TitleMCCheckBootMode != 0 && MasterDebugCode == MASTER_DEBUG_CODE && MasterDebugModeOn != 0) {
                    GamePad__2.DebugKeyLock(0);
                }

                if (has_space || unformatted) {
                    return 1;
                }

                if (TitleMCCheckBootMode != 0) {
                    TitleMCCheckMes->MakeMesWin(0x65);
                }
            }

            TitleMCCheckPhase = TITLE_MC_PHASE_END;
            break;
    }

    return 0;
}

/**
 *
 * Draws the title memory card check message.
 *
 */
void TitleMCCheckDraw();

/**
 *
 * Returns the demo runner title transition result for a phase.
 *
 */
s32 DCTitleStep(s32 phase) {
    return 0;
}

/**
 *
 * Resets the copyright display and begins its opening fade.
 *
 */
void TitleCopyRightInit() {
    TitleCopyRightDispPhase = 0;
    TitleCopyRightDispCounter = 0;
    TitleScene->fade.Initialize();
    TitleCopyRightDispPhase = COPYRIGHT_PHASE_FADE_OUT;
    TitleScene->fade.FadeOut(1, 0.0f, 0.0f, 0.0f);
}

/**
 *
 * Advances the copyright display and reports when it ends.
 *
 */
int TitleCopyRightStep();

/**
 *
 * Draws the copyright and trial disc messages for the current display phase.
 *
 */
void TitleCopyRightDraw() {
    if (Tex_Logo == nullptr) {
        return;
    }

    mgCTextureManager *texture_manager = &mgTexManager;

    switch (TitleCopyRightDispPhase) {
        case COPYRIGHT_PHASE_TRIAL_SHOW:
        case COPYRIGHT_PHASE_TRIAL_FADE_OUT:
            if (Tex_TrialMsg != nullptr) {
                texture_manager->ReloadTexture(Tex_TrialMsg->block, (sceVif1Packet *) nullptr);
                DrawMenuFillBox(0.0f, 0.0f, 512.0f, 416.0f, 0x80, 0, 0, 0);
                mgCDrawPrim prim;
                SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
                prim.Begin(MG_PRIM_SPRITE);
                prim.Texture(Tex_TrialMsg);
                prim.Color(0x80, 0x80, 0x80, 0x80);
                if (!dc2::text::DrawTitleTrialWarning(prim)) {
                    PrimQuad(&prim, 0.0f, 0.0f, mgRect<int>(0, 0, 0x200, 0x1A0));
                }
                prim.End();
            }

            break;
        case COPYRIGHT_PHASE_FADE_IN:
        case COPYRIGHT_PHASE_SHOW:
        case COPYRIGHT_PHASE_FADE_OUT: {
            texture_manager->ReloadTexture(Tex_Logo->block, (sceVif1Packet *) nullptr);
            DrawMenuFillBox(0.0f, 176.0f, 512.0f, 60.0f, 0x80, 0, 0, 0);
            mgCDrawPrim prim;
            SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
            prim.Begin(MG_PRIM_SPRITE);
            prim.Texture(Tex_Logo);
            prim.Color(0x80, 0x80, 0x80, 0x80);
            if (!dc2::text::DrawTitlePublisher(prim, 0.0f, 176.0f)) {
                prim.Color(0x80, 0x80, 0x80, 0x80);
                PrimQuad(&prim, 0.0f, 176.0f, mgRect<int>(0, 0x144, 0x200, 0x3C));
            }
            prim.End();
            break;
        }
        case COPYRIGHT_PHASE_MOVIE:
        case COPYRIGHT_PHASE_MOVIE_END: {
            texture_manager->ReloadTexture(0x43, (sceVif1Packet *) nullptr);
            RushMovie->SwitchThread();
            CPreSprite prim;
            prim.Initialize(nullptr, nullptr);
            prim.Preset2D();
            prim.AlphaBlendEnable(0);
            prim.TextureMapEnable(1);
            prim.Begin(6);
            prim.Color(0, 0, 0, 0x80);
            prim.SetIRect(0, 0, mgScreenWidth, mgScreenHeight, 0, 0);
            prim.Texture(RushWork);
            prim.Color(0x80, 0x80, 0x80, 0x80);
            prim.SetIStretch(0, 0, mgScreenWidth, mgScreenHeight, 0, 0, mgScreenWidth, 0x1A0);
            prim.End();

            if (TitleCopyRightDispPhase == COPYRIGHT_PHASE_MOVIE_END) {
                RushMovie->Term();
                RushMovie->SwitchThread();
                DrawMenuFillBox(0x80, 0, 0, 0);
            }

            break;
        }
    }
}

void TitleHDDInstallInit() {
    char               image_name[32];
    char               message_path[0x4C];
    int                file_size = {};
    mgCMemory         *stack = {};
    mgCTextureManager *textures = &mgTexManager;
    stack = &Stack_ReadBuff;

    HDDnowDisplayImageNo = 0;
    HDDMesDrawFlag = 0;
    HDDPhase = 0;
    HDDConfirmType = 0;
    HDDModeSelect = 0;
    stack->stClearUsed();
    stack->stSetLocked(false);
    textures->DeleteBlock(0x4A);
    textures->DeleteBlock(0x4B);
    textures->DeleteBlock(0x4C);
    stack->Align64();
    u_char *buffer = reinterpret_cast<u_char *>(stack->stGetTop());
    LoadFile2("textures/title/hdd0.json", dc2::memory::AvailableFrom(*stack, buffer), &file_size, 0);
    textures->EnterIMGFile(buffer, 0x4A, nullptr, nullptr);
    stack->Alloc(Align16Blocks(file_size));
    buffer = reinterpret_cast<u_char *>(stack->stGetTop());
    LoadFile2("textures/title/hdd1.json", dc2::memory::AvailableFrom(*stack, buffer), &file_size, 0);
    textures->EnterIMGFile(buffer, 0x4B, nullptr, nullptr);
    stack->Alloc(Align16Blocks(file_size));

    for (int i = 0; i < 10; i++) {
        int number = i + 1;

        if (number >= 10) {
            std::snprintf(image_name, sizeof(image_name), "hdd_illust%d", number);
        } else {
            std::snprintf(image_name, sizeof(image_name), "hdd_illust0%d", number);
        }

        HDDImage[i] = textures->GetTexture(image_name, -1);
        HDDImageAlpha[i] = 0;
    }

    HDDDlBar = textures->GetTexture("hdddl", -1);
    HDDSysImage = Tex_Logo;
    buffer = reinterpret_cast<u_char *>(stack->stGetTop());

    if (LoadFile2("textures/title/hddb.json", dc2::memory::AvailableFrom(*stack, buffer), &file_size, 0) != 0) {
        textures->EnterIMGFile(buffer, 0x4C, nullptr, nullptr);
        stack->Alloc(Align16Blocks(file_size));
    }

    HDDBGTex = textures->GetTexture("book", -1);
    HDDMes = dc2::memory::NewObject<CDC2Mes>(*stack);
    HDDMes2 = dc2::memory::NewObject<CDC2Mes>(*stack);
    if (HDDMes == nullptr || HDDMes2 == nullptr) {
        std::exit(EXIT_FAILURE);
    }
    HDDMes->texture_block = 0x46;
    HDDMes2->texture_block = 0x46;
    stack->Align64();
    const auto message_storage = dc2::memory::RemainingBytes(*stack);
    std::snprintf(message_path, sizeof(message_path), "title/hddchk%d.mes", LanguageCode);

    if (LoadFile2(message_path, message_storage, &file_size, 0) != 0) {
        const auto message_table = file_size > 0 ? dc2::text::MessageTable::Parse(
                                                       {reinterpret_cast<const std::byte *>(message_storage.data()), static_cast<std::size_t>(file_size)})
                                                 : dc2::text::MessageTable{};
        HDDMes->SetMessData(GetSystemMesBuffer(), message_table);
        HDDMes2->SetMessData(GetSystemMesBuffer(), message_table);
        stack->Alloc(Align16Blocks(file_size + 1));
    }

    HDDDlBarDrawFlag = 0;
    HDDINFO.connect = HddConectCheck(&HDDINFO.hdd_state);
    HDDINFO.app_install = CheckAppInstallForTitle();
    HDDINFO.install_space = CheckInstallSpace();
    HDDINFO.unk_10 = 0;
    HDDINFO.installing = 0;
    HDDINFO.result = 0;
    HDDINFO.work = stack->stGetTop();
    stack->Alloc(0x70000);
    stack->Align64();
    TitleScene->GetActiveBgmStatus(&TitleInfo->bgm_status);
    TitleScene->StopBGM(0);
    TitleScene->LoadBGM(0x32, dc2::memory::RemainingBytes(*stack));
    TitleScene->fade.FadeIn(0x28);
}

/**
 *
 * Advances hard drive installation and handles input to leave the screen.
 *
 */
int TitleHDDInstallKey() {
    int next_phase = -1;
    int push = MenuCheckPushButton();

    switch (HDDPhase) {
        case HDD_PHASE_FADE_IN:
            if (TitleScene->fade.FadeCheck() != 0) {
                next_phase = HDD_PHASE_SELECT;
            }

            break;
        case HDD_PHASE_EXIT:
            if (TitleScene->fade.FadeCheck() != 0) {
                TitleScene->StopBGM(0);
                TitleScene->LoadBGM(TitleInfo->bgm_status.load_no, dc2::memory::RemainingBytes(Stack_ReadBuff));
                TitleScene->SetActiveBgmStatus(&TitleInfo->bgm_status);
                return 1;
            }

            break;
        case HDD_PHASE_SELECT: {
            for (int i = 0; i < 10; i++) {
                CalcMenuAdd(&HDDImageAlpha[i], -12, 0);
            }

            int old_select = HDDModeSelect;

            if (GamePad__2.Down(PAD_UP) != 0) {
                HDDModeSelect--;
            }

            if (GamePad__2.Down(PAD_DOWN) != 0) {
                HDDModeSelect++;
            }

            if (HDDModeSelect < 0) {
                HDDModeSelect = 0;
            }

            if (0 < HDDModeSelect) {
                HDDModeSelect = 0;
            }

            if (old_select != HDDModeSelect) {
                MenuSePlay(SYSTEM_SE_CURSOR);
            }

            if (push & 1) {
                if (HDDModeSelect == 0) {
                    HDDConfirmType = HDD_CONFIRM_INSTALL;
                    next_phase = HDD_PHASE_CONFIRM;

                    if (0 < HDDINFO.connect && (HDDINFO.hdd_state == 1 || HDDINFO.hdd_state == 3)) {
                        next_phase = HDD_PHASE_ERROR;
                    } else if (HDDINFO.connect == 0) {
                        next_phase = HDD_PHASE_ERROR;
                    } else if (0 < HDDINFO.app_install) {
                        next_phase = HDD_PHASE_ERROR;
                    } else if (HDDINFO.app_install < 0) {
                        next_phase = HDD_PHASE_ERROR;
                    } else if (HDDINFO.install_space <= 0) {
                        next_phase = HDD_PHASE_ERROR;
                    }
                }

                MenuSePlay(SYSTEM_SE_DECIDE);
            } else if (push & 2) {
                HDDConfirmType = HDD_CONFIRM_EXIT;
                next_phase = HDD_PHASE_CONFIRM;
                MenuSePlay(SYSTEM_SE_CANCEL);
            }

            break;
        }
        case HDD_PHASE_CONFIRM: {
            int answer = HDDMes->YesNoCursor2(0);
            int choice = 0;

            if (answer == 1) {
                choice = 1;
                MenuSePlay(SYSTEM_SE_DECIDE);
            }

            if (answer == 2) {
                choice = 2;
                MenuSePlay(SYSTEM_SE_CANCEL);
            }

            if (HDDConfirmType == HDD_CONFIRM_EXIT) {
                if (choice == 1) {
                    next_phase = HDD_PHASE_EXIT;
                }

                if (choice == 2) {
                    next_phase = HDD_PHASE_SELECT;
                }
            }

            if (HDDConfirmType == HDD_CONFIRM_INSTALL) {
                if (choice == 1) {
                    next_phase = HDD_PHASE_INSTALL;
                }

                if (choice == 2) {
                    next_phase = HDD_PHASE_SELECT;
                }
            }

            break;
        }
        case HDD_PHASE_INSTALL: {
            int status = StepInstallThread();
            HDDINFO.progress = fptosi(GetInstallProgress());
            HDDnowDisplayImageNo = HDDINFO.progress / 10;

            if (HDDnowDisplayImageNo < 0) {
                HDDnowDisplayImageNo = 0;
            }

            if (HDDnowDisplayImageNo > 9) {
                HDDnowDisplayImageNo = 9;
            }

            for (int i = 0; i < 10; i++) {
                if (i <= HDDnowDisplayImageNo) {
                    CalcMenuAdd(&HDDImageAlpha[i], 2, 0x80);
                }
            }

            if (status <= 0) {
                HDDINFO.result = status;
                next_phase = HDD_PHASE_RESULT;
                MenuSePlay(SYSTEM_SE_COMPLETE);
            } else if (push & 2) {
                next_phase = HDD_PHASE_CANCEL_ASK;
                MenuSePlay(SYSTEM_SE_CANCEL);
            }

            break;
        }
        case HDD_PHASE_RESULT:
            if (GamePad__2.Down(PAD_CIRCLE) != 0 || GamePad__2.Down(PAD_CROSS) != 0) {
                next_phase = HDD_PHASE_SELECT;

                if (0 < HDDINFO.connect && 0 < HDDINFO.app_install && HDDINFO.result == 0) {
                    next_phase = HDD_PHASE_EXIT;
                }

                MenuSePlay(SYSTEM_SE_DECIDE);
            }

            break;
        case HDD_PHASE_CANCEL_ASK: {
            int answer = HDDMes->YesNoCursor2(0);

            if (answer == 1) {
                next_phase = HDD_PHASE_CANCEL;
            }

            if (answer == 2) {
                InstallPause();
                HDDDlBarDrawFlag = 1;
                HDDMesDrawFlag = 0;
                HDDPhase = HDD_PHASE_INSTALL;
                MenuSePlay(SYSTEM_SE_CANCEL);
            }

            break;
        }
        case HDD_PHASE_CANCEL:
            if (StepInstallThread() <= 0) {
                DeleteInstallThread();
                next_phase = HDD_PHASE_CANCELLED;
                MenuSePlay(SYSTEM_SE_DECIDE);
            }

            break;
        case HDD_PHASE_CANCELLED:
            if (push != 0) {
                next_phase = HDD_PHASE_IMAGE_FADE;
                MenuSePlay(SYSTEM_SE_DECIDE);
            }

            break;
        case HDD_PHASE_IMAGE_FADE:
            if (0 < CalcMenuAdd(&HDDImageAlpha[HDDnowDisplayImageNo], -4, 0)) {
                next_phase = HDD_PHASE_SELECT;
            }

            break;
        case HDD_PHASE_ERROR:
            if (GamePad__2.Down(PAD_CIRCLE) != 0 || GamePad__2.Down(PAD_CROSS) != 0) {
                next_phase = HDD_PHASE_SELECT;
                MenuSePlay(SYSTEM_SE_DECIDE);
            }

            break;
    }

    if (0 <= next_phase) {
        switch (next_phase) {
            case HDD_PHASE_SELECT:
                HDDMesDrawFlag = 0;
                break;
            case HDD_PHASE_ERROR:
                HDDMesDrawFlag = 1;
                HDDMes->MsgPreset(10);
                HDDMes->SetAbsPos(5);

                if (HDDINFO.connect == 0) {
                    HDDMes->MakeMsg(0x66);

                    if (HDDINFO.hdd_state == 3) {
                        HDDMes->MakeMsg(0x66);
                    }
                } else if (0 < HDDINFO.connect && HDDINFO.hdd_state == 1) {
                    HDDMes->MakeMsg(0x6A);
                } else if (0 < HDDINFO.app_install) {
                    HDDMes->MakeMsg(0x65);
                } else if (HDDINFO.app_install < 0) {
                    HDDMes->MakeMsg(0x6B);
                } else if (HDDINFO.install_space == 0) {
                    HDDMes->MakeMsg(0x68);
                } else {
                    HDDMes->MakeMsg(0x67);
                }

                break;
            case HDD_PHASE_CONFIRM:
                HDDMesDrawFlag = 1;

                if (HDDConfirmType == HDD_CONFIRM_EXIT) {
                    HDDMes->MsgPreset(11);
                    HDDMes->SetAbsPos(5);
                    HDDMes->MakeMsg(2);
                    HDDMes->SetMsgCursor(1);
                } else {
                    next_phase = HDD_PHASE_ERROR;

                    if (HDDINFO.connect == 0) {
                        HDDMes->MsgPreset(10);
                        HDDMes->SetAbsPos(5);

                        if (HDDINFO.hdd_state == 3) {
                            HDDMes->MakeMsg(0x66);
                        }

                        if (HDDINFO.hdd_state == 1) {
                            HDDMes->MakeMsg(0x6A);
                        }
                    } else if (0 < HDDINFO.app_install) {
                        HDDMes->MsgPreset(10);
                        HDDMes->MakeMsg(0x65);
                        HDDMes->SetAbsPos(5);
                    } else if (HDDINFO.app_install < 0) {
                        HDDMes->MsgPreset(10);
                        HDDMes->SetAbsPos(5);
                        HDDMes->MakeMsg(0x67);

                        if (HDDINFO.app_install == -1000 || HDDINFO.app_install == -1001) {
                            HDDMes->MakeMsg(0x6B);
                        }
                    } else if (HDDINFO.install_space == 0) {
                        HDDMes->MsgPreset(10);
                        HDDMes->SetAbsPos(5);
                        HDDMes->MakeMsg(1);
                    } else if (HDDINFO.install_space < 0) {
                        HDDMes->MsgPreset(10);
                        HDDMes->SetAbsPos(5);
                        HDDMes->MakeMsg(0x64);
                    } else {
                        next_phase = HDD_PHASE_CONFIRM;
                        HDDMes->MsgPreset(11);
                        HDDMes->MakeMsg(10);
                        HDDMes->SetAbsPos(5);
                        HDDMes->SetMsgCursor(1);
                    }
                }

                break;
            case HDD_PHASE_EXIT:
                HDDMesDrawFlag = 0;
                TitleScene->fade.FadeOut(0x28, 0.0f, 0.0f, 0.0f);
                break;
            case HDD_PHASE_INSTALL:
                if (CreateInstallThread(static_cast<u_long128 *>(HDDINFO.work), 0x70000) != 0) {
                    TitleScene->PlayBGM(0, -1, 1.0f);
                    HDDINFO.progress = 0;
                    HDDDlBarDrawFlag = 1;
                    HDDINFO.installing = 1;
                    HDDMesDrawFlag = 0;
                    HDDMes2->MsgPreset(0x12);
                    HDDMes2->SetAbsPos(8);
                    HDDMes2->MakeMsg(0x7B);
                    StepInstallThread();
                } else {
                    HDDMes->MsgPreset(10);
                    HDDMes->SetAbsPos(5);
                    HDDMes->MakeMsg(0x64);
                    next_phase = HDD_PHASE_ERROR;
                }

                break;
            case HDD_PHASE_RESULT:
                DeleteInstallThread();
                HDDINFO.connect = HddConectCheck(&HDDINFO.hdd_state);
                HDDINFO.app_install = CheckAppInstallForTitle();
                HDDINFO.install_space = CheckInstallSpace();
                HDDDlBarDrawFlag = 0;
                HDDMesDrawFlag = 1;
                HDDMes->MsgPreset(10);
                HDDMes->SetAbsPos(5);
                HDDMes->SetMsgCursor(-1);

                if (HDDINFO.result < 0) {
                    HDDMes->MakeMsg(0xC8);
                } else if (0 < HDDINFO.connect && 0 < HDDINFO.app_install && HDDINFO.result == 0) {
                    HDDMes->MakeMsg(0x1E);
                } else {
                    HDDMes->MakeMsg(0xC8);
                }

                break;
            case HDD_PHASE_CANCEL_ASK:
                InstallPause();
                HDDMes->MsgPreset(11);
                HDDMes->SetAbsPos(5);
                HDDMes->MakeMsg(0x78);
                HDDMes->SetMsgCursor(1);
                HDDDlBarDrawFlag = 0;
                HDDMesDrawFlag = 1;
                break;
            case HDD_PHASE_CANCEL:
                InstallPause();
                InstallCancel();
                HDDMesDrawFlag = 1;
                HDDDlBarDrawFlag = 0;
                HDDMes->MsgPreset(0x12);
                HDDMes->SetAbsPos(5);
                HDDMes->MakeMsg(0x79);
                break;
            case HDD_PHASE_CANCELLED:
                HDDMes->MakeMsg(0x15);
                break;
            case HDD_PHASE_IMAGE_FADE:
                HDDMesDrawFlag = 0;

                for (int i = 0; i < HDDnowDisplayImageNo; i++) {
                    HDDImageAlpha[i] = 0;
                }

                break;
        }

        HDDPhase = next_phase;
    }

    return 0;
}

void DrawMenuDl(int x, int y, int width, int alpha, float rate) {
    // Left, center and right texture rectangles for the three installation panel rows.
    static short table[3][12] = {
        {0, 0,  32, 32, 32, 0,  32, 32, 64, 0,  32, 32},
        {0, 32, 32, 16, 32, 32, 32, 16, 64, 32, 32, 16},
        {0, 48, 32, 76, 32, 48, 32, 76, 64, 48, 32, 76},
    };

    mgCDrawPrim prim;
    mgRect<int> frame_tex;
    mgRect<int> bar_tex;
    mgRect<int> frame_put;
    mgRect<int> bar_put;
    mgRect<int> shadow_put;
    mgRect<int> body_put;

    SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
    prim.Begin(6);
    prim.Texture(HDDDlBar);
    prim.Color(0x80, 0x80, 0x80, alpha);
    frame_tex.Set(0x74, 0, 0xC, 0xC);
    bar_tex.Set(0x6D, 1, 6, 0xA);
    frame_put.Set(x + 4, y + 0x2E, width - 0xA, 0xE);
    PrimQuad(&prim, frame_put, frame_tex);
    prim.End();
    prim.Begin(6);
    int   end_width = table[0][2] - 0x14 + table[1][4];
    float inner = (static_cast<float>(width) - static_cast<float>(end_width)) - 2.0f;
    int   bar_width = static_cast<int>(inner * rate);

    if (rate < 1.0f) {
        prim.Color(0x80, 0x80, 0x80, alpha);
    } else {
        prim.Color(0x40, 0x94, 0x40, alpha);
    }

    bar_put.Set(x + 0x17, y + 0x2F, bar_width, 0xA);
    PrimQuad(&prim, bar_put, bar_tex);
    prim.End();
    prim.Bilinear(0);
    prim.Begin(6);

    for (int i = 0; i < 3; i++) {
        prim.Color(0, 0, 0, alpha >> 2);
        shadow_put.Set(x + 4, y + 4, width, table[i][3]);
        Menu3DivideTextureDraw(&prim, shadow_put, table[i], 1);
        prim.Color(0x80, 0x80, 0x80, alpha);
        body_put.Set(x, y, width, table[i][3]);
        Menu3DivideTextureDraw(&prim, body_put, table[i], 1);
        y += table[i][3];
    }

    prim.End();
}

/**
 *
 * Draws the hard drive installation image, progress, and messages.
 *
 */
void TitleHDDInstallDraw() {
    const gfx::UiAnchorScope page({.layer = gfx::UiLayer::Menu});
    // Installation progress captions indexed by the selected language.
    static char *infomsg[7] = {
        " ",
        "Now installing.",
        "Installing...",
        "Installing...",
        "Installing...",
        "Installing...",
        "Installing...",
    };

    mgCTextureManager *textures = &mgTexManager;

    if (HDDBGTex != nullptr) {
        textures->ReloadTexture(HDDBGTex->block, (sceVif1Packet *) nullptr);
        PrimQuad(HDDBGTex, mgRect<int>(0, 0, 0x200, 0x1A0), mgRect<int>(0, 0, 0x200, 0x1A0), 0x80, 0x80, 0x80, 0x80);
    }

    if (HDDSysImage != nullptr && HDDMesDrawFlag == 0) {
        textures->ReloadTexture(HDDSysImage->block, (sceVif1Packet *) nullptr);
        float cursor[2] = {160.0f, 180.0f};
        mgCDrawPrim prim;
        SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
        prim.Begin(MG_PRIM_SPRITE);
        prim.Texture(HDDSysImage);
        prim.Color(0x80, 0x80, 0x80, 0x80);
        if (!dc2::text::DrawTitleButton(prim, cursor[0], cursor[1], dc2::text::TitleButton::Continue)) {
            PrimQuad(&prim, cursor[0], cursor[1], mgRect<int>(0x12E, 0x94, 0xD2, 0x36));
        }
        prim.End();

        static int count = 0;

        // The frame counter advances through a float add, as retail does.
        count += 1.0f;

        if (1000000.0f < static_cast<float>(count)) {
            count = 0;
        }

        cursor[0] -= 30.0f;
        cursor[1] += 12.0f;
        cursor[0] += 6.0f * cosf(0.05235988f * static_cast<float>(count));
        cursor[1] += 4.0f * sinf(0.10471976f * static_cast<float>(count));
        PrimQuad(HDDSysImage, cursor[0], cursor[1], mgRect<int>(0, 0x28, 0x28, 0x20), 0x80, 0x80, 0x80, 0x80);
    }

    int block = -1;

    if (HDDImage[HDDnowDisplayImageNo] != nullptr) {
        for (int i = 0; i < 10; i++) {
            if (block != HDDImage[i]->block) {
                textures->ReloadTexture(HDDImage[i]->block, (sceVif1Packet *) nullptr);
                block = HDDImage[i]->block;
            }

            PrimQuad(HDDImage[i], 0.0f, 0.0f, mgRect<int>(0, 0, 0x200, 0x1A0), HDDImageAlpha[i], 0x80, 0x80, 0x80);
        }
    }

    if (HDDDlBarDrawFlag != 0) {
        if (HDDDlBar != nullptr) {
            textures->ReloadTexture(HDDDlBar->block, (sceVif1Packet *) nullptr);
            DrawMenuDl(0x88, 0x9C, 0xF0, 0x80, static_cast<float>(HDDINFO.progress) / 100.0f);
            textures->ReloadTexture(0x46, (sceVif1Packet *) nullptr);

            CMenuFont font;
            font.SetStr(infomsg[LanguageCode]);
            font.SetPos(0xA6, 0xAE);
            font.DrawDirect(font.str, font.pos_x, font.pos_y);

            if (HDDMes2 != nullptr) {
                HDDMes2->StepMsg();
                HDDMes2->DrawMsg();
            }
        }
    }

    if (HDDMesDrawFlag != 0) {
        if (HDDMes != nullptr) {
            textures->ReloadTexture(HDDMes->texture_block, (sceVif1Packet *) nullptr);
            HDDMes->StepMsg();
            HDDMes->DrawMsg();
        }
    }
}

/**
 *
 * Checks whether the title can use an installed game image.
 *
 */
int CheckAppInstallForTitle() {
    if (GetMainFileDev() == 3) {
        return 1;
    }

    return CheckAppInstall();
}

/**
 *
 * Checks for a connected hard drive with an installed game image.
 *
 */
int CheckHDDInstall() {
    if (0 < HddConectCheck(nullptr)) {
        if (0 < CheckAppInstallForTitle()) {
            return 1;
        }
    }

    return 0;
}

namespace {
/**
 *
 * Screen rectangles of the five language rows, which the picker draws and the mouse selects.
 *
 */
std::array<MenuMouseRect, 5> TitleLanguageRows() {
    std::array<MenuMouseRect, 5> rows{};
    const auto                   x = static_cast<float>((mgScreenWidth / 2) - 105);
    float                        y = 70.0f;
    for (auto &row : rows) {
        row = {.x = x, .y = y, .w = 210.0f, .h = 54.0f};
        y += 60.0f;
    }
    return rows;
}
} // namespace

void TitleLangSelInit(mgCMemory *memory) {
    int file_size = {};
    u8 *buffer = {};

    GamePad__2.SetAutoRepeat(PAD_UP | PAD_DOWN, 0xF, 4);
    GamePad__2.MenuModeOn(0x78);
    title_lang_select = 0;
    mgFrameRate = native60::FieldsPerFrame(1);
    buffer = reinterpret_cast<u8 *>(memory->stGetTop());
    LoadFile2("textures/title/lang_select.json", dc2::memory::AvailableFrom(*memory, buffer), &file_size, 0);
    memory->Alloc(file_size / 16 + 1);
    mgTexManager.EnterIMGFile(buffer, 1, nullptr, nullptr);
    lang_tex = mgTexManager.GetTexture("lang_select", -1);
    title_lang_phase = TITLE_LANG_FADE_IN;
    title_lang_curxy[0] = 100.0f;
    title_lang_fadealpha = 0x80;
    title_lang_curxy[1] = 100.0f;
    title_lang_cursor_cnt = 0;
}

void TitleLangSelEnd() {
    if (lang_tex) mgTexManager.DeleteBlock(lang_tex->block);
    lang_tex = nullptr;
    mgFrameRate = native60::FieldsPerFrame(2);
    GamePad__2.AutoRepeatOff();
    GamePad__2.MenuModeOff();
}

int TitleLangSelKey() {
    switch (title_lang_phase) {
        case TITLE_LANG_FADE_IN:
            title_lang_fadealpha -= 6;

            if (title_lang_fadealpha <= 0) {
                title_lang_fadealpha = 0;
                title_lang_phase += 1;
            }

            break;
        case TITLE_LANG_SELECT:
            if (GamePad__2.Down(PAD_UP) != 0) {
                title_lang_select -= 1;
            }

            if (GamePad__2.Down(PAD_DOWN) != 0) {
                title_lang_select += 1;
            }

            if (title_lang_select < 0) {
                title_lang_select = 4;
            }

            if (title_lang_select > 4) {
                title_lang_select = 0;
            }

            title_lang_select = MenuMouseRows(TitleLanguageRows(), title_lang_select, 0);
            if (GamePad__2.Down(PAD_CROSS) != 0) {
                title_lang_phase += 1;
            }

            break;
        case TITLE_LANG_FADE_OUT:
            title_lang_fadealpha += 6;

            if (title_lang_fadealpha >= 0x80) {
                title_lang_fadealpha = 0x80;
                TitleLangSelEnd();
                return title_lang_select + 1;
            }

            break;
    }

    return 0;
}

/**
 *
 * Returns the language number selected by the title language menu.
 *
 */
int GetSelectLanguageNo() {
    return title_lang_select + 1;
}

void TitleLangSelDraw() {
    const gfx::UiAnchorScope page({.layer = gfx::UiLayer::Menu});
    if (lang_tex != nullptr) {
        mgTexManager.ReloadTexture(lang_tex->block, (sceVif1Packet *) nullptr);
        const auto rows = TitleLanguageRows();
        const float cursor_goal_x = rows.front().x - 38.0f;
        const float cursor_goal_y = rows[title_lang_select].y + 12.0f;
        mgRect<int> row_rect;
        mgRect<int> cursor_rect;

        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            const auto &row = rows[i];
            row_rect.Set(0, i * static_cast<int>(row.h), static_cast<int>(row.w), static_cast<int>(row.h));
            mgCDrawPrim prim;
            SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
            prim.Begin(MG_PRIM_SPRITE);
            prim.Texture(lang_tex);
            prim.Color(0x80, 0x80, 0x80, 0x80);
            if (!dc2::text::DrawTitleLanguage(prim, row.x, row.y, i)) {
                PrimQuad(&prim, row.x, row.y, row_rect);
            }
            prim.End();
        }

        CalcMenu1(cursor_goal_x, &title_lang_curxy[0], 4.0f, 0.0f, 0);
        CalcMenu1(cursor_goal_y, &title_lang_curxy[1], 4.0f, 0.0f, 0);
        float sway_x = mgAngleLimit(0.05235988f * static_cast<float>(title_lang_cursor_cnt));
        float sway_y = mgAngleLimit(0.10471976f * static_cast<float>(title_lang_cursor_cnt));
        float cursor_x = title_lang_curxy[0] + 6.0f * cosf(sway_x);
        float cursor_y = 10.0f + title_lang_curxy[1] + 4.0f * sinf(sway_y);
        cursor_rect.Set(0xD8, 0x168, 0x28, 0x18);
        PrimQuad(lang_tex, cursor_x, cursor_y, cursor_rect, 0x80, 0x80, 0x80, 0x80);
        title_lang_cursor_cnt++;

        if (title_lang_cursor_cnt > 10000000) {
            title_lang_cursor_cnt = 0;
        }

        DrawMenuFillBox(0.0f, 0.0f, 512.0f, 448.0f, title_lang_fadealpha, 0, 0, 0);
    }
}

int TitleSelectInit;

namespace {
int CopyrightStepCore() {
    switch (TitleCopyRightDispPhase) {
        case COPYRIGHT_PHASE_DELAY:
            TitleCopyRightDispCounter++;

            if (TitleCopyRightDispCounter > PAL_TIMING(25, 30)) {
                TitleCopyRightDispCounter = 0;
                TitleCopyRightDispPhase = COPYRIGHT_PHASE_FADE_IN;
                TitleScene->fade.FadeIn(50);
            }

            break;
        case COPYRIGHT_PHASE_TRIAL_WAIT:
            if (TitleScene->fade.FadeCheck() != 0) {
                TitleCopyRightDispCounter = 0;
                TitleCopyRightDispPhase = COPYRIGHT_PHASE_TRIAL_SHOW;
            }

            break;
        case COPYRIGHT_PHASE_TRIAL_SHOW:
            TitleCopyRightDispCounter++;

            if (TitleCopyRightDispCounter > PAL_TIMING(75, 90)) {
                TitleCopyRightDispPhase = COPYRIGHT_PHASE_TRIAL_FADE_OUT;
                TitleScene->fade.FadeOut(20, 0.0f, 0.0f, 0.0f);
            }

            break;
        case COPYRIGHT_PHASE_TRIAL_FADE_OUT:
            if (TitleScene->fade.FadeCheck() != 0) {
                TitleCopyRightDispPhase = COPYRIGHT_PHASE_FADE_IN;
                TitleScene->fade.FadeIn(30);
            }

            break;
        case COPYRIGHT_PHASE_FADE_IN:
            if (TitleScene->fade.FadeCheck() != 0) {
                TitleCopyRightDispCounter = 0;
                TitleCopyRightDispPhase = COPYRIGHT_PHASE_SHOW;
            }

            break;
        case COPYRIGHT_PHASE_SHOW:
            TitleCopyRightDispCounter++;

            if (TitleCopyRightDispCounter >= PAL_TIMING(75, 90)) {
                TitleCopyRightDispPhase = COPYRIGHT_PHASE_FADE_OUT;
                TitleScene->fade.FadeOut(30, 0.0f, 0.0f, 0.0f);
            }

            break;
        case COPYRIGHT_PHASE_FADE_OUT:
            if (TitleScene->fade.FadeCheck() != 0) {
                TitleCopyRightDispPhase = COPYRIGHT_PHASE_MOVIE_LOAD;
                mgTexManager.ReloadTexture(0x43, (sceVif1Packet *) nullptr);
                DrawMenuFillBox(0x80, 0, 0, 0);
                RushMovie->Load("movie/L5LOGO.mp4", 512, 416, true, false);
                RushMovie->Play("moviework");
                RushMovie->SwitchThread();

                while (RushMovie->IsStarted() == 0) {
                    RushMovie->SwitchThread();
                }

                TitleSkipLogoFlag = 0;
            }

            break;
        case COPYRIGHT_PHASE_MOVIE_LOAD:
            TitleScene->fade.Initialize();
            TitleCopyRightDispPhase = COPYRIGHT_PHASE_MOVIE;
            break;
        case COPYRIGHT_PHASE_MOVIE:
            if (TitleSkipLogoFlag == 0 && (GamePad__2.Down(PAD_CIRCLE) != 0 || GamePad__2.Down(PAD_START) != 0)) {
                TitleSkipLogoFlag = 1;
                TitleScene->fade.FadeOut(20, 0.0f, 0.0f, 0.0f);
            }

            if (RushMovie->EndCheck() != 0 || (TitleSkipLogoFlag != 0 && TitleScene->fade.FadeCheck() != 0)) {
                TitleCopyRightDispPhase = COPYRIGHT_PHASE_MOVIE_END;
                TitleScene->fade.FadeOut(-1, 0.0f, 0.0f, 0.0f);
            }

            break;
        case COPYRIGHT_PHASE_MOVIE_END:
            TitleCopyRightDispPhase = COPYRIGHT_PHASE_END;
            TitleScene->fade.FadeOut(-1, 0.0f, 0.0f, 0.0f);
            break;
        case COPYRIGHT_PHASE_END:
            return 1;
    }

    return 0;
}
} // namespace

#include "common.h"

#include "mg_texture.hpp"
#include "mglib.hpp"
#include "nd_meswin.hpp"
#include "object/menu/loading_screen.hpp"
#include "title.hpp"

extern ClsMes *TitleMCCheckMes asm("Title_MCCheckMes");

namespace {
// System message 102, "Reading memory card (PS2).", which retail shows while it scans both cards at boot.
constexpr int kReadingCardMessage = 0x66;
} // namespace

// The PC save folder needs no boot scan notice. The no-space and no-card notices still draw.
void TitleMCCheckDraw() {
    const gfx::UiAnchorScope page({.layer = gfx::UiLayer::Menu});
    if (TitleMCCheckMes != nullptr && TitleMCCheckMes->mes_no != kReadingCardMessage) {
        mgTexManager.ReloadTexture(0x46, static_cast<sceVif1Packet *>(nullptr));
        TitleMCCheckMes->Step();
        TitleMCCheckMes->DrawMesWin();
    }
}

// The copyright notice and the Level-5 logo movie, which game.skip_intro passes straight by.
int TitleCopyRightStep() {
    return PortSkipIntro() ? 1 : CopyrightStepCore();
}
