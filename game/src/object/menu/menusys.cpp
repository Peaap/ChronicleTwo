#include "platform/gameplay_balance.hpp"
#include "platform/gameplay_services.hpp"
#include "platform/item_definitions.hpp"
#include "menu_panel.hpp"
#include "ui/item_picker.hpp"
#include "ui/bulk_sale.hpp"
#include "ui/idea_book.hpp"
#include "menu_mouse_make.hpp"
#include "platform/gameplay_events.hpp"
#include "platform/paths.hpp"
#include "platform/qol.hpp"
#include "platform/input.hpp"
#include <fstream>
#include <map>
#include "monster.hpp"
#include <fstream>
#include "ui/menu_layout.hpp"
#include "common.h"
#include "asset_directory.hpp"
#include "mw_runtime.h"

#include <libvu0.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>
#include <unordered_map>

#include "charasetup.hpp"
#include "dataread.hpp"
#include "dng_main.hpp"
#include "dynamicanime.hpp"
#include "effscript.hpp"
#include "font.hpp"
#include "object/menu/menu_panel.hpp"
#include "gamedata.hpp"
#include "inventmn.hpp"
#include "log/log.hpp"
#include "mainloop.hpp"
#include "maintex.hpp"
#include "map.hpp"
#include "memory/tracked_copy.hpp"
#include "menu_mouse_item.hpp"
#include "menu_world.hpp"
#include "render/renderer.hpp"
#include "menuaqua.hpp"
#include "platform/native_60.hpp"
#include "platform/replay_timing.hpp"
#include "menuchr.hpp"
#include "menucls1.hpp"
#include "menucommon.hpp"
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menushop.hpp"
#include "menusys.hpp"
#include "mg_drawprim.hpp"
#include "mg_math.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "nameregi.hpp"
#include "object/menu/event_item_selection.hpp"
#include "object/menu/inventory_browser.hpp"
#include "object/menu/weapon_build_up_layout.hpp"
#include "object/menu/weapon_build_up_plan.hpp"
#include "options/rows.hpp"
#include "pal_timing.hpp"
#include "platform/config.hpp"
#include "prespr.hpp"
#include "savedata.hpp"
#include "scenesnd.hpp"
#include "scriptinterpreter.hpp"
#include "sound.hpp"
#include "storage/password.hpp"
#include "stubs/menusys.hpp"
#include "sysmes.hpp"
#include "text/bounded.hpp"
#include "text/lettering.hpp"
#include "text/menu_label.hpp"
#include "userdata.hpp"
#include "ui/layout.hpp"

bool dc2::text::DrawInventoryFormLabel(mgCDrawPrim &prim, mgRect<float> put, const char *form_name,
                                      const char *part_name) {
    const std::string_view form(form_name), part(part_name);
    if (form.starts_with("form_view") && (part == "slu" || part == "slu0" || part == "slu1" ||
                                          part == "slu2" || part == "capslu" || part == "shkisl")) {
        return DrawGaugeGlyph(prim, put, '/');
    }
    if (LanguageCode < LANG_JAPANESE || LanguageCode > LANG_SPANISH) {
        return false;
    }

    using Names = std::string_view[6];
    constexpr Names weapon[] = {
        {"攻撃", "Attack", "Attaque", "Angriff", "Attacco", "Ataque"},
        {"耐久", "Durable", "Solidité", "Haltbar", "Robustezza", "Fuerte"},
        {"炎", "Flame", "Feu", "Hitze", "Fuoco", "Llama"},
        {"冷気", "Chill", "Froid", "Kälte", "Ghiaccio", "Frío"},
        {"稲妻", "Lightning", "Éclair", "Blitz", "Fulmine", "Rayo"},
        {"風", "Cyclone", "Cyclone", "Tornado", "Ciclone", "Ciclón"},
        {"粉砕力", "Smash", "Masse", "Zerschlagen", "Distruzione", "Golpe"},
        {"退魔", "Exorcism", "Exorcisme", "Exorzismus", "Esorcismo", "Exorcismo"},
        {"ケモノ斬り", "Beast", "Animalité", "Tier", "Bestia", "Bestia"},
        {"うろこ斬り", "Scale", "Écaille", "Schuppe", "Squama", "Escala"},
    };
    constexpr Names fishing[] = {
        {"飛距離", "Flight", "Lancer", "Flug", "Lancio", "Vuelo"},
        {"強度", "Strength", "Force", "Stärke", "Forza", "Fuerza"},
        {"しなり", "Resilience", "Élasticité", "Belastbarkeit", "Resistenza", "Resistencia"},
        {"にぎりごこち", "Grip", "Prise", "Griff", "Presa", "Agarre"},
        {"運のよさ", "Luck", "Chance", "Glück", "Fortuna", "Suerte"},
    };
    constexpr Names synthesis = {"合成ポイント", "Synthesis Point", "Points de synthèse", "Synthese-Punkt",
                                 "Punti Sintesi", "Puntos de Síntesis"};
    constexpr Names capacity = {"キャパシティ", "Capacity", "Capacité", "Kapazität", "Capacità", "Capacidad"};
    constexpr Names experience = {"EXP", "EXP", "PEx", "EP", "ESP", "EXP"};
    constexpr Names core = {"コア", "Core", "Noyau", "Kern", "Nucleo", "Núcleo"};
    constexpr Names body = {"ボディ", "Body", "Torse", "Körper", "Torso", "Cuerpo"};
    const bool capacity_plate = form == "form_view2" && part == "capbrd";
    const bool experience_plate = (form == "form_view2" && part == "absfrm") ||
                                  (form == "EXPBRD" && part == "rbfrm_pt");
    const bool ridepod_piece = form == "form_view2" && (part == "SHC" || part == "SHB");
    std::string_view word;
    if (form == "form_view1" && part == "fup") {
        word = synthesis[LanguageCode];
    } else if (capacity_plate) {
        word = capacity[LanguageCode];
    } else if (experience_plate) {
        word = experience[LanguageCode];
    } else if (ridepod_piece) {
        word = (part == "SHC" ? core : body)[LanguageCode];
    } else if (part.starts_with("index") && part.size() == 6 && part.back() >= '0' && part.back() <= '9') {
        const auto index = static_cast<std::size_t>(part.back() - '0');
        if (form == "form_view1" || form == "SPECHECK") {
            word = weapon[index][LanguageCode];
        } else if (form == "form_view4" && index < std::size(fishing)) {
            word = fishing[index][LanguageCode];
        }
    }
    constexpr LetteringStyle style = {
        .typeface = dc2::font::Typeface::Menu, .rim = 0.7f, .shadow_x = 0.7f, .shadow_y = 0.8f,
        .shadow_floor = 1.0f, .fill = 235.0f, .dark = {18.0f, 15.0f, 15.0f},
    };
    if (word.empty() || !HasLetteringGlyphs(style.typeface, word)) {
        return false;
    }
    if (capacity_plate || experience_plate) {
        const mgRect<int> cell = capacity_plate ? mgRect<int>{418, 186, 94, 40} : mgRect<int>{416, 140, 96, 46};
        const mgRect<int> ink = capacity_plate ? mgRect<int>{13, 3, 50, 9} : mgRect<int>{11, 2, 19, 7};
        const int right = ink.left + ink.right;
        const int bottom = ink.top + ink.bottom;
        const float sx = put.right / cell.right;
        const float sy = put.bottom / cell.bottom;
        const auto plate = [&](int x, int y, int w, int h, bool fill = false) {
            PrimQuad_f_(&prim, {put.left + x * sx, put.top + y * sy, w * sx, h * sy},
                        fill ? mgRect_i_{cell.left + right + 1, cell.top + y, 1, h}
                             : mgRect_i_{cell.left + x, cell.top + y, w, h});
        };
        plate(0, 0, cell.right, ink.top);
        plate(0, ink.top, ink.left, ink.bottom);
        plate(right, ink.top, cell.right - right, ink.bottom);
        plate(0, bottom, cell.right, cell.bottom - bottom);
        plate(ink.left, ink.top, ink.right, ink.bottom, true);
        constexpr LetteringStyle caption = {
            .typeface = dc2::font::Typeface::Menu, .rim = 0.0f, .shadow_x = 0.0f, .shadow_y = 0.0f,
            .shadow_floor = 0.0f, .fill = 40.0f, .dark = {40.0f, 29.0f, 14.0f},
        };
        const float advance = LetteringAdvance(caption.typeface, word);
        const float em = ink.bottom * 1.16f;
        DrawLettering(prim, caption, word, put.left + (ink.left + ink.right * 0.5f) * sx,
                      put.top + (bottom - 1.5f) * sy, std::min(em, (ink.right - 2.0f) / advance), em,
                      sx, sy, LetteringAlign::InkCentre);
        return true;
    }
    const float em = put.bottom * 0.93f;
    const float advance = LetteringAdvance(style.typeface, word);
    return DrawLettering(prim, style, word, put.left + 0.5f, put.top + put.bottom * 0.79f,
                         std::min(em, (put.right - 1.0f) / advance), em, 1.0f, 1.0f);
}

/**
 *
 * Rounds a byte count up to the number of 16-byte allocation blocks.
 *
 */
inline unsigned int QuadwordsFor(int bytes) {
    return (static_cast<unsigned int>(bytes) & 0xF) ? (static_cast<unsigned int>(bytes) >> 4) + 1 : (static_cast<unsigned int>(bytes) >> 4);
}

/**
 *
 * Steps of spending a fishing rod's points, as CBaseMenuClass::step holds them in MENU_ASK_MODE_ROD_POINTS.
 *
 */
// clang-format off
enum MENU_ROD_POINTS_STEP {
    MENU_ROD_POINTS_STEP_ADJUST          = 0, /**< Moving points between the rod's parameters. */
    MENU_ROD_POINTS_STEP_CONFIRM_SAVE    = 1, /**< Asking whether to keep the new parameters. */
    MENU_ROD_POINTS_STEP_CONFIRM_DISCARD = 2, /**< Asking whether to throw the changes away. */
};

// clang-format on

/**
 *
 * Costs and limits of a fishing rod's parameters.
 *
 */
// clang-format off
enum MENU_ROD_POINTS {
    MENU_ROD_POINTS_PER_LEVEL = 100, /**< Points one level of a parameter costs. */
    MENU_ROD_PARAM_MAX        = 100, /**< Highest level of a parameter. */
};

// clang-format on

/**
 *
 * Timing of the blink of the parameters a fusion raised.
 *
 */
// clang-format off
enum MENU_FUSION_BLINK {
    MENU_FUSION_BLINK_PERIOD  = 0x3C, /**< Frames of one blink. */
    MENU_FUSION_BLINK_LAST_ON = 0x19, /**< Last frame of a blink in which the parameters are lit. */
};

// clang-format on

/**
 *
 * Colour channels of a parameter, normally and when a fusion raised it.
 *
 */
// clang-format off
enum MENU_FUSION_COLOR {
    MENU_FUSION_COLOR_NORMAL   = 0x80, /**< Every channel of an unchanged parameter. */
    MENU_FUSION_COLOR_RAISED_R = 0x54, /**< Red channel of a raised parameter. */
    MENU_FUSION_COLOR_RAISED_G = 0x54, /**< Green channel of a raised parameter. */
    MENU_FUSION_COLOR_RAISED_B = 0xA4, /**< Blue channel of a raised parameter. */
};

// clang-format on

/**
 *
 * What a button does in the item menu while no question is open, as CMenuItemInfo::PushKey decides it.
 *
 */
// clang-format off
enum MENU_ITEM_KEY_ACTION {
    MENU_ITEM_KEY_ACTION_NONE           = 0,    /**< Nothing. */
    MENU_ITEM_KEY_ACTION_DENIED         = 5,    /**< Plays the cancel sound. */
    MENU_ITEM_KEY_ACTION_OPEN_COMMAND   = 10,   /**< Opens the command list of the item at the cursor. */
    MENU_ITEM_KEY_ACTION_PLACE_ITEM     = 0x14, /**< Puts the carried item down, fuses it or uses it at the cursor. */
    MENU_ITEM_KEY_ACTION_TAKE_ALL       = 0x1E, /**< Picks up the whole stack at the cursor. */
    MENU_ITEM_KEY_ACTION_SORT_BAG       = 0x28, /**< Sorts the inventory. */
    MENU_ITEM_KEY_ACTION_CANCEL         = 0x32, /**< Puts the carried item back, or closes the menu. */
    MENU_ITEM_KEY_ACTION_USE_ON_CHARA   = 0x3C, /**< Equips or uses the carried item on the shown character. */
    MENU_ITEM_KEY_ACTION_USE_ON_WEAPON  = 0x46, /**< Fuses or uses the carried item on the shown weapon. */
    MENU_ITEM_KEY_ACTION_USE_ON_ROBO    = 0x50, /**< Fits or uses the carried item on the ridepod. */
    MENU_ITEM_KEY_ACTION_USE_ON_MONSTER = 0x5A, /**< Uses the carried item on the monster form. */
    MENU_ITEM_KEY_ACTION_LEAVE_PAGE     = 100,  /**< Puts the carried item back without reloading models. */
    MENU_ITEM_KEY_ACTION_UNUSED         = 0x6E, /**< Does nothing. */
    MENU_ITEM_KEY_ACTION_BUILD_UP_INFO  = 0x78, /**< Shows what the shown weapon can be built up into. */
};

// clang-format on

static void MenuItemDebugKey();

/**
 *
 * Groups the model, skin, and outline data loaded for a menu character.
 *
 */
struct MenuCharaReadBuffers {
    u_int *model;   /**< Loaded model data. */
    u_int *skin;    /**< Loaded skin data. */
    u_int *outline; /**< Loaded outline data. */
};

static void MenuItemDebugDraw();
static void MenuPosFormValueSetCharaRobo(ROBO_DATA *robo, int flag);

/**
 *
 * Next write address for character model data.
 *
 */
static u8 *MainCharaReadStackReadAdr;

/**
 *
 * Weapon repair effect of the item menu.
 *
 */
CRepairManager *MenuRepairMan;

/**
 *
 * Saved cursor place on the inventory board.
 *
 */
static s16 MenuItem_ItemBoardTopSelect;

/**
 *
 * Owned-item limit flags for each character's three active slots.
 *
 */
u8 menu_chara_activeItem_limmit_check[2][3];

/**
 *
 * Status comparison form for a spectrum fusion.
 *
 */
static CMenuPosDataForm *MenuSpectolSatusCheckForm;

/**
 *
 * Background fade form behind the spectrum status comparison.
 *
 */
static CMenuPosDataForm *MenuSpectolSatusCheckBGFadeForm;

/**
 *
 * Visibility state of the discard message window.
 *
 */
static s8 TrushMesWindowFlag;

/**
 *
 * Motion range of the equipped weapon preview.
 *
 */
static float ActiveMenuWeaponCharaRange;

/**
 *
 * Character whose weapon preview environment is active.
 *
 */
static CActionChara *MenuWeaponEnvSetChara;

/**
 *
 * Non-zero while the character status texture is hidden.
 *
 */
s8 MenuStatusMode;

/**
 *
 * Texture of the character status display.
 *
 */
mgCTexture *MenuStatusTex;

/**
 *
 * Active item-menu controller.
 *
 */
static CMenuItemInfo *CMenuItemInfoPt;

/**
 *
 * Effects of the current spectrumisation or fusion.
 *
 */
CMenuEffect *MenuEffect[2];

/**
 *
 * Loaded spectrumisation sound data.
 *
 */
static u32 *MenuItemSpectolTransSoundBuffer;

/**
 *
 * Attachment and weapon participating in a spectrum fusion.
 *
 */
CGameDataUsed *SpectolInfo[2];

/**
 *
 * Selected side of the spectrum fusion view.
 *
 */
static s16 SpectolFusion_LeftOrRight;

/**
 *
 * Character model receiving the spectrum fusion effect.
 *
 */
CCharacter2 *SpectolFusionTargetChara;

/**
 *
 * Saved special-ability difference for the fusion status display.
 *
 */
static int save_spectol_fusion_spstatus;

/**
 *
 * Kind of place of the item whose command list is open.
 *
 */
s16 MenuItemCmdArgPos;

/**
 *
 * Why the last ridepod part could not be fitted: 1 for too little capacity, 2 for a broken energy pack, 0 when it fits.
 *
 */
static s16 MenuItemCommand_RoboPackBreakFlag;

/**
 *
 * Side of the screen used by the item command window.
 *
 */
int MenuItemCommandDir;

/**
 *
 * Quantity currently selected by the how-many question.
 *
 */
static int MenuHowHaveMuchNum;

/**
 *
 * Maximum number of items available to spectrumise.
 *
 */
static s16 SpectolBreakNum_Limit;

/**
 *
 * Number of items selected for spectrumisation.
 *
 */
static s16 SpectolBreakNum;

/**
 *
 * Synthesis points supplied by each spectrumised item.
 *
 */
static s16 SpectolBreakSpPoint;

/**
 *
 * Frame counter of the spectrumisation effect.
 *
 */
float trans_spectol_cnt;

/**
 *
 * Acquisition latch for the spectrumisation result.
 *
 */
static s8 spegetflag;

/**
 *
 * Model framing the spectrumisation preview.
 *
 */
static CActionChara *SpectolFrame;

/**
 *
 * Pending spectrumisation inventory position.
 *
 */
static s16 MenuSpectolTransPos;

/**
 *
 * Non-zero while the preview character rotates.
 *
 */
s8 itemmenu_chr_rotflag;

/**
 *
 * Number of items selected for discard.
 *
 */
static s16 MenuTrushNum;

/**
 *
 * Amplitude of the fusion preview colour oscillation.
 *
 */
static float fusion_color_val;

/**
 *
 * Phase of the spectrumisation frame scale oscillation.
 *
 */
static float SpectolFrameScaleAngle;

/**
 *
 * Opacity of the spectrumisation frame.
 *
 */
static float SpectolFrameFadeAlpha;

/**
 *
 * Non-zero while menu effect scripts are paused.
 *
 */
static int FxScriptManPauseFlag;

/**
 *
 * Item metadata displayed by the debug browser.
 *
 */
static CDataCommon *debug_common_data;

/**
 *
 * Non-zero when the viewed weapon needs refreshing.
 *
 */
static u8 view_weapon_flag;

/**
 *
 * Previous weapon used by the preview comparison.
 *
 */
static CGameDataUsed *OldViewWep;

/**
 *
 * Current weapon used by the preview comparison.
 *
 */
static CGameDataUsed *NewViewWep;

/**
 *
 * Screen coordinates of the weapon repair target.
 *
 */
static int MenuRepairTargetWeaponPos[2];

/**
 *
 * Texture of the weapon build-up board.
 *
 */
mgCTexture *Tex_BuildUpBoard;

/**
 *
 * Ridepod sound bank saved before a preview reload.
 *
 */
static int Robo_Sound_ID_Save;

/**
 *
 * Visibility state of the debug model preview.
 *
 */
static s8 MenuDebugModelDrawFlag;

/**
 *
 * Byte count of the loaded debug model data.
 *
 */
static int MenuDebugSize;

/**
 *
 * Character model displayed by the debug preview.
 *
 */
static CActionChara *MenuDebugItemModel;

/**
 *
 * Camera of the debug model preview.
 *
 */
static mgCCameraFollow *MenuDebugCamera;

/**
 *
 * Phase of the weapon durability warning pulse.
 *
 */
static float WeaponWarningCounter;

/**
 *
 * Non-zero when Monica's saved preview rotation is valid.
 *
 */
static u8 MonicaRotationFlag;

/**
 *
 * Mode of the event-requested item selector.
 *
 */
static s8 MenuItemSelectMode;

/**
 *
 * Active event-requested item selector.
 *
 */
CItemSelect *ItemSelectPtr;

/**
 *
 * Outcome of the most recent item command.
 *
 */
ITEMCMD_RET_PARA MenuItemCmdRet;

/**
 *
 * Model, skin and outline buffers of the preview character.
 *
 */
static MenuCharaReadBuffers MainCharaReadBuffer;

/**
 *
 * Manager of the menu's weapon level-up effects.
 *
 */
static CLevelUpEffectManager MenuLevelUpMan;

/**
 *
 * Arrows and marks surrounding the item-menu cursor.
 *
 */
MENU_ITEM_CURSOR_INFO MenuItemCursorInfo;

/**
 *
 * Parameter-label parts of the weapon build-up display.
 *
 */
static MENUFORMPARTS_TYPE *BuildUpFormInfoIndex[12];

/**
 *
 * Parameter-value parts of the weapon build-up display.
 *
 */
static MENUFORMPARTS_TYPE *BuildUpFormInfoStatusVol[12];

/**
 *
 * Message windows of the discard menu.
 *
 */
static CDC2Mes *TrushMesCls[4];

/**
 *
 * State of the weapon build-up view.
 *
 */
BUILDUP_WEAPON_INFO BuildUpWeaponInfo;

/**
 *
 * Saved parameter differences for the spectrum fusion display.
 *
 */
static s16 save_spectol_fusion_param[12];

/**
 *
 * Ambient colour of the fusion preview model.
 *
 */
static float fusion_ambient[4];

/**
 *
 * Phase of each fusion preview colour component.
 *
 */
static float fusion_color_ang[4];

/**
 *
 * Base position of the equipped weapon preview.
 *
 */
static float MenuWeaponBasePos[4];

/**
 *
 * Screen position of each prospective build-up weapon name.
 *
 */
s16 BuildUpNameXY[3][2];

/**
 *
 * Saved rotation of Monica's preview model.
 *
 */
static float MonicaRotationData[4];

/**
 *
 * Weapon parameter label parts.
 *
 */
static char *WepStatusInfoStrTable[10] = {"index0", "index1", "index2", "index3", "index4", "index5", "index6", "index7", "index8", "index9"};

/**
 *
 * Weapon parameter value parts.
 *
 */
static char *WepStatusInfoStatusVolStrTable[10] = {"st0", "st1", "el0", "el1", "el2", "el3", "el4", "el5", "el6", "el7"};

/**
 *
 * Preview-camera attachment names for character equipment.
 *
 */
static char *focusnametbl[21] = {"ef00", "gun_hand", "hat", "R_foot", "sword_hand", "wr", "ac", "R_foot", "", "", "", "", "", "", "", "", "", "", "", "", ""};

/**
 *
 * Forms of the item-menu preview pages.
 *
 */
static char *ItemMenuFormNameTbl[6] = {"form_view00", "form_view01", "form_view1", "form_view2", "form_view3", "form_view4"};

/**
 *
 * Part names positioning overflow items.
 *
 */
static char *local_over_flow_baseposname[3] = {"item0", "item1", "item2"};

/**
 *
 * Sound effect for each item exchange result.
 *
 */
s16 menu_item_swap_sndtbl[8] = {-1, 3, 3, 4, 1, 4, 3, 6};

/**
 *
 * Inventory equipment slots associated with ridepod commands.
 *
 */
static constexpr int RidepodRows[] = {ROBO_PART_PACK, ROBO_PART_ARM, ROBO_PART_BODY, ROBO_PART_LEG};
static constexpr int RidepodRowCount = std::size(RidepodRows);
// Preserve the full HP bar inside the equipment page even without a widescreen margin.
static dc2::ui::MenuTranslation ItemStatusOffset() {
    const int margin = std::lround(std::abs(menuworld::ItemRegionShift(menuworld::ItemRegion::Equipment)));
    return {-11 + std::clamp(margin - 18, 0, 60), -288};
}

static CGameDataUsed *BagPlace(int place) {
    return MenuUserParam.used_data && place >= 0 && place < MENU_BAG_PLACE_MAX
        ? &MenuUserParam.used_data[place] : nullptr;
}

static CGameDataUsed *EquipmentPlace(int owner, int kind, int slot) {
    if (slot < 0) return nullptr;
    if (owner == USER_CHARA_ROBO && kind == MENU_MOVE_LIST_EQUIP)
        return MenuUserParam.robo && slot < 4 ? &MenuUserParam.robo->parts[slot] : nullptr;
    if (owner < 0 || owner >= 2 || !MenuUserParam.chara[owner]) return nullptr;
    auto &chara = *MenuUserParam.chara[owner];
    if (kind == MENU_MOVE_LIST_ACTIVE_ITEM && slot < 3) return &chara.active_item[slot];
    if (kind == MENU_MOVE_LIST_EQUIP && slot < 5) return &chara.equip[slot];
    return nullptr;
}

/**
 *
 * Number of inventory slots shown by the item board.
 *
 */
namespace inventory_browser {
dc2::ui::Rect Slot(int panel, int i);
dc2::ui::Rect SlotIcon(int panel, int i);
bool RowPosition(int *pos, int place, bool center);
}
static bool lowLevelSpectrum = false;
static s16 MenuItemBoardTotalNum = MainBagSlots;

/**
 *
 * Weapon-list entry used by the preview environment.
 *
 */
static s16 MenuWeaponEnvSetListNo = -1;

/**
 *
 * Inventory slot of the item being spectrumised.
 *
 */
int trans_spectol_pos = -1;

/**
 *
 * Alpha of the spectrumisation item icon.
 *
 */
static int trans_spectol_rgb = 128;

/**
 *
 * Position oscillation amplitude of the spectrumisation frame.
 *
 */
static float SpectolFramePosValue = 1.39999998f;

/**
 *
 * Character attachment category selected by the preview camera.
 *
 */
static s8 menu_camera_reference_id = -1;

/**
 *
 * Equipment attachment selected by the preview camera.
 *
 */
static s8 menu_camera_reference_no = -1;

/**
 *
 * Initial preview page for each player-character selection.
 *
 */
static s8 menuitem_initviewtbl[4] = {MENU_ITEM_VIEW_MAX, MENU_ITEM_VIEW_MONICA, MENU_ITEM_VIEW_ROBO, MENU_ITEM_VIEW_MONSTER};

/**
 *
 * Initial cursor layout for each player-character selection.
 *
 */
static s8 menuitem_initmenumode[4] = {ITEM_MENU_PANEL_CHARA, ITEM_MENU_PANEL_CHARA, ITEM_MENU_PANEL_RIDEPOD, ITEM_MENU_PANEL_MONSTER};

/**
 *
 * Form displaying inventory overflow items.
 *
 */
static char *OverFlowFormName = "overitem";

/**
 *
 * Non-zero when debug model adjustments are enabled.
 *
 */
static s8 MenuDebugModel_AdjustFlag = 1;

/**
 *
 * Preview page associated with each cursor character command.
 *
 */
static s8 SameviewmodeTable_8406[4] = {MENU_ITEM_VIEW_MAX, MENU_ITEM_VIEW_MONICA, MENU_ITEM_VIEW_ROBO, MENU_ITEM_VIEW_MONSTER};

/**
 *
 * Advances and draws the active message windows in the trash menu.
 *
 */
void DrawTrushMenuMessage() {
    int i = {};
    mgTexManager.ReloadTexture(MenuArg.mes_tex_block, (sceVif1Packet *) nullptr);

    for (i = 0; i < 4; i++) {
        if (TrushMesCls[i]) {
            TrushMesCls[i]->StepMsg();
            TrushMesCls[i]->DrawMsg();
        }
    }
}

CBaseMenuClass::CBaseMenuClass() : swap_info{} {
    int i = {};

    opened = false;
    mode = MENU_ASK_MODE_OPEN;
    step = 0;
    message_type = 0;
    script = nullptr;
    script_size = 0;
    fade_alpha = 0x80;
    key_arg_no = 0;

    for (i = 0; i < 16; i++) {
        tex_block[i] = -1;
    }

    cmd_arg_pos = -1;
    unk_F8 = 0;
    step = 0;
    SetAskParam(nullptr);
    make_item_no = 0;
    make_num = 0;
    make_space_no = 0;
    make_cursor = 0;
    make_num_max = 0;
}

void CBaseMenuClass::SetTexBlock(int *block) {
    int i = {};

    for (i = 0; i < 16; i++) {
        tex_block[i] = block[i];

        if (tex_block[i] <= 0) {
            tex_block[i] = -1;
            break;
        }
    }

    DeleteTexBlock();
}

void CBaseMenuClass::DeleteTexBlock() {
    MenuDeleteTextureBlock(tex_block);
}

int CBaseMenuClass::MenuItemCommnadSelectPrepare(CGameDataUsed *item, int place, int chara) {

    if (item == nullptr) {
        return false;
    }

    if (item->used_type > 0) {
        cmd_arg_pos = place;
        MENU_ASKMODE_PARA param;
        return (GetItemCommandMsg(item, &param, cmd_arg_pos, chara) <= 0) ^ 1;
    }

    return false;
}

int CBaseMenuClass::MenuItemMoveItemCommand(CGameDataUsed *item, int place, int mes_no, CMenuPosDataForm *form, int chara) {
    if (MenuCommonInfo->have_item.item_no > 0) {
        MenuSePlay(SYSTEM_SE_CANCEL);
        return false;
    }

    if (MenuItemCommnadSelectPrepare(item, place, chara)) {
        MenuItemCmdRet.result = 0;
        MenuItemCmdRet.se_no = -1;
        MenuItemCmdRet.menu_cmd = -2;
        MenuItemCmdRet.item2 = nullptr;
        MenuItemCmdRet.item = nullptr;
        MenuItemCmdRet.num = 0;
        MenuItemCmdRet.detail = 0;
        mode = MENU_ASK_MODE_ITEM_COMMAND;
        step = 0;
        MENU_ASKMODE_PARA param;
        param.cmd_num = GetItemCommandMsg(item, &param, place, chara);
        MenuItemCmdArgPos = place;
        param.mes_no = mes_no;
        param.form = form;
        param.arg0 = chara;
        param.item = item;
        SetAskParam(&param);
        CDC2Mes *message = MenuDCMsg[param.mes_no];
        message->MsgPreset(6);
        message->SetMsgItemNo(param.cmd_msg, 20);
        message->MakeMsg(param.cmd_num);
        const bool native = inventory_browser::CommandsActive(*this);
        if (native) {
            inventory_browser::SetCommandIndex(*this, 0);
            message->StepMsg();
        } else {
            message->SetMsgCursor(0);
        }
        message->rows = param.cmd_num;

        for (int i = 0; i < param.cmd_num; i++) {
            if (param.cmd_color[i] == 0x80202020) {
                if (i >= 0 && i < MES_LINE_MAX) {
                    message->line_shade[i] = MES_SHADE_FAINT;
                }
            } else if (i >= 0 && i < MES_LINE_MAX) {
                message->line_shade[i] = MES_SHADE_AUTO;
            }
        }

        param.form->draw_flag = !native;

        if (MenuCommonInfo->cursor_form != nullptr) {
            MenuCommonInfo->cursor_form->draw_flag = false;
        }

        MenuSePlay(SYSTEM_SE_WINDOW);
        return true;
    }

    MenuSePlay(SYSTEM_SE_CANCEL);
    return false;
}

/**
 *
 * Returns its argument unchanged.
 *
 */
template <typename T>
static inline T Ident(T v) { return v; }

void CBaseMenuClass::SetItemCmdMsgPos(int *item_pos) {
    /**
     *
     * Message box horizontal offset for each equipment cursor.
     *
     */
    static s8 tartbl[2] = {16, 0};

    /**
     *
     * Message pointer horizontal position for each equipment cursor.
     *
     */
    static s8 wakutbl[2] = {16, 30};

    int pos[2] = {item_pos[0] + 4, item_pos[1] + 0x2A};
    int cmd_num = ask_para.cmd_num;
    int width = 0;
    int lines = 0;
    MenuItemCommandDir = 1;
    CDC2Mes *message = MenuDCMsg[ask_para.mes_no];

    if (message == nullptr) {
        return;
    }

    for (int i = 0; i < cmd_num; i++, lines++) {
        if (message->item_mes[i] < 0) {
            break;
        }

        int line_width = message->GetMesWidth_system(message->item_mes[i]);

        if (width < line_width) {
            width = line_width;
        }
    }

    int               height = message->font_h * lines;
    CMenuPosDataForm *form = ask_para.form;
    CGameDataUsed    *item = ask_para.item;
    int               fishing_rod = false;

    if (mode == MENU_ASK_MODE_ITEM_COMMAND) {
        if (item == nullptr || form == nullptr) {
            return;
        }

        if (item->item_no == ITEM_ID_GIFT_CAPSULE) {
            fishing_rod = true;
        }
    }

    switch (MenuItemCmdArgPos) {
        case MENU_SWAP_TYPE_ACTIVE_ITEM:
            if (fishing_rod) {
                pos[0] += 0x3E;
                pos[1] -= 0x1E;
                message->point_x = -0x28;
                message->point_y = 0x12;
            } else {
                message->point_x = 0x1A;
                pos[1] += 0x1E;
            }

            break;
        case MENU_SWAP_TYPE_EQUIP:
        case MENU_SWAP_TYPE_ROBO_PART:
            pos[1] = item_pos[1] - height - 0x14;
            {
                int cursor = MenuCommonInfo->cursor;
                message->point_x = wakutbl[cursor];
                pos[0] += tartbl[cursor];
            }
            message->point_y = height * 2;
            break;
        case MENU_SWAP_TYPE_ITEM_BOARD:
        case MENU_SWAP_TYPE_INVENT_ITEM:
        case MENU_SWAP_TYPE_UNK_9:
            if (fishing_rod) {
                pos[1] -= 0x1E;
                message->point_y = 0x14;

                if (mgScreenWidth - 0x96 < pos[0]) {
                    pos[0] -= width + 0x2E;
                    message->point_x = width + 0x28;
                } else {
                    pos[0] += 0x32;
                    message->point_x = -0x1E;
                }
            } else {
                int *pos_y = &pos[1];
                pos[0] -= 0x12;
                *pos_y += 0x1C;

                if (*pos_y + height > 0x132) {
                    *pos_y = *pos_y - height - 0x5E;
                    message->point_y = height * 3;
                }

                if (*pos_y < 0x14) {
                    while (item_pos[0] < pos[0] + width + 0x1A) {
                        pos[0] -= 2;
                    }

                    while (*pos_y + height < item_pos[1] + 0x32) {
                        *pos_y += 2;
                    }

                    message->point_x = width + 0x1E;
                    message->point_y = height - 0xE;

                    while (*pos_y < 0x14) {
                        (*pos_y)++;
                        message->point_y--;
                    }

                    MenuItemCommandDir = 2;
                }

                if (pos[0] + width > 0x1E4) {
                    pos[0] = 0x1D0 - width;
                    message->point_x = item_pos[0] + 0x1A - pos[0];
                }
            }

            break;
        case MENU_SWAP_TYPE_VIEW_WEAPON:
            message->point_x = 0x14;
            message->point_y = 0x3C;
            pos[0] += 0x3C;
            pos[1] -= 0x78;
            break;
        case 5:
        case 6:
            pos[0] += 0x4A;
            pos[1] -= 0x40;
            message->point_x = -0x28;
            message->point_y = 0x32;

            while (pos[0] + width >= 0x1D7) {
                pos[0] -= width + 0x6A;
                message->point_x += width + 0x6C;
            }

            break;
        case 8:
            break;
        case MENU_SWAP_TYPE_ACTIVE_ESA:
            pos[1] -= height + 0x40;
            message->point_x = 0x1A;
            message->point_y = height * 2;
            break;
    }

    if (form != nullptr) {
        form->x = pos[0];
        form->y = pos[1];
    }
}

/**
 *
 * Changes the selected item quantity within the available or supplied limit.
 *
 */
int MenuHowMuchNumSelect(int key, CGameDataUsed *item, int limit) {
    short step = 0;
    int   max_num = {};
    int   before = {};
    int   changed = {};

    if (key & MENU_SELECT_KEY_UP) {
        step += 1;
    } else if (key & MENU_SELECT_KEY_DOWN) {
        step -= 1;
    }

    if ((key & MENU_SELECT_KEY_L1) || (key & MENU_SELECT_KEY_L2)) {
        step -= 5;
    } else if ((key & MENU_SELECT_KEY_R1) || (key & MENU_SELECT_KEY_R2)) {
        step += 5;
    }

    max_num = 1;

    if (item != nullptr) {
        max_num = item->GetNum();
    }

    if (limit > 0) {
        max_num = limit;
    }

    before = MenuHowHaveMuchNum;
    MenuHowHaveMuchNum += step;

    if (MenuHowHaveMuchNum <= 0) {
        MenuHowHaveMuchNum = 1;
    }

    if (max_num < MenuHowHaveMuchNum) {
        MenuHowHaveMuchNum = max_num;
    }

    changed = false;

    if (before != MenuHowHaveMuchNum) {
        MenuSePlay(SYSTEM_SE_NUMBER);
        MenuCommonInfo->down_arrow_cnt = 0;
        MenuCommonInfo->up_arrow_cnt = 0;

        if (0 < step) {
            MenuCommonInfo->up_arrow_cnt = 8;
        } else {
            MenuCommonInfo->down_arrow_cnt = 8;
        }

        changed = true;
    }

    dc2::text::SetMenuValue(*MenuCommonInfo->how_much_form, "num", MenuHowHaveMuchNum, dc2::text::MenuValueStyle::Quantity);
    return changed;
}

void CBaseMenuClass::MenuItemAskMode_HowMuch(int select_key, int push_button) {
    int ask_mode = {};
    int end = {};
    MenuHowMuchNumSelect(select_key, ask_para.item, -1);
    ask_mode = mode;
    end = false;

    switch (push_button) {
        case MENU_PUSH_BUTTON_TRIANGLE:
        case MENU_PUSH_BUTTON_DECIDE:
        case MENU_PUSH_BUTTON_SQUARE:
            switch (ask_mode) {
                case MENU_ASK_MODE_HOW_MUCH:
                    MenuCommonInfo->MenuSwapItem(ask_para.item, &swap_info, MenuHowHaveMuchNum, true);
                    MenuSePlay(SYSTEM_SE_ITEM_MOVE);
                    break;
            }

            end = true;
            MenuHowHaveMuchNum = 1;
            break;
        case MENU_PUSH_BUTTON_CANCEL:
            MenuSePlay(SYSTEM_SE_CANCEL);
            end = true;
            break;
    }

    if (end) {
        mode = MENU_ASK_MODE_NONE;
        MenuCommonInfo->how_much_form->draw_flag = false;
        MenuCommonInfo->MenuPosPlay();
    }

    dc2::text::SetMenuValue(*MenuCommonInfo->how_much_form, "num", MenuHowHaveMuchNum, dc2::text::MenuValueStyle::Quantity);
}

/**
 *
 * Returns a melee weapon of Max's in the inventory, other than the item and not a fishing rod, or null.
 *
 */
CGameDataUsed *CheckTrushWeapon(CGameDataUsed *item) {
    CGameDataUsed *slot = GetUserDataMan()->GetUsedDataPtr(0);
    int            bag_max = GetNowBagMax(ITEM_BOARD_ALL);
    int            i = {};

    for (i = 0; i < bag_max; i++, slot++) {
        if (slot != item && slot->item_type == ITEM_DATA_MAX_MELEE && !slot->IsFishingRod()) {
            return slot;
        }
    }

    return nullptr;
}

int CBaseMenuClass::CheckSpectolFusion(CGameDataUsed *item, int panel, CMenuPosDataForm *form) {
    CDC2Mes       *message = {};
    int            held_type = {};
    CGameDataUsed *held = &MenuCommonInfo->have_item;
    held_type = GetItemDataType(MenuCommonInfo->have_item.item_no);
    GetItemDataType(item->item_no);
    int kind = item->used_type;

    if (kind == USED_ITEM_TYPE_NONE) {
        return 0;
    }

    if (held_type == ITEM_DATA_SPECTOL) {
        mode = MENU_ASK_MODE_FUSION;
        form->draw_flag = true;
        message = MenuDCMsg[panel];
        MENU_ASKMODE_PARA param;
        param.mes_no = panel;
        int abs_pos = 5;
        param.form = form;

        if (kind == USED_ITEM_TYPE_WEAPON && !item->IsFishingRod()) {
            if (item->RemainFusion() >= held->data.attach.spectol_value) {
                SetSpectolInfo(item, held);
                param.item = held;
                param.item2 = item;
                CGameDataUsed before;
                CGameDataUsed after;
                before.CopyGameData(item);
                after.CopyGameData(held);
                SepectolFusionBeforeAfterCheck.Init();
                SepectolFusionBeforeAfterCheck.CopyGameData(item);
                int raised = AfterSpectolFusion(&SepectolFusionBeforeAfterCheck, held);
                message->MsgPreset(0xB);

                if (0 < raised) {
                    message->MakeMsg(0xAC);
                } else if (save_spectol_fusion_spstatus == 0) {
                    message->MakeMsg(0xC0);
                } else {
                    message->MakeMsg(0xCE);
                }

                abs_pos = 0x12;
                message->SetMsgCursor(1);
                MenuFormUpdataAttachInfo(MenuSpectolSatusCheckForm, &SepectolFusionBeforeAfterCheck,
                                         0, 1, save_spectol_fusion_param);
            } else {
                message->MsgPreset(0xA);
                message->MakeMsg(0xBA);
                step = 3;
            }
        } else {
            message->MsgPreset(0xA);
            message->MakeMsg(0xBB);
            step = 3;
        }

        char *names[1] = {nullptr};
        names[0] = item->GetName(ITEM_NAME_TYPE_LEVEL);
        message->SetMsgItemNo(names, 1);
        SetAskParam(&param);
        message->SetAbsPos(abs_pos);
        return 1;
    }

    return 0;
}

/**
 *
 * Updates the spectol breakdown message and resulting attachment preview.
 *
 */
void UpdataInfoSpectolBreakItem(CDC2Mes *mes, CGameDataUsed *item, int count) {
    int volume[4] = {0, 0, 0, 0};
    volume[0] = count;
    volume[1] = SpectolBreakSpPoint * count;
    mes->SetMsgVolumeNo(volume, 2);
    mes->fade_speed = 1.0f;
    CGameDataUsed result;
    item->ToSpectolTrans(&result, count);
    MenuFormUpdataAttachInfo(MenuSpectolSatusCheckForm, &result, item->item_no, 1, nullptr);

    if (MenuSpectolSatusCheckBGFadeForm) {
        MenuSpectolSatusCheckBGFadeForm->draw_flag = true;
    }
}

int CheckEquipFishRod(CGameDataUsed *item) {
    int result = 0;

    if (CheckFishingWeapon(item) == 1) {
        CGameDataUsed *weapon = CheckTrushWeapon(item);

        if (weapon) {
            SetFishingGamePreEquip(weapon);
            result = 2;
        } else {
            MenuSePlay(SYSTEM_SE_CANCEL);
            result = 1;
        }
    }

    return result;
}

int CBaseMenuClass::IsSpectolTrans(int select_key, int push_button) {
    CDC2Mes          *message = MenuDCMsg[ask_para.mes_no];
    CMenuPosDataForm *form = MenuMesForm[ask_para.mes_no];
    int               cancel = false;
    int               result = 0;

    switch (step) {
        case 0: {
            const int choice = inventory_browser::Answer(*this, ask_para.mes_no);
            switch (push_button) {
                case MENU_PUSH_BUTTON_DECIDE:
                case MENU_PUSH_BUTTON_TRIANGLE:
                    if (choice == 0) {
                        if (CheckEquipFishRod(ask_para.item) == 1) {
                            MenuSePlay(SYSTEM_SE_CANCEL);
                        } else {
                            trans_spectol_pos = ask_para.arg0;

                            if (SpectolBreakNum == ask_para.item->GetNum()) {
                                MenuSpectolTransPos = ask_para.arg0;
                            } else {
                                int pos = MenuUserDataManPtr->SearchSpaceUsedData();

                                if (pos < 0) {
                                    MenuSePlay(SYSTEM_SE_CANCEL);
                                    break;
                                }

                                MenuSpectolTransPos = pos;
                            }

                            trans_spectol_cnt = 0.0f;
                            trans_spectol_rgb = 0x80;
                            step = 1;
                            form->draw_flag = false;
                            MenuSePlay(SYSTEM_SE_DECIDE);

                            if (MenuCommonInfo->cursor_form != nullptr) {
                                MenuCommonInfo->cursor_form->draw_flag = false;
                            }

                            result = 2;
                        }

                        break;
                    }
                case MENU_PUSH_BUTTON_CANCEL:
                    cancel = true;
                    break;
            }

            break;
        }
        case 1: {
            CMenuEffect *effect = MenuEffect[0];
            int          effect_type = effect->type;

            if (effect->end) {
                if (effect_type == MENU_EFFECT_TYPE_SPECTOL_BREAK) {
                    TransSpectolDataSave(ask_para.item, SpectolBreakNum);
                    trans_spectol_pos = MenuSpectolTransPos;
                    ask_para.item2 = MenuUserDataManPtr->GetUsedDataPtr(trans_spectol_pos);
                }

                spegetflag = false;

                if (effect_type == MENU_EFFECT_TYPE_SPECTOL_GATHER) {
                    result = 3;
                    break;
                }
            }

            if (spegetflag == false && effect_type == MENU_EFFECT_TYPE_SPECTOL_GATHER) {
                MENU_EFFECT_INFO *info = &MenuEffect[0]->info[111];

                if (info->shrinking == 1.0f || !(info->ring_size < 29.0f)) {
                    SpectolTransBefore.ToSpectolTrans(ask_para.item2, -1);
                    spegetflag = true;
                }
            }

            if (MenuEffect[0]->run == 0) {
                CheckEnableHaveItemNum();
                MenuCommonInfo->FadeInMenuBGMVol(9);
                IsAskEnd(-1, form);
                trans_spectol_cnt = 0.0f;
                trans_spectol_pos = -1;

                if (spegetflag == false) {
                    SpectolTransBefore.ToSpectolTrans(ask_para.item2, -1);
                }

                spegetflag = false;
                result = 4;
            }

            break;
        }
        case 10: {
            if (MenuHowMuchNumSelect(select_key, ask_para.item, SpectolBreakNum_Limit)) {
                UpdataInfoSpectolBreakItem(message, ask_para.item, MenuHowHaveMuchNum);
            }

            if (push_button & MENU_PUSH_BUTTON_DECIDE) {
                SpectolBreakNum = MenuHowHaveMuchNum;

                if (MenuUserDataManPtr->SearchSpaceUsedData() < 0 && ask_para.item->GetNum() > MenuHowHaveMuchNum) {
                    MenuSePlay(SYSTEM_SE_CANCEL);
                } else {
                    MenuCommonInfo->how_much_form->draw_flag = false;
                    step = 0;

                    if (MenuCommonInfo->cursor_form != nullptr) {
                        MenuCommonInfo->cursor_form->draw_flag = false;
                    }

                    message->MsgPreset(0xB);
                    message->SetAbsPos(0x12);
                    char *name = ask_para.item->GetName(ITEM_NAME_TYPE_LEVEL);

                    if (name != nullptr) {
                        dc2::text::Copy(message->name[0], dc2::text::View(name));
                    }

                    message->MakeMsg(0xAE);
                    message->SetMsgCursor(1);
                    MenuSePlay(SYSTEM_SE_DECIDE);
                }
            } else if (push_button & MENU_PUSH_BUTTON_CANCEL) {
                cancel = true;
            }

            break;
        }
        default:
            return 1;
    }

    if (cancel) {
        MenuCommonInfo->how_much_form->draw_flag = false;
        form->draw_flag = false;

        if (MenuCommonInfo->cursor_form != nullptr) {
            MenuCommonInfo->cursor_form->draw_flag = true;
        }

        mode = MENU_ASK_MODE_NONE;
        step = 0;
        MenuSePlay(SYSTEM_SE_CANCEL);
        result = 1;
    }

    return result;
}

int CBaseMenuClass::IsSpectolFusion(int select_key, int push_button) {
    CDC2Mes          *message = {};
    CMenuPosDataForm *form = {};
    int               choice = {};

    /**
     *
     * Non-zero after the fusion sound begins.
     *
     */
    static s8 sndflag = false;

    message = MenuDCMsg[ask_para.mes_no];
    form = MenuMesForm[ask_para.mes_no];

    switch (step) {
        case 0:
            choice = inventory_browser::Answer(*this, ask_para.mes_no);

            switch (push_button) {
                case MENU_PUSH_BUTTON_DECIDE:
                case MENU_PUSH_BUTTON_TRIANGLE:
                case MENU_PUSH_BUTTON_SQUARE:
                    if (choice == 0) {
                        step = 1;
                        form->draw_flag = false;
                        MenuSePlay(SYSTEM_SE_DECIDE);

                        if (MenuCommonInfo->cursor_form != nullptr) {
                            MenuCommonInfo->cursor_form->draw_flag = false;
                        }

                        SpectolInfoStay.CopyGameData(SpectolInfo[1]);
                        MenuCommonInfo->InitHaveData();
                        InitSpectol();
                        sndflag = false;
                        return 2;
                    }
                case MENU_PUSH_BUTTON_CANCEL:
                    form->draw_flag = false;

                    if (MenuCommonInfo->cursor_form != nullptr) {
                        MenuCommonInfo->cursor_form->draw_flag = true;
                    }

                    mode = MENU_ASK_MODE_NONE;
                    step = 0;
                    itemmenu_chr_rotflag = true;
                    MenuSePlay(SYSTEM_SE_CANCEL);
                    return 1;
            }

            break;
        case 1: {
            if (!sndflag && ReadBGSync() == 0) {
                sndflag = true;
                dc2::io::FileRead file = dc2::io::FindBackgroundRead(0);

                if (static_cast<bool>(file)) {
                    MenuSePlay(0, reinterpret_cast<u_int *>(file.Bytes().data()), &MenuSoundBuffer);
                }
            }

            if (MenuEffect[0]->run == 0) {
                MenuEffect[0]->run = 0;
                MenuEffect[1]->run = 0;
                // AfterSpectolFusion is also called on a preview copy. Count only this commit.
                const int before = SpectolInfo[0]->data.weapon.fusion_point;
                int raised = AfterSpectolFusion(SpectolInfo[0], &SpectolInfoStay);
                const int spent = before - SpectolInfo[0]->data.weapon.fusion_point;
                if (spent > 0) dc2::events::Publish({.kind = dc2::events::Kind::FusionSpent, .amount = static_cast<double>(spent), .item = SpectolInfo[0]->item_no});
                message->MsgPreset(10);
                message->SetAbsPos(0x12);
                char *names[2] = {nullptr, nullptr};
                names[0] = SpectolInfo[0]->GetName(ITEM_NAME_TYPE_LEVEL);
                message->SetMsgItemNo(names, 1);

                if (0 < raised) {
                    message->MakeMsg(0xAD);
                } else {
                    message->MakeMsg(0xCA);

                    if (save_spectol_fusion_spstatus == 1) {
                        message->MakeMsg(0xCB);
                    }
                }

                form->draw_flag = true;
                step += 1;
                itemmenu_chr_rotflag = true;
                trans_spectol_pos = -1;
                MenuCommonInfo->FadeInMenuBGMVol(9);
                return 3;
            }

            break;
        }
        case 2:
        case 3:
            if (push_button != 0) {
                IsAskEnd(SYSTEM_SE_DECIDE, form);
                itemmenu_chr_rotflag = true;
                return 1;
            }

            break;
        case 4:
            break;
    }

    return 0;
}

int IsDispTrushCommand(CGameDataUsed *item) {
    int show = true;

    if (item->item_type == ITEM_DATA_MAX_MELEE) {
        CUserDataManager *user_data = GetUserDataMan();
        CGameDataUsed    *slot = user_data->GetUsedDataPtr(0);
        int               weapon_count = 0;
        int               bag_max = GetNowBagMax(ITEM_BOARD_ALL);
        int               i = {};

        for (i = 0; i < bag_max; i++, slot++) {
            if (slot->item_type == ITEM_DATA_MAX_MELEE && !slot->IsFishingRod()) {
                weapon_count++;
            }
        }

        if (weapon_count < 2 && user_data->chara_data[USER_CHARA_MAX].equip[CHARA_EQUIP_MELEE].IsFishingRod()) {
            show = false;
        }
    }

    return show;
}

int CBaseMenuClass::IsTrush(int select_key, int push_button) {
    CMenuPosDataForm *form = MenuMesForm[ask_para.mes_no];
    CDC2Mes          *message = MenuDCMsg[ask_para.mes_no];

    if (step == 0) {


        const int choice = inventory_browser::Answer(*this, ask_para.mes_no);
        switch (push_button) {
            case MENU_PUSH_BUTTON_DECIDE:
                if (choice == 0) {
                    if (CheckEquipFishRod(ask_para.item) == 1) {
                        MenuSePlay(SYSTEM_SE_CANCEL);
                        break;
                    }

                    form->draw_flag = false;

                    if (MenuCommonInfo->cursor_form != nullptr) {
                        MenuCommonInfo->cursor_form->draw_flag = true;
                    }

                    MenuCommonInfo->InitHaveData();
                    ask_para.item->DeleteNum(MenuTrushNum);
                    MenuSePlay(SYSTEM_SE_ITEM_DISCARD);
                    CheckEnableHaveItemNum();
                    step += 1;
                    return 2;
                }
            case MENU_PUSH_BUTTON_CANCEL:
                IsAskEnd(SYSTEM_SE_CANCEL, form);
                return 0;
        }
    } else if (step == 1) {
        IsAskEnd(-1, form);
        return 0;
    } else if (step == 3) {
        MenuHowMuchNumSelect(select_key, ask_para.item, -1);

        switch (push_button) {
            case MENU_PUSH_BUTTON_DECIDE:
                MenuTrushNum = MenuHowHaveMuchNum;
                step = 0;
                MenuCommonInfo->how_much_form->draw_flag = false;
                form->draw_flag = true;
                message->MakeMsg(0xB0);
                message->values[0] = MenuHowHaveMuchNum;
                message->value_width[0] = 0;
                message->SetMsgCursor(1);
                MenuSePlay(SYSTEM_SE_DECIDE);
                break;
            case MENU_PUSH_BUTTON_CANCEL:
                MenuCommonInfo->how_much_form->draw_flag = false;
                IsAskEnd(SYSTEM_SE_CANCEL, form);
                return 0;
        }
    }

    return 0;
}

int CBaseMenuClass::IsItemUseNum(int mes_no, int select_key, int push_button, CGameDataUsed *item,
                                 CItemUseTarget *target) {
    if (step == 0) {
        MenuItemUse.UseItem(item, target);

        if (item->GetNum() <= 0) {
            MenuCommonInfo->SetHaveItemInfo(0, 1);
        } else {
            MenuCommonInfo->SetHaveItemInfo(1, 1);
        }

        step += 1;
        step = 0;
        mode = MENU_ASK_MODE_NONE;
    } else {
        step = 0;
        mode = MENU_ASK_MODE_NONE;
    }

    return 0;
}

int CBaseMenuClass::SelectInGiftBox(int select_key, int push_button) {
    int            before = {};
    CGameDataUsed *gift_box = {};
    int            item_no = {};
    CGameDataUsed *slot = {};
    before = NowGiftBoxSelect;

    if (select_key & MENU_SELECT_KEY_RIGHT) {
        NowGiftBoxSelect += 1;
    }

    if (select_key & MENU_SELECT_KEY_LEFT) {
        NowGiftBoxSelect -= 1;
    }

    if (NowGiftBoxSelect < 0) {
        NowGiftBoxSelect = 0;
    }

    if (NowGiftBoxSelect >= 3) {
        NowGiftBoxSelect = 2;
    }

    if (before != NowGiftBoxSelect) {
        MenuSePlay(SYSTEM_SE_CURSOR);
    }

    gift_box = ask_para.item;

    switch (push_button) {
        case MENU_PUSH_BUTTON_TRIANGLE:
        case MENU_PUSH_BUTTON_SQUARE:
        case MENU_PUSH_BUTTON_DECIDE:
            item_no = gift_box->GetGiftBoxItemNo(NowGiftBoxSelect);

            if (0 < item_no) {
                slot = MenuUserDataManPtr->SearchSpaceUsedDataPtr(item_no);

                if (slot != nullptr) {
                    MenuUserDataManPtr->CopyGameData(slot, item_no);
                    gift_box->SetGiftBoxItem(0, NowGiftBoxSelect);
                    MenuSePlay(SYSTEM_SE_DECIDE);
                } else {
                    slot = MenuUserDataManPtr->SearchSpaceUsedDataPtr();

                    if (slot != nullptr) {
                        MenuUserDataManPtr->CopyGameData(slot, item_no);
                        gift_box->SetGiftBoxItem(0, NowGiftBoxSelect);
                        MenuSePlay(SYSTEM_SE_DECIDE);
                    } else {
                        MenuSePlay(SYSTEM_SE_CANCEL);
                    }
                }
            } else {
                MenuSePlay(SYSTEM_SE_CANCEL);
            }

            break;
        case MENU_PUSH_BUTTON_CANCEL:
            NowGiftBoxSelect = 1;
            SetAskParam(nullptr);
            mode = MENU_ASK_MODE_NONE;
            GiftBoxViewFlag = false;
            MenuSePlay(SYSTEM_SE_CANCEL);
            break;
    }

    return 0;
}

/**
 *
 * Positions the quantity selection board around the current menu cursor.
 *
 */
void SetConditionHowMuchBoard() {
    CMenuPosDataForm *board = MenuCommonInfo->how_much_form;
    int               cursor_pos[2];

    if (board) {
        board->draw_flag = true;
        MenuCommonInfo->down_arrow_cnt = 0;
        MenuCommonInfo->up_arrow_cnt = 0;
        MenuCommonInfo->GetCursorPos(cursor_pos);
        board->parts[0].y = -8.0f;
        board->parts[1].y = 2.0f;
        board->parts[2].y = 32.0f;
        board->parts[3].y = 10.0f;

        if (cursor_pos[1] > 0x140) {
            board->parts[0].y = -98.0f;
            board->parts[1].y = -88.0f;
            board->parts[2].y = -58.0f;
            board->parts[3].y = -80.0f;
        }
    }
}

void CBaseMenuClass::SetAskHowMuchItemNum(MENU_SWAPITEM_INFO *info, CGameDataUsed *item) {
    mode = MENU_ASK_MODE_HOW_MUCH;
    SetConditionHowMuchBoard();

    if (item != nullptr) {
        if (info != nullptr) {
            MenuHowHaveMuchNum = item->GetNum();
        }
    }

    MENU_ASKMODE_PARA param;
    param.item = item;
    SetAskParam(&param);
    MenuCommonInfo->MenuPosStop();

    if (info != nullptr) {
        swap_info.flag = info->flag;
        swap_info.type = info->type;
        swap_info.no = info->no;
        swap_info.chara = info->chara;
    }
}

void CBaseMenuClass::SetAskParam(MENU_ASKMODE_PARA *param) {
    if (param == nullptr) {
        ask_para.Initialize();
        return;
    }

    ask_para.unk_0 = param->unk_0;
    ask_para.mes_no = param->mes_no;
    ask_para.cmd_num = param->cmd_num;

    for (std::size_t i = 0; i < std::size(ask_para.cmd_msg); ++i) {
        ask_para.cmd_msg[i] = param->cmd_msg[i];
        ask_para.cmd_color[i] = param->cmd_color[i];
        ask_para.cmd_shade[i] = param->cmd_shade[i];
        ask_para.cmd_mark[i] = param->cmd_mark[i];
    }

    ask_para.unk_74 = param->unk_74;
    ask_para.form = param->form;
    ask_para.ask_mode = param->ask_mode;
    ask_para.arg0 = param->arg0;
    ask_para.item = param->item;
    ask_para.arg1 = param->arg1;
    ask_para.item2 = param->item2;
    ask_para.unk_6C = param->unk_6C;
    ask_para.unk_84 = param->unk_84;
    ask_para.unk_6E = param->unk_6E;
    ask_para.unk_88 = param->unk_88;
}

void CBaseMenuClass::ExeScript(char *script) {
    if (script != nullptr) {
        dc2::menu::AnalyzeCommands(this->script, script_size, script);
    }
}

int CBaseMenuClass::ExtendCommand(int select_key, int push_button) {
    int                result = 0;
    CBaseMenuClass    *menu = this;
    short              ask_mode = mode;
    MENU_ASKMODE_PARA *param = &menu->ask_para;

    if (ask_mode == MENU_ASK_MODE_ITEM_COMMAND) {
        result = MenuItemCommandSelect(select_key, push_button);
        menu->ItemCmdAfter(result, &MenuItemCmdRet);
    } else if (ask_mode == MENU_ASK_MODE_SPECTOL) {
        result = IsSpectolTrans(select_key, push_button);
    } else if (ask_mode == MENU_ASK_MODE_HOW_MUCH) {
        MenuItemAskMode_HowMuch(select_key, push_button);
    } else if (ask_mode == MENU_ASK_MODE_FUSION) {
        result = IsSpectolFusion(select_key, push_button);
    } else if (ask_mode == MENU_ASK_MODE_TRUSH) {
        result = IsTrush(select_key, push_button);
    } else if (ask_mode == MENU_ASK_MODE_ITEM_USE_NUM) {
        result = IsItemUseNum(param->mes_no, select_key, push_button, &MenuCommonInfo->have_item,
                              &MenuItemUseTarget);
    } else if (ask_mode == MENU_ASK_MODE_GIFT_BOX) {
        result = SelectInGiftBox(select_key, push_button);
    } else if (ask_mode == MENU_ASK_MODE_CREATE) {
        result = menu->IsCreateObject(select_key, push_button);
    } else if (ask_mode == MENU_ASK_MODE_MAKE) {
        result = menu->IsMakeObject(select_key, push_button);
    } else if (ask_mode == MENU_ASK_MODE_EXTEND) {
        result = menu->IsAskExtend(select_key, push_button);
    }

    return result;
}

int CBaseMenuClass::SelectMakeObject(int select_key) {
    int old_cursor = make_cursor;
    int direction = {};

    if (select_key & MENU_SELECT_KEY_DOWN) {
        make_cursor = 1;
    }

    if (select_key & MENU_SELECT_KEY_UP) {
        make_cursor = 0;
    }

    if (old_cursor != make_cursor) {
        MenuSePlay(SYSTEM_SE_CURSOR);
    }

    direction = 0;

    if (make_cursor == 0) {
        int old_num = make_num;
        int delta = 0;

        if (select_key & MENU_SELECT_KEY_RIGHT) {
            delta += 1;
        }

        if (select_key & MENU_SELECT_KEY_LEFT) {
            delta -= 1;
        }

        if (select_key & MENU_SELECT_KEY_R1) {
            delta += 5;
        }

        if (select_key & MENU_SELECT_KEY_L1) {
            delta -= 5;
        }

        if (delta < 0) {
            direction = -1;
        }

        if (0 < delta) {
            direction = 1;
        }

        make_num += delta;

        if (make_num <= 0) {
            make_num = 1;
        }

        if (make_num_max <= make_num) {
            make_num = make_num_max;
        }

        if (old_num != make_num) {
            MenuSePlay(SYSTEM_SE_NUMBER);
        }
    }

    return direction;
}

void CBaseMenuClass::IsAskEnd(int se_no, CMenuPosDataForm *form) {
    if (form) {
        form->draw_flag = false;
    }

    MenuCommonInfo->key_enable = true;

    if (MenuCommonInfo->cursor_form) {
        MenuCommonInfo->cursor_form->draw_flag = true;
    }

    mode = MENU_ASK_MODE_NONE;
    step = 0;
    MenuSePlay(se_no);
}

void CBaseMenuClass::FadeInMenu(int frames, float unused) {
    MenuMainScene->fade.FadeIn(frames);
    MenuMainScene->fade.FadeStep();
}

void CBaseMenuClass::FadeOutMenu(int frames, float unused) {
    MenuMainScene->fade.FadeOut(frames, 0.0f, 0.0f, 0.0f);
    MenuMainScene->fade.FadeStep();
}

int CBaseMenuClass::FadeCheckMenu() {
    return MenuMainScene->fade.FadeCheck();
}

void SetPreCmdTrush(CBaseMenuClass *menu, int panel, CGameDataUsed *item, CMenuPosDataForm *form) {
    menu->mode = MENU_ASK_MODE_TRUSH;
    MENU_ASKMODE_PARA param;
    param.mes_no = panel;
    param.form = form;
    param.item = item;
    menu->SetAskParam(&param);
    CDC2Mes *message = MenuDCMsg[panel];
    menu->step = 3;
    message->MsgPreset(0xB);
    message->SetAbsPos(5);
    char *name = item->GetName(ITEM_NAME_TYPE_LEVEL);

    if (name != nullptr) {
        dc2::text::Copy(message->name[0], dc2::text::View(name));
    }

    MenuTrushNum = item->GetNum();

    if (MenuTrushNum == 1) {
        menu->step = 0;
        message->MakeMsg(0xB6);
        message->values[0] = 1;
        message->value_width[0] = 0;
        message->SetMsgCursor(1);
        form->draw_flag = true;

        if (MenuCommonInfo->cursor_form != nullptr) {
            MenuCommonInfo->cursor_form->draw_flag = false;
        }
    } else {
        MenuHowHaveMuchNum = MenuTrushNum;
        SetConditionHowMuchBoard();
    }
}

void SetPreCmdSpectolBreak(CBaseMenuClass *menu, int panel, CMenuPosDataForm *form,
                           CGameDataUsed *item, CGameDataUsed *target) {
    menu->mode = MENU_ASK_MODE_SPECTOL;
    menu->step = 0;
    MENU_ASKMODE_PARA param;
    param.mes_no = panel;
    param.form = form;
    param.arg0 = GetSameAdrressUserData(item, 0);
    param.item2 = target;
    param.item = item;
    param.arg1 = GetSameAdrressUserData(target, 0);
    menu->SetAskParam(&param);
    SpectolBreakNum = 1;
    SpectolBreakNum_Limit = item->GetNum();

    if (SpectolBreakNum_Limit > 100) {
        SpectolBreakNum_Limit = 100;
    }

    if (item->item_type == 0x13) {
        SpectolBreakNum_Limit = 1;
    }
}

void SetPreCmdGiftBoxSelect(CBaseMenuClass *menu, CGameDataUsed *item) {
    menu->mode = MENU_ASK_MODE_GIFT_BOX;
    menu->step = 0;
    GiftBoxViewFlag = true;
    MENU_ASKMODE_PARA param;
    param.item = item;
    menu->SetAskParam(&param);
}

int CheckFishCondition() {
    CScene          *scene = {};
    DNG_BATTLE_AREA *battle_scene = {};
    int              map_no = {};
    int              enabled = {};
    int              result = {};

    scene = GetMainScene();
    battle_scene = menu_GetBattleAreaScene();
    map_no = scene->now_map_no;
    enabled = true;

    if (map_no == 0x7D) {
        enabled = false;
    }

    if ((map_no == 0x63) || (map_no == 0x5F)) {
        enabled = false;
    }

    result = enabled;

    if (GetMenuLoopType() == MENU_LOOP_DUNGEON) {
        if (battle_scene->battle_clear == 0) {
            enabled = false;
        }

        result = enabled;
    }

    return result;
}

void CMENU_USERPARAM::Initialize() {
    chara[1] = nullptr;
    chara[0] = nullptr;
    robo = nullptr;
    monster = nullptr;
    used_data = nullptr;
    monster1 = nullptr;
}

void CMENU_USERPARAM::AttachInfo() {
    Initialize();
    chara[0] = MenuUserDataManPtr->GetCharaDataPtr(USER_CHARA_MAX);
    chara[1] = MenuUserDataManPtr->GetCharaDataPtr(USER_CHARA_MONICA);
    robo = &MenuUserDataManPtr->robo_data;
    used_data = MenuUserDataManPtr->GetUsedDataPtr(0);
    monster1 = MenuUserDataManPtr->GetMonsterBajjiDataPtr(1);
    monster = MenuUserDataManPtr->GetMonsterBajjiDataPtrMosId(MenuUserDataManPtr->monster_id);
}

void MENU_ASKMODE_PARA::Initialize() {
    *this = MENU_ASKMODE_PARA{};
}

MENU_ASKMODE_PARA::MENU_ASKMODE_PARA() = default;

void MENU_SWAPITEM_INFO::Set(int type, int no, int chara, int flag) {
    this->type = type;
    this->no = no;
    this->chara = chara;
    this->flag = flag;
}

int IsEnableChangeRoboParts(CGameDataUsed *part) {
    int enabled = false;

    if (part->used_type == USED_ITEM_TYPE_ROBO_PART) {
        int            capacity = 0;
        int            used = {};
        int            slot = {};
        int            type = {};
        CDataRoboPart *part_data = {};
        used = CheckNowRoboUseCapacity(MenuUserParam.robo, &capacity);
        type = part->item_type;
        part_data = GameItemDataManage.GetRoboData(part->item_no);
        slot = 0;

        for (; slot < 4; slot++) {
            if (type == MenuUserParam.robo->parts[slot].item_type) {
                CDataRoboPart *equipped_data =
                    GameItemDataManage.GetRoboData(MenuUserParam.robo->parts[slot].item_no);

                if (equipped_data != nullptr) {
                    used -= equipped_data->use_capacity;
                }
            }
        }

        MenuItemCommand_RoboPackBreakFlag = 1;

        if (capacity - used >= part_data->use_capacity) {
            enabled = true;
            MenuItemCommand_RoboPackBreakFlag = 0;
        }

        if (part->item_type == ITEM_DATA_ROBO_ENERGY_PACK) {
            if (part->IsBroken() != 0) {
                enabled = false;
                MenuItemCommand_RoboPackBreakFlag = 2;
            }
        }
    }

    return enabled;
}

void SetSpectolInfo(CGameDataUsed *item, CGameDataUsed *part) {
    SpectolInfo[0] = item;
    SpectolInfo[1] = part;
}

void InitSpectol() {
    if (SpectolInfo[1] != nullptr) {
        SpectolInfo[1]->Init();
    }
}

int AfterSpectolFusion(CGameDataUsed *item, CGameDataUsed *part) {
    WEAPON_USED *target = {};
    ATTACH_USED *spectol = {};
    int          first = {};
    int          lowest = {};
    unsigned int attribute = {};
    int          raised = {};
    int          i = {};

    if (item == nullptr) {
        return 0;
    }

    target = &item->data.weapon;
    spectol = &part->data.attach;
    item->GetStatusParam(save_spectol_fusion_param);

    if (static_cast<s8>(spectol->spectol_type) == SPECTOL_TYPE_WEAPON) {
        lowest = target->status[WEAPON_STAT_ATTACK];
        first = lowest;

        if (lowest < spectol->status[WEAPON_STAT_ATTACK]) {
            first = spectol->status[WEAPON_STAT_ATTACK];
        } else {
            lowest = spectol->status[WEAPON_STAT_ATTACK];
        }

        target->status[WEAPON_STAT_ATTACK] = first + lowest / 4;
    } else {
        target->status[WEAPON_STAT_ATTACK] = target->status[WEAPON_STAT_ATTACK] + spectol->status[WEAPON_STAT_ATTACK];
    }

    target->status[WEAPON_STAT_DURABILITY] += spectol->status[WEAPON_STAT_DURABILITY];
    target->attribute[0] += spectol->attribute[0];
    target->attribute[1] += spectol->attribute[1];
    target->attribute[2] += spectol->attribute[2];
    target->attribute[3] += spectol->attribute[3];
    target->attribute[4] += spectol->attribute[4];
    target->attribute[5] += spectol->attribute[5];
    target->attribute[6] += spectol->attribute[6];
    target->attribute[7] += spectol->attribute[7];
    attribute = target->special;
    target->special = CheckWeaponAttribute(target->special, spectol->special);
    save_spectol_fusion_spstatus = 0;

    if (target->special != attribute) {
        save_spectol_fusion_spstatus = 1;
    }

    item->AddFusionPoint(-spectol->spectol_value);
    item->CheckParamLimmit();
    raised = 0;
    save_spectol_fusion_param[0] = target->status[WEAPON_STAT_ATTACK] - save_spectol_fusion_param[0];
    save_spectol_fusion_param[1] = target->status[WEAPON_STAT_DURABILITY] - save_spectol_fusion_param[1];
    save_spectol_fusion_param[2] = target->attribute[0] - save_spectol_fusion_param[2];
    save_spectol_fusion_param[3] = target->attribute[1] - save_spectol_fusion_param[3];
    save_spectol_fusion_param[4] = target->attribute[2] - save_spectol_fusion_param[4];
    save_spectol_fusion_param[5] = target->attribute[3] - save_spectol_fusion_param[5];
    save_spectol_fusion_param[6] = target->attribute[4] - save_spectol_fusion_param[6];
    save_spectol_fusion_param[7] = target->attribute[5] - save_spectol_fusion_param[7];
    save_spectol_fusion_param[8] = target->attribute[6] - save_spectol_fusion_param[8];
    save_spectol_fusion_param[9] = target->attribute[7] - save_spectol_fusion_param[9];

    for (i = 0; i < 10; i++) {
        if (0 < save_spectol_fusion_param[i]) {
            raised += 1;
        }
    }

    return raised;
}

void FusionColor(int fusing, int apply, float *color) {
    /**
     *
     * Phase increments of the fusion preview colour oscillation.
     *
     */
    static float addtbl[4] = {0.0981747732f, 0.0897597894f, 0.08267349f, 0.0668423995f};

    if (fusing == true) {
        fusion_ambient[0] = 128.0f + fusion_color_val * sinf(fusion_color_ang[0]);
        fusion_ambient[1] = 128.0f + fusion_color_val * sinf(fusion_color_ang[1]);
        fusion_ambient[2] = 128.0f + fusion_color_val * sinf(fusion_color_ang[2]);
        fusion_ambient[3] = 128.0f * (1.0f + 0.02f * sinf(fusion_color_ang[3]));
        fusion_color_val -= 0.38f;

        if (fusion_color_val < 0.0f) {
            fusion_color_val = 0.0f;
        }

        for (int i = 0; i < 4; i++) {
            fusion_color_ang[i] += addtbl[i];
            fusion_color_ang[i] = mgAngleLimit(fusion_color_ang[i]);
        }
    } else {
        fusion_color_ang[0] = 0.0f;
        fusion_color_val = 86.0f;
        fusion_ambient[0] = 64.0f;
        fusion_ambient[3] = 128.0f;
        fusion_ambient[1] = 64.0f;
        fusion_ambient[2] = 64.0f;
        fusion_color_ang[3] = 0.0f;
        fusion_color_ang[1] = 2.0943952f + fusion_color_ang[0];
        fusion_color_ang[2] = 2.0943952f + fusion_color_ang[1];
    }

    if (apply != 0) {
        dc2::memory::CopyTrackedBytes(color, fusion_ambient, sizeof(fusion_ambient));
    }
}

/**
 *
 * Positions and animates the character frame shown during spectol conversion.
 *
 */
void SpectolFrameCalc(CActionChara *chara, int active) {
    float scale[4];
    float rot[4];
    float pos[3];

    if (chara != nullptr) {
        if (active == 0) {
            chara->SetPosition(MenuWeaponBasePos);
            SpectolFramePosValue = 1.8f;
            SpectolFrameFadeAlpha = 0.8f;
            return;
        }

        chara->GetScale(scale);
        chara->GetRotation(rot);
        float jitter = 0.25f * SpectolFramePosValue;
        pos[0] = MenuWeaponBasePos[0] + jitter * sinf(GetRandF(TWO_PI));
        pos[1] = MenuWeaponBasePos[1] + jitter * sinf(GetRandF(TWO_PI));
        pos[2] = MenuWeaponBasePos[2] + jitter * sinf(GetRandF(TWO_PI));
        chara->SetPosition(pos);
        pos[0] = MenuWeaponBasePos[0] + SpectolFramePosValue * sinf(GetRandF(TWO_PI));
        pos[1] = MenuWeaponBasePos[1] + SpectolFramePosValue * sinf(GetRandF(TWO_PI));
        pos[2] = MenuWeaponBasePos[2] + SpectolFramePosValue * sinf(GetRandF(TWO_PI));
        SpectolFrame->SetPosition(pos);
        SpectolFramePosValue *= 0.98f;
        SpectolFrame->SetScale(scale[0], scale[0], scale[0]);
        SpectolFrame->SetRotation(rot);
        SpectolFrame->SetFadeFlag(1);
        SpectolFrame->fade_alpha = SpectolFrameFadeAlpha;
        SpectolFrameFadeAlpha *= 0.98f;
        SpectolFrameScaleAngle += 0.31415927f;
    }
}

void TransSpectolDataSave(CGameDataUsed *item, int count) {
    dc2::memory::CopyTrackedBytes(&SpectolTransBefore, item, sizeof(CGameDataUsed));

    if (SpectolTransBefore.used_type == USED_ITEM_TYPE_ITEM) {
        SpectolTransBefore.data.item.num = count;
    } else if (SpectolTransBefore.used_type == USED_ITEM_TYPE_ATTACH) {
        SpectolTransBefore.data.attach.num = count;
    }

    item->DeleteNum(count);
}

int CheckNowRoboUseCapacity(int *capacity) {
    int        used = {};
    CDataItem *item_info = {};

    used = CheckNowRoboUseCapacity(MenuUserParam.robo, capacity);

    if (*capacity == 0) {
        item_info = GetItemInfoData(MenuCommonInfo->have_item.item_no);

        if (item_info != nullptr) {
            *capacity = item_info->value[0];
        }
    }

    return used;
}

int ExchangeItemInfoMake(MENU_SWAPITEM_INFO *info, int (*row)[4], int mode, int is_equip) {
    int made = 0;
    row[1][0] = MENU_MOVE_PLACE_CURSOR;
    row[1][3] = 0;
    row[1][2] = 0;
    row[1][1] = 0;

    if (mode == 0) {
        short kind = info->type;

        if (kind == MENU_SWAP_TYPE_ACTIVE_ITEM || kind == MENU_SWAP_TYPE_EQUIP || kind == MENU_SWAP_TYPE_ROBO_PART) {
            if (is_equip != 0) {
                row[0][0] = MENU_MOVE_PLACE_CHARA;
                made = 1;
                row[0][1] = info->chara;
                row[0][2] = made;

                if (info->type == MENU_SWAP_TYPE_ACTIVE_ITEM) {
                    row[0][2] = MENU_MOVE_LIST_ACTIVE_ITEM;
                }

                row[0][3] = info->no;

                // Swap records already contain the storage slot, including the Ridepod pack.
                return made;
            }
        }

        if (kind == MENU_SWAP_TYPE_ITEM_BOARD || kind == MENU_SWAP_TYPE_UNK_9) {
            made = 1;
            row[0][0] = made;
            row[0][3] = info->no;
        } else if (kind == MENU_SWAP_TYPE_ACTIVE_ESA) {
            made = 1;
            row[0][0] = MENU_MOVE_PLACE_BAIT;
        }
    } else if (mode == 1) {
        if (info->type == MENU_SWAP_TYPE_INVENT_ITEM) {
            row[0][0] = MENU_MOVE_PLACE_BAG;
            made = 1;
            row[0][3] = info->no;
        }
    }

    return made;
}

void MenuCheckLine(int *top_line, int cursor, int visible_rows) {
    if (top_line) {
        if (cursor - *top_line < 0) {
            *top_line = cursor;
        }

        while (!(cursor < *top_line + visible_rows)) {
            *top_line += 1;
        }
    }
}

int MenuKeySelectCheck(int step, int *cursor, int *scroll, int min, int max, int visible,
                       int limit_mode);

int MenuListKeyCheck(int keys, int *cursor, int *top_line, int count, int visible_rows, int key_pair,
                     int wrap_kind) {
    int before = *cursor;
    int key_mask[2][2] = {
        {MENU_SELECT_KEY_UP,   MENU_SELECT_KEY_DOWN },
        {MENU_SELECT_KEY_LEFT, MENU_SELECT_KEY_RIGHT}
    };
    int *key_ptr = key_mask[key_pair];

    if (keys & key_ptr[0]) {
        *cursor -= 1;
    }

    if (keys & key_ptr[1]) {
        *cursor += 1;
    }

    int wrap[2][2] = {
        {0, 0},
        {0, 0}
    };
    int *wrap_ptr = wrap[wrap_kind];
    wrap[0][1] = count - 1;
    wrap[1][0] = count - 1;

    if (*cursor < 0) {
        *cursor = wrap_ptr[0];
    }

    if (*cursor > count - 1) {
        *cursor = wrap_ptr[1];
    }

    MenuCheckLine(top_line, *cursor, visible_rows);
    int moved = false;

    if (before != *cursor) {
        moved = true;
    }

    return moved;
}

int MenuGlidKeyCheck(int select_key, int *pos, int *top_line, int *size, int *disp, int *limit, int max) {
    int result = 0;
    int moved[2] = {0, 0};
    int step[2] = {0, 0};

    if (select_key & MENU_SELECT_KEY_UP) {
        step[0] -= size[1];
    } else if (select_key & MENU_SELECT_KEY_DOWN) {
        step[0] += size[1];
    }

    if (select_key & MENU_SELECT_KEY_LEFT) {
        step[1] -= 1;
    } else if (select_key & MENU_SELECT_KEY_RIGHT) {
        step[1] += 1;
    }

    if (step[0] < 0) {
        if (limit[0] == MENU_CURSOR_LIMIT_CLAMP) {
            moved[0] = CalcMenuAdd2(pos, step[0], 0);
        }

        if (limit[1] == MENU_CURSOR_LIMIT_WRAP) {
            while (*pos + disp[1] * 2 < max) {
                *pos += disp[1];
            }
        }
    }

    if (step[0] > 0) {
        if (limit[1] == MENU_CURSOR_LIMIT_CLAMP) {
            moved[0] = CalcMenuAdd2(pos, step[0], size[0] * size[1] - 1);
        }

        if (limit[1] == MENU_CURSOR_LIMIT_WRAP) {
            while (0 < *pos - disp[1] * 2) {
                *pos -= disp[1];
            }
        }
    }

    if (step[0] != 0 && moved[0] == 0) {
        moved[0] = 1;
    }

    int line = *pos / size[1];
    MenuCheckLine(top_line, line, disp[0]);

    if (step[1] < 0) {
        if (limit[2] == MENU_CURSOR_LIMIT_CLAMP) {
            moved[1] = CalcMenuAdd2(pos, step[1], line * size[1]);
        }

        if (limit[2] == MENU_CURSOR_LIMIT_EXIT) {
            moved[1] = CalcMenuAdd2(pos, step[1], line * size[1]);

            if (moved[1] > 0) {
                result = 2;
            }
        }
    }

    if (step[1] > 0) {
        if (limit[3] == MENU_CURSOR_LIMIT_CLAMP) {
            moved[1] = CalcMenuAdd2(pos, step[1], (line + 1) * size[1] - 1);
        }

        if (limit[3] == MENU_CURSOR_LIMIT_EXIT) {
            moved[1] = CalcMenuAdd2(pos, step[1], (line + 1) * size[1] - 1);

            if (moved[1] > 0) {
                result = 2;
            }
        }
    }

    return result;
}

int MenuListSelectKeyCheck(int keys, int page_size) {
    int step = 0;

    if (keys & MENU_SELECT_KEY_UP) {
        step -= 1;
    } else if (keys & MENU_SELECT_KEY_DOWN) {
        step += 1;
    }

    if (keys & MENU_SELECT_KEY_L1) {
        step -= page_size - 1;
    } else if (keys & MENU_SELECT_KEY_R1) {
        step += page_size - 1;
    }

    return step;
}

int picker::ListDelta(int keys, int pageSize) {
    if (keys & MENU_SELECT_KEY_UP) return -1;
    if (keys & MENU_SELECT_KEY_DOWN) return 1;
    if (keys & MENU_SELECT_KEY_LEFT) return -pageSize;
    if (keys & MENU_SELECT_KEY_RIGHT) return pageSize;
    return 0;
}

bool picker::Navigate(int keys, int &slot, int &top) {
    const bool paired = page == Page::Shop || page == Page::Make;
    if (paired && (keys & MENU_SELECT_KEY_LEFT)) return true;
    if (!board.count) return false;
    const int index = board.Index(slot);
    int delta = ListDelta(keys, paired ? 0 : rows);
    if (page == Page::Make && delta == 0) {
        if (keys & (MENU_SELECT_KEY_L1 | MENU_SELECT_KEY_L2)) delta = -rows;
        else if (keys & (MENU_SELECT_KEY_R1 | MENU_SELECT_KEY_R2)) delta = rows;
    }
    board.Reveal((index == board.count ? board.selected : index) + delta, top);
    const int before = slot;
    slot = board.At(board.selected);
    top = board.top;
    if (before != slot) MenuSePlay(SYSTEM_SE_CURSOR);
    return false;
}

/**
 *
 * Exchanges menu items through gift-box, bait, stacking and aquarium handling.
 *
 * @mangled MenuDataSwap__FP13CGameDataUsedP13CGameDataUsedi
 * @address 0x23DD80
 * @size 0x38C
 */
static int MenuDataSwap(CGameDataUsed *destination, CGameDataUsed *source, int quantity) {
    /**
     *
     * Selects the general exchange result from the source slot's original item presence.
     *
     */
    static s8 ret_tbl1[2] = {MENU_SWAP_RESULT_NORMAL, MENU_SWAP_RESULT_DESTINATION_EMPTY};

    int          dst_type = {};
    int          dst_no = {};
    CDataCommon *src_common = {};
    int          src_used = {};
    int          src_type = {};
    CDataCommon *dst_common = {};
    int          src_no = {};
    int          result = {};
    int          dst_used = {};

    if (destination == nullptr || source == nullptr) {
        return MENU_SWAP_RESULT_FAILED;
    }

    result = MENU_SWAP_RESULT_NORMAL;
    dst_no = destination->item_no;
    src_no = source->item_no;
    dst_type = GetItemDataType(dst_no);
    src_type = GetItemDataType(src_no);
    dst_used = destination->used_type;
    src_used = source->used_type;
    dst_common = GetCommonItemData(dst_no);
    src_common = GetCommonItemData(src_no);

    if (dst_used == USED_ITEM_TYPE_GIFT_BOX && destination->GetGiftBoxItemNum() < 3 && src_common != nullptr && (src_common->attribute & ITEM_ATTRIBUTE_TRUSH) && ((src_used == USED_ITEM_TYPE_ITEM && src_type != ITEM_DATA_AQUARIUM && src_type != ITEM_DATA_FISH && src_type != ITEM_DATA_BADGE_BOX && src_type != ITEM_DATA_DUNGEON_KEY && src_type != ITEM_DATA_KEY_ITEM) || (src_used == USED_ITEM_TYPE_ATTACH && src_type != ITEM_DATA_SPECTOL && src_type != ITEM_DATA_MONSTER_DROP))) {
        if (destination->SetGiftBoxItem(src_no, -1) >= 0) {
            source->DeleteNum(1);
        }

        result = MENU_SWAP_RESULT_GIFT_BOX;
    } else if (dst_type == ITEM_DATA_AQUARIUM && src_used == USED_ITEM_TYPE_FISH) {
        MenuUserDataManPtr->FishInAquarium(source, 0);
        result = MENU_SWAP_RESULT_AQUARIUM;
    } else if (destination == MenuUserDataManPtr->GetActiveEsa()) {
        result = MENU_SWAP_RESULT_NORMAL;

        if (destination->GetNum() <= 0) {
            destination->CopyDataItem(src_no);
            source->DeleteNum(1);
        } else if (source->CopyDataItem(destination) == 0) {
            result = MENU_SWAP_RESULT_FAILED;
        }
    } else if (destination->CheckTypeEnableStack() && destination->GetNum() > 1 && src_used == USED_ITEM_TYPE_NONE) {
        dc2::memory::CopyTrackedBytes(source, destination, sizeof(CGameDataUsed));
        source->AddNum(-destination->GetNum(), 0);
        source->AddNum(quantity, 1);
        destination->AddNum(-quantity, 1);
    } else if (source->CheckTypeEnableStack() && source->GetNum() > 0 && dst_no == src_no) {
        int add = source->GetNum();

        while (dst_common->stack_num < add + destination->GetNum()) {
            add--;
        }

        if (add == 0) {
            GameDataSwap(destination, source, 1);
        } else {
            destination->AddNum(add, 1);
            source->AddNum(-add, 1);
        }

        result = MENU_SWAP_RESULT_STACK;
    } else {
        int had_dst = 0;
        int had_src = 0;
        GameDataSwap(destination, source, 1);

        if (dst_no > 0) {
            had_dst = 1;
        }

        if (src_no > 0) {
            had_src = 1;
        }

        result = ret_tbl1[had_src];
        s8 results[2] = {MENU_SWAP_RESULT_FAILED, MENU_SWAP_RESULT_DESTINATION_OCCUPIED};
        results[0] = result;
        result = results[had_dst];
    }

    CheckEnableHaveItemNum();
    return result;
}

CMenuKeyFunc::CMenuKeyFunc() : rect(0, 0, 0, 0) {
    key_enable = true;
    open_type = -1;
    now_mode = -1;
    next_mode = -1;
    std::ranges::fill(tex_block, -1);
}

void CMenuKeyFunc::Initialize() {
    *this = CMenuKeyFunc{};
}

void CMenuKeyFunc::AttachFuncData() {
    cursor_form = MenuPosData->GetFormInfo("cursor0");

    if (cursor_form != nullptr) {
        have_icon = cursor_form->GetPartInfo("item0");
        have_shadow = cursor_form->GetPartInfo("item0sdw");
        have_num = cursor_form->GetPartInfo("item0num");
        have_num->etc_info[2] = 1;
    }

    waku_form = MenuPosData->GetFormInfo("cur_waku0");
    how_much_form = MenuPosData->GetFormInfo("howmachbrd");
}

int CMenuKeyFunc::GetActiveCharaNo() {
    return MenuArg.active_chara_no;
}

int CMenuKeyFunc::MenuPosStep(int *pos, int *offset) {
    int waku_pos[2];

    if (waku_form != nullptr) {
        waku_form->SetNextMovePos(pos, 2);
        waku_form->GetNextMovePos(waku_pos);
    }

    int next[2] = {waku_pos[0], waku_pos[1]};
    int put[2];

    if (offset != nullptr) {
        next[0] += offset[0];
        next[1] += offset[1];
    }

    cursor_form->SetNextMovePos(next, 2);
    int end = cursor_form->CheckMoveEnd(next[0], next[1]);
    cursor_form->GetPutPosXY("cursor0", put[0], put[1]);
    CMenuPosDataForm *form = how_much_form;

    if (form != nullptr) {
        int x = put[0] + 10;
        int y = put[1] + 40;
        form->x = x;
        form->y = y;
    }

    if (have_item.item_no > 0) {
        SetHaveItemInfo(1, 0);
    }

    how_much_form->SetPartRGBA("up", 0x60, 0x60, 0x60, 0x80);
    how_much_form->SetPartRGBA("down", 0x60, 0x60, 0x60, 0x80);

    if (0 < up_arrow_cnt) {
        how_much_form->SetPartRGBA("up", 0x80, 0x80, 0x80, 0x80);
        up_arrow_cnt--;
    }

    if (0 < down_arrow_cnt) {
        how_much_form->SetPartRGBA("down", 0x80, 0x80, 0x80, 0x80);
        down_arrow_cnt--;
    }

    return end;
}

void CMenuKeyFunc::MenuSetPos(int x, int y) {
    CMenuPosDataForm *form = cursor_form;
    float             fx = x;
    float             fy = y;
    form->x = fx;
    form->y = fy;
    form = waku_form;
    form->x = fx;
    form->y = fy;
}

void CMenuKeyFunc::MenuPosStop() {
    cursor_form->step_stop = 1;
    waku_form->step_stop = 1;
}

void CMenuKeyFunc::MenuPosPlay() {
    cursor_form->step_stop = 0;
    waku_form->step_stop = 0;
}

void CMenuKeyFunc::SetMoveMethod(int method) {
    cursor_form->mtype = method;
    SetWakuMoveMethod(method);
}

void CMenuKeyFunc::SetWakuMoveMethod(int method) {
    waku_form->mtype = method;
}

void CMenuKeyFunc::GetItemPos(int *pos) {
    cursor_form->GetPutPosXY("item0", pos[0], pos[1]);
}

void CMenuKeyFunc::SetWakuType(int type) {
    char                name[0x20];
    int                 i = {};
    MENUFORMPARTS_TYPE *part = {};

    waku_type = type;

    if (waku_form != nullptr) {
        i = 0;

        do {
            std::snprintf(name, sizeof(name), "waku%d", i);
            part = waku_form->GetPartInfo(name);

            if (part != nullptr) {
                part->draw_flag = false;

                if (i == waku_type) {
                    part->draw_flag = true;
                }
            }

            i += 1;
        } while (i < 3);

        waku_form->draw_flag = true;

        if (waku_type < 0) {
            waku_form->draw_flag = false;
        }
    }
}

void CMenuKeyFunc::SetWakuWH(int part, int width, int height) {
    char                name[0x20];
    MENUFORMPARTS_TYPE *info = {};

    std::snprintf(name, sizeof(name), "waku%d", part);
    info = waku_form->GetPartInfo(name);

    if (info != nullptr) {
        info->w = width;
        info->h = height;
    }
}

void CMenuKeyFunc::SetVibeCnt(int count, int rate) {
    MENUFORMPARTS_TYPE *part = cursor_form->GetPartInfo("cursor0");
    part->vibe_cnt[0] = count;
    part->vibe_cnt[1] = rate;
}

void CMenuKeyFunc::SetVibeR(int strength, int speed) {
    /**
     *
     * Held-item cursor, count, icon and shadow parts.
     *
     */
    static char *n[4] = {"cursor0", "item0num", "item0", "item0sdw"};

    int                 i = {};
    MENUFORMPARTS_TYPE *part = {};

    if (cursor_form != nullptr) {
        i = 0;

        do {
            part = cursor_form->GetPartInfo(n[i]);

            if (part == nullptr) {
                break;
            }

            i += 1;
            part->viber[0] = strength;
            part->viber[1] = speed;
        } while (i < 4);
    }
}

void CMenuKeyFunc::GetCursorPos(int *pos) {
    cursor_form->GetPutPosXY("cursor0", pos[0], pos[1]);
}

void CMenuKeyFunc::CursorFadeIn(float speed, int steps) {
    if (cursor_form != nullptr) {
        cursor_form->FormFadeIn(static_cast<int>(speed), steps);
    }

    if (waku_form != nullptr) {
        waku_form->FormFadeIn(static_cast<int>(speed), steps);
    }
}

void CMenuKeyFunc::CursorFadeOut(float speed, int steps) {
    if (cursor_form != nullptr) {
        cursor_form->FormFadeOut(static_cast<int>(speed), steps);
    }

    if (waku_form != nullptr) {
        waku_form->FormFadeOut(static_cast<int>(speed), steps);
    }
}

int CMenuKeyFunc::EnableSwapNowPos(MENU_SWAPITEM_INFO *swap) {
    if (!swap) return MENU_SWAP_CHECK_INVALID;
    if ((swap->type == MENU_SWAP_TYPE_ACTIVE_ITEM && !EquipmentPlace(swap->chara, MENU_MOVE_LIST_ACTIVE_ITEM, swap->no)) ||
        (swap->type == MENU_SWAP_TYPE_EQUIP && (swap->chara == USER_CHARA_ROBO || !EquipmentPlace(swap->chara, MENU_MOVE_LIST_EQUIP, swap->no))) ||
        (swap->type == MENU_SWAP_TYPE_ROBO_PART && (swap->chara != USER_CHARA_ROBO || !EquipmentPlace(swap->chara, MENU_MOVE_LIST_EQUIP, swap->no))))
        return MENU_SWAP_CHECK_INVALID;
    int          result = MENU_SWAP_CHECK_OK;
    s32          used_type = {};
    CHARA_DATA  *chara = nullptr;
    u32          held_no = have_item.item_no;
    ROBO_DATA   *robo = nullptr;
    CDataCommon *common = {};
    int          held_used = have_item.used_type;
    common = GameItemDataManage.GetCommonData(held_no);
    int data_type = GetItemDataType(held_no);

    switch (swap->chara) {
        case USER_CHARA_MAX:
        case USER_CHARA_MONICA:
            chara = MenuUserParam.chara[swap->chara];
            break;
        case USER_CHARA_ROBO:
            robo = MenuUserParam.robo;
            break;
    }

    int num = {};
    switch (swap->type) {
        case MENU_SWAP_TYPE_ACTIVE_ITEM: {
            if (common != nullptr && common->active_set == 0) {
                result = MENU_SWAP_CHECK_WRONG_ITEM;
                break;
            }

            if (chara == nullptr || swap->no < 0 || swap->no >= 3) {
                result = MENU_SWAP_CHECK_INVALID;
                break;
            }

            CGameDataUsed *active = &chara->active_item[swap->no];

            if (active == nullptr) {
                result = MENU_SWAP_CHECK_INVALID;
                break;
            }

            if (CheckItemEquip(swap->chara, held_no) == 0) {
                result = MENU_SWAP_CHECK_INVALID;
                break;
            }

            int num = active->GetNum();

            if (common == nullptr) {
                if (num > 1) {
                    result = MENU_SWAP_CHECK_HOW_MUCH;
                }
            } else if (held_no != active->item_no) {
                if (held_used == USED_ITEM_TYPE_ITEM && active->used_type == USED_ITEM_TYPE_GIFT_BOX) {
                    result = MENU_SWAP_CHECK_OK;
                } else {
                    result = MENU_SWAP_CHECK_OK;
                }
            }

            break;
        }
        case MENU_SWAP_TYPE_EQUIP:
            if (held_used != USED_ITEM_TYPE_NONE) {
                if (held_used == USED_ITEM_TYPE_ATTACH || static_cast<u32>(held_used - USED_ITEM_TYPE_ROBO_PART) <= USED_ITEM_TYPE_GIFT_BOX - USED_ITEM_TYPE_ROBO_PART || held_used == USED_ITEM_TYPE_COSTUME) {
                    result = MENU_SWAP_CHECK_WRONG_ITEM;
                    break;
                }
            }

            if (chara == nullptr) {
                result = MENU_SWAP_CHECK_INVALID;
                break;
            }

            if (chara->status_attr & CHARA_STATUS_CURSE) {
                result = MENU_SWAP_CHECK_STATUS;
                break;
            }

            if (chara->status_attr & CHARA_STATUS_STOP) {
                result = MENU_SWAP_CHECK_STATUS;
                break;
            }

            if (chara->status_attr & CHARA_STATUS_STONE) {
                result = MENU_SWAP_CHECK_STATUS;
                break;
            }

            switch (held_used) {
                case USED_ITEM_TYPE_NONE:
                    result = MENU_SWAP_CHECK_INVALID;
                    break;
                default:
                    if (data_type == SearchEquipType(swap->chara, swap->no)) {
                        result = MENU_SWAP_CHECK_OK;

                        if (have_item.IsFishingRod()) {
                            if (CheckFishCondition()) {
                            } else {
                                result = MENU_SWAP_CHECK_INVALID;
                            }
                        }
                    } else if (MenuItemUse.CheckItemUseEnable(&have_item, 1, &chara->equip[swap->no])) {
                        result = MENU_SWAP_CHECK_USE_ITEM;
                    } else {
                        result = MENU_SWAP_CHECK_WRONG_ITEM;
                    }

                    break;
            }

            break;
        case MENU_SWAP_TYPE_ROBO_PART:
            if (held_used != USED_ITEM_TYPE_NONE && held_used != USED_ITEM_TYPE_ROBO_PART) {
                result = MENU_SWAP_CHECK_WRONG_ITEM;

                if (held_used != USED_ITEM_TYPE_ITEM) {
                    result = MENU_SWAP_CHECK_WRONG_ITEM;
                    break;
                }
            }

            if (robo == nullptr) {
                result = MENU_SWAP_CHECK_INVALID;
                break;
            }

            switch (held_used) {
                case USED_ITEM_TYPE_NONE:
                    result = MENU_SWAP_CHECK_INVALID;
                    break;
                case USED_ITEM_TYPE_ITEM:
                    if (MenuItemUse.CheckItemUseEnable(&have_item, 1, &robo->parts[swap->no])) {
                        result = MENU_SWAP_CHECK_USE_ITEM;
                    } else {
                        result = MENU_SWAP_CHECK_WRONG_ITEM;
                    }

                    break;
                default:
                    if (data_type == SearchEquipType(USER_CHARA_ROBO, swap->no)) {
                        result = MENU_SWAP_CHECK_OK;

                        if (!IsEnableChangeRoboParts(&have_item)) {
                            result = MENU_SWAP_CHECK_NO_CAPACITY;
                        }
                    } else {
                        result = MENU_SWAP_CHECK_NO_CAPACITY;
                    }

                    break;
            }

            break;
        case MENU_SWAP_TYPE_ITEM_BOARD:
        case MENU_SWAP_TYPE_INVENT_ITEM:
        case MENU_SWAP_TYPE_UNK_9: {
            CGameDataUsed *used = BagPlace(swap->no);

            if (used == nullptr) {
                result = MENU_SWAP_CHECK_INVALID;
                break;
            }

            result = MENU_SWAP_CHECK_OK;
            used_type = used->used_type;

            if (MenuItemUse.CheckItemUseEnable(&have_item, 1, used)) {
                result = MENU_SWAP_CHECK_USE_ITEM;
            } else {
                if (used_type == USED_ITEM_TYPE_GIFT_BOX) {
                    if (held_used == USED_ITEM_TYPE_ITEM) {
                        result = MENU_SWAP_CHECK_OK;
                    }
                } else if (used->CheckTypeEnableStack()) {
                    num = used->GetNum();

                    if (held_used == USED_ITEM_TYPE_NONE) {
                        if (num > 1) {
                            result = MENU_SWAP_CHECK_HOW_MUCH;
                        }
                    } else if (have_item.CheckTypeEnableStack()) {
                        result = MENU_SWAP_CHECK_OK;
                    } else if (held_no != used->item_no) {
                        result = MENU_SWAP_CHECK_OK;
                    } else {
                        result = MENU_SWAP_CHECK_OK;
                    }
                }
            }

            break;
        }
        case MENU_SWAP_TYPE_ACTIVE_ESA: {
            CGameDataUsed *esa = GetUserDataMan()->GetActiveEsa();

            if (esa == nullptr) {
                result = MENU_SWAP_CHECK_INVALID;
                break;
            }

            if (common == nullptr) {
                result = MENU_SWAP_CHECK_OK;
                break;
            }

            if (common->type == ITEM_DATA_LURE || (common->attribute & ITEM_ATTRIBUTE_BAIT)) {
                result = MENU_SWAP_CHECK_OK;

                if (have_item.GetNum() > 1 && 0 < esa->GetNum() && have_item.item_no != esa->item_no) {
                    result = MENU_SWAP_CHECK_INVALID;
                }

                int rod_no = GetUserDataMan()->GetFishingRodNo();

                if (rod_no == ITEM_ID_LURE_ROD && (common->attribute & ITEM_ATTRIBUTE_BAIT)) {
                    result = MENU_SWAP_CHECK_INVALID;
                }

                if (rod_no == ITEM_ID_FISHING_ROD && common->type == ITEM_DATA_LURE) {
                    result = MENU_SWAP_CHECK_INVALID;
                }
            } else {
                result = MENU_SWAP_CHECK_INVALID;
            }

            break;
        }
    }

    return result;
}

int CMenuKeyFunc::GetItemAll(CGameDataUsed *item, MENU_SWAPITEM_INFO *info) {
    int slot = {};

    if (item == nullptr || info == nullptr) {
        return 0;
    }

    slot = MenuSwapItem(item, info, item->GetNum(), true);
    MenuSePlay(menu_item_swap_sndtbl[slot]);
    return 1;
}

int GetItemCommandMsg(CGameDataUsed *item, MENU_ASKMODE_PARA *param, int place, int chara);

int GetItemCommandMsg(CGameDataUsed *item, int *cmds, u32 *colors, short *values, short *marks, int place,
                      int chara) {
    /**
     *
     * Character commands offered for each character page, in the order they are listed.
     *
     */
    static s8 human_tbl[5][2] = {
        {ITEM_MENU_COMMAND_USE_ON_MAX,     ITEM_MENU_COMMAND_USE_ON_MONICA},
        {ITEM_MENU_COMMAND_USE_ON_MONICA,  ITEM_MENU_COMMAND_USE_ON_MAX   },
        {ITEM_MENU_COMMAND_USE_ON_RIDEPOD, -1                             },
        {ITEM_MENU_COMMAND_USE_ON_MONICA,  ITEM_MENU_COMMAND_USE_ON_MAX   },
        {-1,                               -1                             }
    };

    int item_no = item->item_no;
    int num = GetMenuCommandMsg(item_no, cmds);
    MenuUserDataManPtr->GetNowPartyMember();
    CDataCommon *common = GetCommonItemData(item_no);
    int          human = true;

    if (item_no == ITEM_ID_POTATO_PIE || item_no == ITEM_ID_WITCH_PARFAIT) {
        human = false;
    }

    int robo_parts = false;

    if (0 < GetUserItemHaveNum(ITEM_ID_NAME_CHANGE_TICKET) && (item->used_type == USED_ITEM_TYPE_ROBO_PART || item->used_type == USED_ITEM_TYPE_WEAPON)) {
        robo_parts = true;
    }

    int i = 0;
    int esa_cmd = false;

    switch (place) {
        case MENU_SWAP_TYPE_EQUIP:
        case MENU_SWAP_TYPE_ROBO_PART: {
            // Consecutive commands at index zero must all be checked. Removing
            // Equip and then skipping its successor exposed Spectrumise on a
            // fitted Ridepod body or legs.
            esa_cmd = place == MENU_SWAP_TYPE_EQUIP;
            const int equip = esa_cmd ? ITEM_MENU_COMMAND_EQUIP : ITEM_MENU_COMMAND_EQUIP_RIDEPOD_PART;
            if (num > 0) {
                num = int(std::remove_if(cmds, cmds + num, [equip](int id) {
                    const int cmd = id - ITEM_MENU_COMMAND_MSG_BASE;
                    return cmd == equip || cmd == ITEM_MENU_COMMAND_SPECTRUMIZE ||
                           cmd == ITEM_MENU_COMMAND_THROW_AWAY || cmd == ITEM_MENU_COMMAND_RENAME;
                }) - cmds);
            }
            break;
        }
        case MENU_SWAP_TYPE_ACTIVE_ITEM:
            for (; i < num; i++) {
                if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SET_ACTIVE_ITEM) {
                    cmds[i] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REMOVE_ACTIVE_ITEM;
                }

                if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SPECTRUMIZE) {
                    local_sort1(i, &num, cmds);
                }

                if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SET_BAIT) {
                    local_sort1(i, &num, cmds);
                }

                if (chara < 2 && cmds[i] >= ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_MAX && cmds[i] <= ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_MONICA) {
                    cmds[i] = human_tbl[chara][0] + ITEM_MENU_COMMAND_MSG_BASE;
                    i++;
                    cmds[i] = human_tbl[chara][1] + ITEM_MENU_COMMAND_MSG_BASE;
                }
            }

            break;
        case MENU_SWAP_TYPE_ITEM_BOARD:
            while (i < num) {
                if (chara != USER_CHARA_ROBO && human && cmds[i] >= ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_MAX && cmds[i] <= ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_MONICA) {
                    cmds[i] = human_tbl[chara][0] + ITEM_MENU_COMMAND_MSG_BASE;
                    i++;
                    cmds[i] = human_tbl[chara][1] + ITEM_MENU_COMMAND_MSG_BASE;
                }

                if (item->item_type == ITEM_DATA_ROBO_ENERGY_PACK && cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_RECHARGE_RIDEPOD) {
                    local_sort1(i, &num, cmds);
                } else if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_RENAME && !robo_parts) {
                    local_sort1(i, &num, cmds);
                } else {
                    i++;
                }
            }

            esa_cmd = true;
            break;
        case MENU_SWAP_TYPE_INVENT_ITEM:
        case MENU_SWAP_TYPE_UNK_9: {
            for (; i < num; i++) {
                if (cmds[i] != ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_PUT_IN_AQUARIUM && cmds[i] != ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_THROW_AWAY) {
                    cmds[i] = -1;
                }
            }

            int count = 0;

            for (i = 0; i < num; i++) {
                if (0 <= cmds[i]) {
                    cmds[count++] = cmds[i];
                }
            }

            num = count;
            break;
        }
        case MENU_SWAP_TYPE_VIEW_WEAPON:
            cmds[0] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_VIEW_BUILD_UP;
            cmds[1] = -1;
            num = 1;
            break;
        case MENU_SWAP_TYPE_ACTIVE_ESA:
            cmds[0] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REMOVE_BAIT;

            if (MenuUserDataManPtr->GetFishingRodNo() == ITEM_ID_LURE_ROD) {
                cmds[0] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REMOVE_LURE;
            }

            cmds[1] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_THROW_AWAY;
            num = 2;
            cmds[2] = -1;
            break;
    }

    DNG_BATTLE_AREA *battle_area = &GetMainScene()->battle_area;
    int              bit_ctrl = GetSaveData()->GetBitCtrl();

    if (esa_cmd) {
        CGameDataUsed *rod_esa = MenuUserDataManPtr->GetActiveEsa(item->item_no);

        if (item->IsFishingRod() && rod_esa != nullptr && rod_esa->item_no > 0) {
            if (item->item_no == ITEM_ID_FISHING_ROD) {
                cmds[num] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REMOVE_BAIT;
                num++;
                cmds[num] = -1;
            }

            if (item->item_no == ITEM_ID_LURE_ROD) {
                cmds[num] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REMOVE_LURE;
                num++;
                cmds[num] = -1;
            }
        }
    }

    int space = MenuUserDataManPtr->SearchSpaceUsedData();
    MenuUserDataManPtr->SearchSpaceUsedData(item_no);
    CGameDataUsed *repair_item = MenuUserDataManPtr->SearchAllHaveItem(item->GetEnableRepairItemNo());
    MenuItemCommand_RoboPackBreakFlag = 0;
    int robo_change = IsEnableChangeRoboParts(item);
    int build_num = {};
    int build_up = CheckBuildUp(item, &build_num, nullptr, nullptr);
    GameItemDataManage.GetWeaponData(item_no);
    CGameDataUsed *esa = MenuUserDataManPtr->GetActiveEsa();
    int            esa_no = 0;

    if (MenuUserDataManPtr->SearchEquip(0, ITEM_ID_FISHING_ROD)) {
        int bait = false;

        if (common->attribute & ITEM_ATTRIBUTE_BAIT) {
            bait = true;
        }

        esa_no = esa->item_no;

        if (esa != item && MenuCommonInfo->now_mode == MENU_MODE_ITEM && bait == true && place != MENU_SWAP_TYPE_ACTIVE_ITEM) {
            for (int k = num - 1; k >= 0; k--) {
                cmds[k + 1] = cmds[k];
            }

            cmds[0] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SET_BAIT;
            num++;
        }
    }

    if (common->type == ITEM_DATA_LURE && !MenuUserDataManPtr->SearchEquip(0, ITEM_ID_LURE_ROD)) {
        i = 0;
        local_sort1(i, &num, cmds);
    }

    int fishing_ng = false;

    if (item->IsFishingRod() && !CheckFishCondition()) {
        fishing_ng = true;
    }

    int aquarium_item = false;

    if (MenuUserDataManPtr->SearchItemOnItemBrd(ITEM_ID_AQUARIUM, ITEM_BOARD_MAIN)) {
        aquarium_item = true;
    }

    int aquarium_space = false;

    if (0 <= MenuUserDataManPtr->aquarium.SearchAqua1NotUsed(AQUARIUM_TANK_FIRST)) {
        aquarium_space = true;
    }

    int item_166 = false;

    if (MenuUserDataManPtr->SearchItemOnItemBrd(ITEM_ID_COOKING_STOVE, ITEM_BOARD_MAIN)) {
        item_166 = true;
    }

    int finny_frenzy_unlocked = false;

    if (CheckBitFlagMenu(SAVE_FLAG_FINNY_FRENZY_UNLOCKED)) {
        finny_frenzy_unlocked = true;
    }

    int trush_ok = true;

    if (CheckFishingWeapon(item) == 1) {
        if (CheckTrushWeapon(item) == nullptr) {
            trush_ok = false;
        }
    } else {
        trush_ok = IsDispTrushCommand(item);
    }

    if (CheckTrushMenu() || CheckItemOver() || CheckItemLimmitOver()) {
        robo_parts = false;
    }

    int robo_member = false;

    if (MenuUserDataManPtr->GetNowPartyMember() & (1 << USER_CHARA_ROBO)) {
        robo_member = true;
    }

    int voice_unit = false;
    int voice_on = false;

    if (MenuUserDataManPtr->CheckVoiceUnit()) {
        voice_unit = true;

        if (MenuUserDataManPtr->CheckRoboVoiceFlag()) {
            voice_on = true;
        }
    }

    int floor_flag = false;

    if (battle_area->floor_status & DNG_FLOOR_DISABLE_ITEMS) {
        floor_flag = true;
    }

    int trush_ng = false;
    int spectol_ng = false;

    if (item_no == 9 && CheckBitFlagMenu(0x138) == 1 && CheckBitFlagMenu(SAVE_FLAG_SPHEDA_UNLOCKED) == 0) {
        trush_ng = true;
        spectol_ng = trush_ng;
    }

    if ((common->attribute & ITEM_ATTRIBUTE_UNIQUE) && GetUserItemHaveNum(item_no) > 1) {
        cmds[num] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_THROW_AWAY;
        num++;
    }

    i = 0;

    while (i < num) {
        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_MAX || cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_MONICA) {
            int chara_no = cmds[i] - (ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_MAX);

            if (chara == USER_CHARA_MONSTER && chara_no == USER_CHARA_MONICA) {
                chara_no = USER_CHARA_MONSTER;
                cmds[i] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_MONSTER;
            }

            if (IsCheckParty(chara_no)) {
                if (chara_no < 2) {
                    CHARA_DATA *chara_data = MenuUserParam.chara[chara_no];

                    if (chara_data != nullptr) {
                        if (!MenuItemUse.CheckItemUseEnable(item, 0, chara_data)) {
                            colors[i] = 0x80202020;
                        }

                        if (item_no == ITEM_ID_HEART_THROB_CHERRY && !(chara_data->status_attr & CHARA_STATUS_STOP)) {
                            colors[i] = 0x80202020;
                        }
                    }
                } else if (!MenuItemUse.CheckItemUseEnable(item, 3, MenuUserParam.monster)) {
                    colors[i] = 0x80202020;
                }
            } else {
                local_sort1(i, &num, cmds);
                continue;
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_EQUIP) {
            int who = IsItemtypeWhoisEquip(item_no, nullptr);

            if (!IsCheckParty(who)) {
                local_sort1(i, &num, cmds);
                continue;
            }

            if (fishing_ng) {
                colors[i] = 0x80202020;
            } else {
                CHARA_DATA *chara_data = MenuUserParam.chara[who];

                if (chara_data->status_attr & CHARA_STATUS_CURSE) {
                    colors[i] = 0x80202020;
                }

                if (chara_data->status_attr & CHARA_STATUS_STOP) {
                    colors[i] = 0x80202020;
                }

                if (chara_data->status_attr & CHARA_STATUS_STONE) {
                    colors[i] = 0x80202020;
                }
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SET_ACTIVE_ITEM) {
            if (common->active_set == 0 || chara == USER_CHARA_ROBO || chara == USER_CHARA_MONSTER || CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_WEAPON) {
                local_sort1(i, &num, cmds);
                continue;
            }

            if (chara == USER_CHARA_MAX || chara == USER_CHARA_MONICA) {
                if (!CheckItemEquip(chara, item_no)) {
                    local_sort1(i, &num, cmds);
                    continue;
                }

                if (MenuUserDataManPtr->SearchActiveItemTableSpace(chara, item_no) < 0) {
                    colors[i] = 0x80202020;
                }
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SPECTRUMIZE) {
            if (!item->IsSpectolTrans() || !trush_ok || spectol_ng || OmakeFlag == 1) {
                local_sort1(i, &num, cmds);
                continue;
            }

            if (space < 0 && item->GetNum() > 100) {
                colors[i] = 0x80202020;
            }
        }

        if ((cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_UNEQUIP || cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REMOVE_ACTIVE_ITEM) && space < 0) {
            colors[i] = 0x80202020;
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_EQUIP_RIDEPOD_PART) {
            if (!IsCheckParty(USER_CHARA_ROBO)) {
                local_sort1(i, &num, cmds);
                continue;
            }

            if (!robo_change) {
                colors[i] = 0x80202020;
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_VIEW_BUILD_UP) {
            if (build_num <= 0 || OmakeFlag == 1) {
                local_sort1(i, &num, cmds);
                continue;
            }

            if (build_up > 0) {
                marks[i] = 1;
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REPAIR && (!item->IsRepair() || repair_item == nullptr)) {
            colors[i] = 0x80202020;
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_GIFT_BOX_CONTENTS) {
            colors[i] = 0x80202020;
            int stackable = 0;
            int empty = 0;

            for (int k = 0; k < 3; k++) {
                int            gift_no = item->GetGiftBoxItemNo(k);
                CGameDataUsed *place = MenuUserDataManPtr->SearchSpaceUsedDataPtr(gift_no);

                if (place != nullptr && place->CheckStackRemain() > 0) {
                    stackable++;
                }

                if (gift_no <= 0) {
                    empty++;
                }
            }

            if (0 < stackable || 0 <= space) {
                colors[i] = 0x80303030;
            }

            if (empty >= 3) {
                colors[i] = 0x80202020;
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_PUT_IN_AQUARIUM) {
            if (!aquarium_item) {
                local_sort1(i, &num, cmds);
                continue;
            }

            if (!aquarium_space) {
                colors[i] = 0x80202020;
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_BOIL_FISH && !item_166) {
            local_sort1(i, &num, cmds);
            continue;
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_PRIMARY_WEAPON || cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_SECONDARY_WEAPON) {
            if (chara < 2) {
                CGameDataUsed *equip = &MenuUserParam.chara[chara]->equip[cmds[i] - (ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_PRIMARY_WEAPON)];

                if (item_no == ITEM_ID_LEVEL_UP_POWDER) {
                    if (equip->IsLevelUp() || equip->IsFishingRod()) {
                        colors[i] = 0x80202020;
                    }
                } else if (item_no != equip->GetEnableRepairItemNo()) {
                    local_sort1(i, &num, cmds);
                    i--;
                } else {
                    if (equip == nullptr) {
                        colors[i] = 0x80202020;
                    }

                    if (equip != nullptr && !equip->IsRepair()) {
                        colors[i] = 0x80202020;
                    }
                }
            } else if (chara == USER_CHARA_ROBO) {
                if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_USE_ON_SECONDARY_WEAPON) {
                    local_sort1(i, &num, cmds);
                    continue;
                }

                if (item_no == ITEM_ID_LEVEL_UP_POWDER) {
                    local_sort1(i, &num, cmds);
                    continue;
                }

                cmds[i] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REPAIR_RIDEPOD;

                if (repair_item == nullptr || !MenuUserParam.robo->parts[0].IsRepair() || !robo_member) {
                    colors[i] = 0x80202020;
                }
            } else {
                colors[i] = 0x80202020;
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_RECHARGE_RIDEPOD && (repair_item == nullptr || 1.0f <= MenuUserParam.robo->AddPoint(0.0f) ||
                                                                                           floor_flag == true)) {
            colors[i] = 0x80202020;
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_RENAME && !robo_parts) {
            colors[i] = 0x80202020;
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SET_BAIT || cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SET_LURE) {
            if (esa == nullptr) {
                colors[i] = 0x80202020;
            } else if (esa_no == item->item_no) {
                colors[i] = 0x80202020;
            } else if (0 < esa_no && MenuUserDataManPtr->SearchSpaceUsedDataPtr(esa_no) == nullptr) {
                colors[i] = 0x80202020;
            }
        }

        if ((cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REMOVE_BAIT || cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_REMOVE_LURE || cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_TAKE_BAIT || cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_TAKE_LURE) &&
            MenuUserDataManPtr->SearchSpaceUsedData(esa_no) < 0) {
            colors[i] = 0x80202020;
        }

        if ((cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_THROW_AWAY ||
             cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SPECTRUMIZE) && qol::Locked(item->item_no))
            colors[i] = 0x80202020;
        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_THROW_AWAY && (!item->IsTrush() || !trush_ok || trush_ng)) {
            local_sort1(i, &num, cmds);
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_STATUS && item->item_type == ITEM_DATA_ROBO_CORE && !robo_member) {
            local_sort1(i, &num, cmds);
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_ENABLE_RIDEPOD_VOICE) {
            if (!voice_unit) {
                local_sort1(i, &num, cmds);
                continue;
            }

            if (voice_on == true) {
                cmds[i] = ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_DISABLE_RIDEPOD_VOICE;
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_ESCAPE_DUNGEON) {
            if (GetMenuLoopType() == MENU_LOOP_TOWN) {
                colors[i] = 0x80202020;
            }

            if ((bit_ctrl & 1) || (bit_ctrl & 1)) {
                colors[i] = 0x80202020;
            }

            if (0 < MenuUserDataManPtr->GetNumStackOverBoard()) {
                colors[i] = 0x80202020;
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_BREAK_SEAL) {
            if (GetMenuLoopType() == MENU_LOOP_TOWN) {
                colors[i] = 0x80202020;
            } else {
                DNG_BATTLE_AREA *battle = menu_GetBattleAreaScene();

                if (battle != nullptr && !(battle->floor_status & DNG_FLOOR_DISABLE_MAX) && !(battle->floor_status & DNG_FLOOR_DISABLE_MONICA) &&
                    !(battle->floor_status & DNG_FLOOR_DISABLE_ITEMS)) {
                    colors[i] = 0x80202020;
                }
            }
        }

        if (cmds[i] == ITEM_MENU_COMMAND_MSG_BASE + ITEM_MENU_COMMAND_SHOW_FISH_CODE && !finny_frenzy_unlocked) {
            local_sort1(i, &num, cmds);
            continue;
        }

        i++;
    }

    return num;
}

int CMenuKeyFunc::CheckLRKey() {
    if (GamePad__2.Down(PAD_L1) != 0) {
        select_key = MENU_SELECT_KEY_L1;
    } else if (GamePad__2.Down(PAD_R1) != 0) {
        select_key = MENU_SELECT_KEY_R1;
    } else if (GamePad__2.Down(PAD_L2) != 0) {
        select_key = MENU_SELECT_KEY_L2;
    } else if (GamePad__2.Down(PAD_R2) != 0) {
        select_key = MENU_SELECT_KEY_R2;
    }

    if (key_enable == false) {
        select_key = 0;
    }

    return select_key;
}

int MenuCheckPushButton();

int ConvertCheckPushButton(int buttons) {
    if (LanguageCode != 0 && LanguageCode > 0 && (buttons & MENU_PUSH_BUTTON_TRIANGLE)) {
        buttons &= ~MENU_PUSH_BUTTON_TRIANGLE;
        buttons |= MENU_PUSH_BUTTON_CANCEL;
    }

    return buttons;
}

int CMenuKeyFunc::CheckPushButton() {
    push_button = MenuCheckPushButton();

    if (key_enable == false) {
        push_button = 0;
    }

    return push_button;
}

float CMenuKeyFunc::CheckAnalogKey(int stick, float *dir) {
    float input[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    if (stick == 0 || stick == 2) {
        input[0] = GamePad__2.GetRXf();
        input[1] = GamePad__2.GetRYf();
    }

    if (stick == 1 || stick == 2) {
        input[2] = GamePad__2.GetLXf();
        input[3] = GamePad__2.GetLYf();
    }

    if (stick == 2) {
        dir[0] = 0.5f * (input[0] + input[2]);
        dir[1] = 0.5f * (input[1] + input[3]);
    } else {
        dir[0] = input[0] + input[2];
        dir[1] = input[1] + input[3];
    }

    return 1.0f;
}

u8 CMenuKeyFunc::CheckKeyInput() {
    if (key_enable == false) {
        select_key = 0;
        push_button = 0;
    }

    if (select_key != 0) {
        key_input = true;
    }

    return key_input;
}

int CMenuKeyFunc::GetDebugInputKey(int &held, int &pressed) {
    held = 0;
    pressed = 0;

    if (GamePad__2.On2(PAD_UP) != 0) {
        held |= MENU_SELECT_KEY_UP;
    }

    if (GamePad__2.On2(PAD_DOWN) != 0) {
        held |= MENU_SELECT_KEY_DOWN;
    }

    if (GamePad__2.On2(PAD_LEFT) != 0) {
        held |= MENU_SELECT_KEY_LEFT;
    }

    if (GamePad__2.On2(PAD_RIGHT) != 0) {
        held |= MENU_SELECT_KEY_RIGHT;
    }

    if (GamePad__2.On2(PAD_L1) != 0) {
        held |= MENU_SELECT_KEY_L1;
    } else if (GamePad__2.On2(PAD_R1) != 0) {
        held |= MENU_SELECT_KEY_R1;
    } else if (GamePad__2.On2(PAD_L2) != 0) {
        held |= MENU_SELECT_KEY_L2;
    } else if (GamePad__2.On2(PAD_R2) != 0) {
        held |= MENU_SELECT_KEY_R2;
    }

    if (GamePad__2.Down2(PAD_CIRCLE) != 0) {
        pressed = MENU_PUSH_BUTTON_DECIDE;
    } else if (GamePad__2.Down2(PAD_CROSS) != 0) {
        pressed = MENU_PUSH_BUTTON_CANCEL;
    } else if (GamePad__2.Down2(PAD_TRIANGLE) != 0) {
        pressed = MENU_PUSH_BUTTON_TRIANGLE;
    } else if (GamePad__2.Down2(PAD_SQUARE) != 0) {
        pressed = MENU_PUSH_BUTTON_SQUARE;
    } else if (GamePad__2.Down2(PAD_SELECT) != 0) {
        pressed = MENU_PUSH_BUTTON_SELECT;
    } else if (GamePad__2.Down2(PAD_START) != 0) {
        pressed = MENU_PUSH_BUTTON_START;
    }

    return 1;
}

int CMenuKeyFunc::MenuSwapItem(CGameDataUsed *item, MENU_SWAPITEM_INFO *swap, int quantity, bool flag) {
    if (item == nullptr) {
        return 0;
    }

    int result = MenuDataSwap(item, &have_item, quantity);

    if (have_swap.flag == 0) {
        have_swap.flag = swap->flag;
        have_swap.type = swap->type;
        have_swap.no = swap->no;
        have_swap.chara = swap->chara;
        have_swap.flag = true;
    }

    if (have_item.item_no <= 0) {
        SetHaveItemInfo(0, 1);
        have_swap.flag = false;
    } else {
        SetHaveItemInfo(1, 1);
    }

    if (item->item_no <= 0) {
        item->Init();
    }

    return result;
}

CGameDataUsed *GetGameDataUsedForSWAPINFO(MENU_SWAPITEM_INFO *info) {
    if (!info) return nullptr;
    switch (info->type) {
        case MENU_SWAP_TYPE_ACTIVE_ESA: return MenuUserDataManPtr->GetActiveEsa();
        case MENU_SWAP_TYPE_ITEM_BOARD:
        case MENU_SWAP_TYPE_INVENT_ITEM:
        case MENU_SWAP_TYPE_UNK_9: return BagPlace(info->no);
        case MENU_SWAP_TYPE_ACTIVE_ITEM: return EquipmentPlace(info->chara, MENU_MOVE_LIST_ACTIVE_ITEM, info->no);
        case MENU_SWAP_TYPE_EQUIP: return info->chara == USER_CHARA_ROBO ? nullptr : EquipmentPlace(info->chara, MENU_MOVE_LIST_EQUIP, info->no);
        case MENU_SWAP_TYPE_ROBO_PART: return EquipmentPlace(USER_CHARA_ROBO, MENU_MOVE_LIST_EQUIP, info->no);
        default: return nullptr;
    }
}

int CMenuKeyFunc::ReturnItemMenu(int hide) {
    if (have_item.item_no <= 0) {
        return 0;
    }

    CGameDataUsed *target = GetGameDataUsedForSWAPINFO(&have_swap);

    if (target == nullptr) {
        return 0;
    }

    CUserDataManager *manager = GetUserDataMan();

    if (have_swap.type == MENU_SWAP_TYPE_ACTIVE_ITEM) {
        CDataCommon *common = GameItemDataManage.GetCommonData(have_item.item_no);

        if (common != nullptr && common->active_set == 0) {
            have_swap.type = MENU_SWAP_TYPE_ITEM_BOARD;
            have_swap.no = manager->SearchSpaceUsedData();

            if (have_swap.no < 0) {
                return 0;
            }

            target = GetGameDataUsedForSWAPINFO(&have_swap);
            if (!target) return 0;
        }
    }

    int result = MenuDataSwap(target, &have_item, have_item.GetNum());

    if (have_item.item_no <= 0 || have_item.used_type == USED_ITEM_TYPE_NONE) {
        InitHaveData();
    }

    if (have_item.item_no <= 0) {
        SetHaveItemInfo(0, 1);
    } else {
        SetHaveItemInfo(1, 1);
    }

    if (hide != 0) {
        SetHaveItemInfo(0, 1);

        if (have_item.item_no > 0) {
            return_item = true;
        }
    }

    return result;
}

void CMenuKeyFunc::InitHaveData() {
    have_item.Init();
    have_swap.Set(MENU_SWAP_TYPE_NONE, 0, -1, 0);
    SetHaveItemInfo(0, 1);
}

void CMenuKeyFunc::SetHaveItemInfo(int visible, int detail) {
    u8 shown = (visible != 0);
    have_shadow->draw_flag = shown;
    have_icon->draw_flag = shown;
    have_num->draw_flag = shown;
    have_shadow->etc_info[0] = 0;
    have_icon->etc_info[0] = 0;
    int held_item_no = have_item.item_no;
    have_icon->etc_info[1] = held_item_no;
    have_shadow->etc_info[1] = held_item_no;
    have_icon->rgba[0] = 0x80;
    have_icon->rgba[1] = 0x80;
    have_icon->rgba[2] = 0x80;

    if (detail) {
        if (have_shadow->etc_info[1] == ITEM_ID_SPECTOL) {
            have_icon->etc_info[2] = have_item.GetSpectolNo();
            Func_MenuItemIconSetEffectOne(have_icon);
        } else if (have_shadow->etc_info[1] == ITEM_ID_BOILED_FISH) {
            have_icon->etc_info[2] = have_item.data.item.num;
        }
    }

    have_icon->item_flag = 0;

    if (CheckBuildUp(&have_item, nullptr, nullptr, nullptr)) {
        have_icon->item_flag |= MENU_ITEM_ICON_BUILD_UP;
    }

    have_num->etc_info[2] = 1;

    if (have_item.CheckTypeEnableStack()) {
        have_num->etc_info[1] = have_item.GetNum();
        have_num->rgba[0] = 0x80;
        have_num->rgba[1] = 0x80;
        have_num->rgba[2] = 0x80;

        if (have_icon->etc_info[1] == ITEM_ID_MEDAL_HOLDER) {
            have_num->etc_info[1] = GetUserDataMan()->yarikomi_medal;
            have_num->etc_info[2] = 0;
            have_num->rgba[0] = 0xA4;
            have_num->rgba[1] = 0xA4;
            have_num->rgba[2] = 0x40;
        }
    } else {
        have_num->etc_info[1] = 0;
    }
}

void CMenuKeyFunc::FadeOutMenuBGMVol(int step, int volume) {
    if (bgm_fading == false) {
        bgm_vol = MenuMainScene->GetVolBGM();
    }

    bgm_step = step;
    bgm_target = volume;

    if (bgm_target < 0) {
        bgm_target = 0;
    }

    bgm_fading = true;
}

void CMenuKeyFunc::FadeInMenuBGMVol(int step) {
    bgm_step = step;
    bgm_target = bgm_vol;
    bgm_fading = true;
}

short CMenuKeyFunc::StepMenuBGM() {
    int volume = {};

    if (bgm_fading == true) {
        volume = MenuMainScene->GetVolBGM();
        volume += bgm_step;

        if (volume < bgm_target && bgm_step < 0) {
            volume = bgm_target;
        }

        if (bgm_vol < volume && bgm_step > 0) {
            volume = bgm_vol;
        }

        MenuMainScene->SetVolBGM(volume);

        if (volume == bgm_target) {
            bgm_fading = false;
        }
    }

    return bgm_fading;
}

void CheckEnableHaveItemNum() {
    auto &user = *GetUserDataMan();
    const auto counts = dc2::gameplay::CarriedCounts(user);
    auto full = [&](int id) {
        const auto it = counts.find(id);
        if (it == counts.end()) return false;
        const auto *common = GetCommonItemData(id);
        return common && it->second >= common->max_num;
    };
    for (int i = 0; i < BagSlots; ++i)
        menu_limmit_displayflag[i] = full(user.used_data[i].item_no);
    for (int i = 0; i < USER_CHARA_ROBO; ++i)
        for (int j = 0; j < 3; ++j)
            menu_chara_activeItem_limmit_check[i][j] = full(user.chara_data[i].active_item[j].item_no);
}

/**
 *
 * Positions the equipment preview camera around a character or its selected part.
 *
 */
void MenuEquipCameraSetEnv(CActionChara *chara, mgCCamera *camera, int type, int index) {
    mgCFrame *frame = {};
    char     *focus_name = {};
    bool      is_special = {};

    if (camera == nullptr || chara == nullptr) {
        return;
    }

    is_special = false;

    if (index == 10) {
        is_special = true;
    }

    if (type < 0 || type >= 3 || index < 0 || index > 3) {
        type = 3;
        index = 0;
    }

    focus_name = focusnametbl[type * 4 + index];

    if (is_special) {
        focus_name = focusnametbl[type * 4 + 3];
    }

    frame = nullptr;

    if (focus_name[0] != '\0') {
        frame = chara->SearchObject(focus_name);
    }

    if (frame == nullptr) {
        MenuCamInit(5.0f);
        return;
    }

    float position[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float offset[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    char  name[0x20];
    float table[4];
    frame->GetWorldPosition(position, offset);
    std::snprintf(name, sizeof(name), "test%d%d", type, index);
    MenuPosData->GetEtcTbl2Value(name, table, 3);
    sceVu0AddVector(position, position, table);
    std::memmove(MenuDrawEnv->ref, position, sizeof(float) * 4);
    std::snprintf(name, sizeof(name), "ttest%d%d", type, index);
    MenuPosData->GetEtcTbl2Value(name, table, 3);
    sceVu0AddVector(position, position, table);
    std::memmove(MenuDrawEnv->pos, position, sizeof(float) * 4);
    MenuDrawEnv->speed = 7.0f;
}

/**
 *
 * Updates the weapon status forms for the selected inventory item.
 *
 */
void MenuPosFormValueSetWeapon(CGameDataUsed *item) {
    if (item != nullptr && item->item_no > 0) {
        s16 type = item->used_type;

        if (type != USED_ITEM_TYPE_ITEM && type != USED_ITEM_TYPE_COSTUME && type != USED_ITEM_TYPE_GIFT_BOX &&
            type != USED_ITEM_TYPE_ATTACH) {
            CMenuPosDataForm *form = {};
            int               fusion_point = 0;
            form = CMenuItemInfoPt->view_form[2];
            float rates[2] = {0.0f, 0.0f};
            s16   values[12] = {0};
            float max = 0.0f;
            float now = 0.0f;

            if (type == USED_ITEM_TYPE_WEAPON) {
                WEAPON_USED *weapon = &item->data.weapon;
                max = weapon->whp.max;
                now = weapon->whp.now;
                rates[0] = weapon->whp.GetRate();
                rates[1] = weapon->abs.GetRate();
                fusion_point = weapon->fusion_point;
            } else if (type == USED_ITEM_TYPE_ROBO_PART) {
                ROBOPART_USED *robo_part = &item->data.robopart;
                max = robo_part->whp.max;
                now = robo_part->whp.now;
                rates[0] = robo_part->whp.GetRate();
            }

            item->GetStatusParam(values, MenuMainScene->time);
            MENUFORMPARTS_TYPE *part = form->GetPartInfo("hp_bar");

            if (part != nullptr) {
                part->w = static_cast<int>(94.0f * rates[0]);
                part->draw_flag = true;
            }

            dc2::text::SetMenuValue(*form, "hp0", GetDispVolumeForFloat(now), dc2::text::MenuValueStyle::Gauge);
            dc2::text::SetMenuValue(*form, "hp1", static_cast<int>(max), dc2::text::MenuValueStyle::Gauge);
            form->SetPartDrawFlag("hpbgfil", true);
            form->SetPartDrawFlag("hpbar", true);
            form->SetPartDrawFlag("hp0", true);
            form->SetPartDrawFlag("hp1", true);
            form->SetPartDrawFlag("slu", true);
            part = form->GetPartInfo("abs_bar");

            if (part != nullptr) {
                part->w = static_cast<int>(94.0f * rates[1]);
            }

            form->SetNumber(WepStatusInfoStatusVolStrTable[0], values[0]);
            form->SetNumber(WepStatusInfoStatusVolStrTable[1], values[1]);

            for (int i = 0; i < 8; i++) {
                form->SetNumber(WepStatusInfoStatusVolStrTable[i + 2], values[i + 2]);
            }

            form->SetNumber("funum", fusion_point);
        }
    }
}

void MenuFormUpdataAttachInfo(CMenuPosDataForm *form, CGameDataUsed *item, int item_no, int reset, s16 *before) {
    s16 param[10];
    int raised[10];
    int i = {};

    if (form == nullptr || item == nullptr) {
        return;
    }

    s16 type = item->used_type;

    if (type == USED_ITEM_TYPE_ATTACH || type == USED_ITEM_TYPE_WEAPON) {
        form->SetAction("\x92\x86\x82\xD6");

        /**
         *
         * Pulse counter of the attachment information display.
         *
         */
        static s8 count_time = 0;

        count_time++;

        if (count_time > 59) {
            count_time = 0;
        }

        if (reset) {
            count_time = 0;
        }

        item->GetStatusParam(param);

        for (i = 0; i < 10; i++) {
            raised[i] = 0;

            if (before == nullptr) {
                if (0 < param[i]) {
                    raised[i] = 1;
                }
            } else {
                if (0 < before[i] && 0 < param[i]) {
                    raised[i] = 1;
                }

                if (count_time >= PAL_TIMING(25, 30)) {
                    raised[i] = 0;
                }
            }
        }

        form->SetPartDrawFlag(WepStatusInfoStatusVolStrTable[0], true);
        form->SetPartDrawFlag("\x81\x48", false);

        if (static_cast<s8>(item->data.attach.spectol_type) == SPECTOL_TYPE_WEAPON) {
            form->SetPartDrawFlag("\x81\x48", true);
            form->SetPartDrawFlag(WepStatusInfoStatusVolStrTable[0], false);
        }

        for (i = 0; i < 10; i++) {
            char *vol_name = WepStatusInfoStatusVolStrTable[i];
            form->SetNumber(vol_name, param[i]);

            if (before != nullptr && raised[i] == 0) {
                form->SetNumber(vol_name, param[i] - before[i]);
            }

            form->SetPartRGBA(WepStatusInfoStrTable[i], MENU_FUSION_COLOR_NORMAL, MENU_FUSION_COLOR_NORMAL, MENU_FUSION_COLOR_NORMAL, 0x80);
            form->SetPartRGBA(vol_name, MENU_FUSION_COLOR_NORMAL, MENU_FUSION_COLOR_NORMAL, MENU_FUSION_COLOR_NORMAL, 0x80);

            if (raised[i]) {
                form->SetPartRGBA(WepStatusInfoStrTable[i], MENU_FUSION_COLOR_RAISED_R, MENU_FUSION_COLOR_RAISED_G, MENU_FUSION_COLOR_RAISED_B, 0x80);
                form->SetPartRGBA(vol_name, MENU_FUSION_COLOR_RAISED_R, MENU_FUSION_COLOR_RAISED_G, MENU_FUSION_COLOR_RAISED_B, 0x80);
            }
        }

        MENUFORMPARTS_TYPE *part = form->GetPartInfo("item");

        if (part != nullptr) {
            part->draw_flag = true;
            part->etc_info[0] = 0;

            if (item_no == ITEM_ID_SPECTOL) {
                part->draw_flag = false;
            } else {
                part->etc_info[1] = item_no;
                part->etc_info[2] = 0;
            }
        }
    }
}

/**
 *
 * Updates the fishing rod status form for the selected item.
 *
 */
void MenuPosFormValueSetFishingRod(CGameDataUsed *item) {
    int               values[8];
    char              name[0x20];
    CMenuPosDataForm *form = {};
    int               i = {};
    WEAPON_USED      *rod = {};

    if (item != nullptr && item->IsFishingRod() != 0) {
        rod = &item->data.weapon;
        i = 0;
        form = CMenuItemInfoPt->view_form[5];
        values[0] = item->data.weapon.attribute[0];
        values[1] = item->data.weapon.attribute[1];
        values[2] = item->data.weapon.attribute[2];
        values[3] = item->data.weapon.attribute[3];
        values[4] = item->data.weapon.attribute[4];

        do {
            std::snprintf(name, sizeof(name), "fps%d", i);
            form->SetNumber(name, values[i]);
            i += 1;
        } while (i < 5);

        form->SetNumber("funum", rod->fusion_point);
    }
}

void CMenuItemInfo::Initialize() {
    int i = {};

    view_mode = MENU_ITEM_VIEW_MAX;
    active_chara_view_mode = MENU_ITEM_VIEW_MAX;
    sub_view = 0;
    view_chara = 0;
    load_item_no = 0;
    load_item_no = 2;
    mos_id = MenuUserDataManPtr->monster_id;
    view_weapon = nullptr;
    unk_F8 = 0;
    SetEquipListNo(4);
    load_weapon_no = 0;
    repair_running = false;
    effect_pos = false;
    sub_menu = MENU_ITEM_SUB_MENU_NONE;
    next_sub_menu = MENU_ITEM_SUB_MENU_NONE;
    build_up_chara = nullptr;
    build_loading = false;
    reset_cursor_pos = false;
    sound_load = false;
    opened = false;
    mode = MENU_ASK_MODE_OPEN;
    step = 0;
    item_consumed = false;
    equipped_model_no = -1;
    chara_reload = false;
    sound_loaded = false;

    for (i = 0; i < 8; i++) {
        equip_flag[i] = 0;
        equip_list[i] = 0;
    }

    viewing_weapon = false;
}

void CMenuItemInfo::SetEquipListNo(int list_no) {
    if (list_no < 2) {
        CHARA_DATA *chara = MenuUserParam.chara[list_no];
        equip_list[0] = chara->equip[0].item_no;
        equip_list[1] = chara->equip[1].item_no;
        equip_list[2] = chara->equip[2].item_no;
        equip_list[3] = chara->equip[3].item_no;
        equip_list[4] = chara->equip[4].item_no;
    } else if (list_no == USER_CHARA_ROBO) {
        equip_list[0] = MenuUserParam.robo->parts[0].item_no;
        equip_list[1] = MenuUserParam.robo->parts[1].item_no;
        equip_list[2] = MenuUserParam.robo->parts[2].item_no;
        equip_list[3] = MenuUserParam.robo->parts[3].item_no;
        equip_list[4] = MenuUserParam.chara[0]->equip[CHARA_EQUIP_CLOTHES].item_no;
        equip_list[5] = MenuUserParam.chara[0]->equip[CHARA_EQUIP_HEAD].item_no;
    } else {
        equip_list[0] = equip_list[1] = equip_list[2] = equip_list[3] = 0;
    }
}

int CMenuItemInfo::CheckEquipListNo(int check) {
    int            chara = GetActiveCharaNo();
    int            changed = false;
    CGameDataUsed *equip = {};
    int            i = {};

    if (chara < 2) {
        equip = MenuUserParam.chara[chara]->equip;

        if (check == 0) {
            for (i = 0; i < 2; equip++, i++) {
                if (equip_flag[i] || equip_list[i] != equip->item_no) {
                    changed = true;
                    equip_flag[i] = true;
                }
            }
        } else if (check == 1) {
            for (i = 0; i < 5; equip++, i++) {
                if (equip_flag[i] || equip_list[i] != equip->item_no) {
                    changed = true;
                    equip_flag[i] = true;
                }
            }
        }

        if (chara == USER_CHARA_MONICA && equip_flag[0]) {
            CBattleCharaInfo *info = GetBattleCharaInfo();

            if (info != nullptr) {
                info->ClearMagicSwordPow();
            }
        }
    } else if (chara == USER_CHARA_ROBO) {
        CGameDataUsed *part = MenuUserParam.robo->parts;

        for (int i = 0; i < 4; part++, i++) {
            if (equip_flag[i] || equip_list[i] != part->item_no) {
                changed = true;
                equip_flag[i] = true;
            }
        }

        if (equip_flag[4] || Ident(MenuUserParam.chara[0]->equip[CHARA_EQUIP_CLOTHES].item_no) != equip_list[4]) {
            changed = true;
            equip_flag[4] = true;
        }

        if (equip_flag[5] || Ident(MenuUserParam.chara[0]->equip[CHARA_EQUIP_HEAD].item_no) != equip_list[5]) {
            changed = true;
            equip_flag[5] = true;
        }
    }

    return changed;
}

int CMenuItemInfo::CheckSoundLoad() {
    sound_loaded = false;
    int chara_no = GetActiveCharaNo();

    if (GetMenuLoopType() == MENU_LOOP_TOWN) {
        return 0;
    }

    if (sound_load != 0) {
        MenuCharaSoundLoad(&MenuCharaLoadStack, chara_no, 1);
        sound_loaded = true;
        return 1;
    }

    return 0;
}

CGameDataUsed *CMenuItemInfo::SearchNowPosItemExist() {
    const int cursor = MenuCommonInfo->cursor;
    CGameDataUsed *item = nullptr;

    if (key_arg_no == ITEM_MENU_PANEL_BAG) {
        item = BagPlace(cursor);

        if (menu_debug_flag != 0) {
            debug_item.Init();
            MenuUserDataManPtr->CopyGameData(&debug_item, debug_item_no);
            item = &debug_item;
        }
    } else if (key_arg_no == ITEM_MENU_PANEL_ACTIVE_ITEMS) {
        item = EquipmentPlace(sub_view, MENU_MOVE_LIST_ACTIVE_ITEM, cursor);
    } else if (key_arg_no == ITEM_MENU_PANEL_EQUIPMENT) {
        if (cursor < 2) item = EquipmentPlace(sub_view, MENU_MOVE_LIST_EQUIP, cursor);
    } else if (key_arg_no == ITEM_MENU_PANEL_RIDEPOD_PARTS) {
        if (cursor >= 0 && cursor < RidepodRowCount) item = EquipmentPlace(USER_CHARA_ROBO, MENU_MOVE_LIST_EQUIP, RidepodRows[cursor]);
    } else if (key_arg_no == ITEM_MENU_PANEL_WEAPON) {
        item = view_weapon;
    } else if (key_arg_no == ITEM_MENU_PANEL_FISHING_ROD) {
        item = view_weapon;
    } else if (key_arg_no == ITEM_MENU_PANEL_FISHING_BAIT) {
        item = MenuUserDataManPtr->GetActiveEsa();
    }

    return item;
}

void CMenuItemInfo::IsCancelNoneLoadItem() {
    MENU_SWAPITEM_INFO swap{};
    swap.Set(MENU_SWAP_TYPE_NONE, 0, -1, 0);
    dc2::memory::CopyTrackedBytes(&swap, &MenuCommonInfo->have_swap, sizeof(swap));
    swap.flag = 0;
    CGameDataUsed *target = GetGameDataUsedForSWAPINFO(&swap);
    if (!target) return;
    CGameDataUsed  previous_item;
    CGameDataUsed  carried_item;
    previous_item.CopyGameData(target);
    carried_item.CopyGameData(&MenuCommonInfo->have_item);
    CheckViewWeaponStatus(1);
    int result = MenuCommonInfo->ReturnItemMenu(1);

    if (0 < result) {
        target->CopyGameData(&previous_item);
        MenuCommonInfo->have_item.CopyGameData(&carried_item);
        int equipped = false;

        if ((view_mode == MENU_ITEM_VIEW_MAX && swap.chara == USER_CHARA_MAX) ||
            (view_mode == MENU_ITEM_VIEW_MONICA && swap.chara == USER_CHARA_MONICA) ||
            (view_mode == MENU_ITEM_VIEW_ROBO && load_item_no == swap.chara)) {
            equipped = true;
        }

        int movement[2][4];

        if (ExchangeItemInfoMake(&swap, movement, 0, equipped) != 0) {
            CommonSetMoveItemClass(movement);
        }

        MenuSePlay(menu_item_swap_sndtbl[result]);
    } else {
        ReturnActiveCharaViewMode(0);
        MenuSePlay(SYSTEM_SE_CANCEL);
    }
}

int CMenuItemInfo::IsCancelLoadItem() {
    int result = 1;

    if (GetItemDataType(MenuCommonInfo->have_item.item_no) == ITEM_DATA_NONE) {
        if (ReturnActiveCharaViewMode(0) == 0) {
            result = 2;
        }

        MenuSePlay(SYSTEM_SE_CANCEL);
    } else {
        MENU_SWAPITEM_INFO *source = &MenuCommonInfo->have_swap;
        int                 needs_load = false;
        int                 ridepod = false;

        if (source->type == MENU_SWAP_TYPE_EQUIP || source->type == MENU_SWAP_TYPE_ROBO_PART) {
            needs_load = true;
        }

        int slot = source->no;

        if (source->type == MENU_SWAP_TYPE_ROBO_PART) {
            ridepod = true;
        }

        MENU_SWAPITEM_INFO swap{};
        swap.Set(MENU_SWAP_TYPE_NONE, 0, -1, 0);
        dc2::memory::CopyTrackedBytes(&swap, &MenuCommonInfo->have_swap, sizeof(swap));
        swap.flag = 0;
        CGameDataUsed *target = GetGameDataUsedForSWAPINFO(&swap);
        if (!target) return 0;
        CGameDataUsed  previous_item;
        CGameDataUsed  carried_item;
        previous_item.CopyGameData(target);
        carried_item.CopyGameData(&MenuCommonInfo->have_item);
        CheckViewWeaponStatus(1);

        if (0 < MenuCommonInfo->ReturnItemMenu(1)) {
            CheckLoadItemNo();
            MenuCommonInfo->SetHaveItemInfo(0, 1);
            target->CopyGameData(&previous_item);
            MenuCommonInfo->have_item.CopyGameData(&carried_item);

            if (needs_load != 0) {
                MenuLoadInfo.load_all = false;

                if (ridepod == false) {
                    CheckLoadInfo(sub_view);
                    MenuLoadInfo.request_phase = ConvertCharaLoadDataPhase(sub_view, slot);
                    MenuLoadInfo.load_phase = MenuLoadInfo.request_phase;
                } else if (ridepod == true) {
                    CheckLoadInfo(USER_CHARA_ROBO);
                    MenuLoadInfo.request_phase = ConvertCharaLoadDataPhase(USER_CHARA_ROBO, slot);
                }

                ModelReadStart(view_mode, 0, 1);
                MenuSePlay(SYSTEM_SE_EQUIP);
            } else {
                MenuSePlay(SYSTEM_SE_ITEM_RETURN);
            }

            int equipped = false;

            if ((view_mode == MENU_ITEM_VIEW_MAX && swap.chara == USER_CHARA_MAX) ||
                (view_mode == MENU_ITEM_VIEW_MONICA && swap.chara == USER_CHARA_MONICA) ||
                (view_mode == MENU_ITEM_VIEW_ROBO && load_item_no == swap.chara)) {
                equipped = true;
            }

            int movement[2][4];

            if (ExchangeItemInfoMake(&swap, movement, 0, equipped) != 0) {
                CommonSetMoveItemClass(movement);
            }

            result = 3;
        }
    }

    return result;
}

void CMenuItemInfo::SaveViewWeaponStatus() {
    int            mode_now = {};
    CGameDataUsed *cursor_item = {};

    view_weapon_flag = false;
    mode_now = view_mode;

    if ((mode_now == MENU_ITEM_VIEW_WEAPON) || (mode_now == MENU_ITEM_VIEW_FISHING_ROD)) {
        cursor_item = SearchNowPosItemExist();

        if (cursor_item == view_weapon) {
            OldViewWep = cursor_item;
            NewViewWep = (&MenuCommonInfo->have_item);

            if (key_arg_no == ITEM_MENU_PANEL_WEAPON) {
                NewViewWep = view_weapon;
            }

            view_weapon_flag = true;
        }

        CGameDataUsed *have_data = (&MenuCommonInfo->have_item);

        if (have_data == view_weapon) {
            OldViewWep = have_data;
            view_weapon_flag = true;
            NewViewWep = cursor_item;
        }
    }
}

void CMenuItemInfo::CheckViewWeaponStatus(int revert) {
    if (view_weapon_flag != 0) {
        if (revert == 0) {
            view_weapon = NewViewWep;
            return;
        }

        if (&MenuCommonInfo->have_item == view_weapon) {
            view_weapon = GetGameDataUsedForSWAPINFO(&MenuCommonInfo->have_swap);
        }
    }
}

int CMenuItemInfo::ReturnActiveCharaViewMode(int mode) {
    int active_character = GetActiveCharaNo();

    if ((view_mode == MENU_ITEM_VIEW_MAX && active_character == 0) ||
        (view_mode == MENU_ITEM_VIEW_MONICA && active_character == 1) ||
        (view_mode != MENU_ITEM_VIEW_MAX && view_mode == active_chara_view_mode)) {
        return 0;
    }

    if (active_chara_view_mode == MENU_ITEM_VIEW_MAX || active_chara_view_mode == MENU_ITEM_VIEW_MONICA) {
        sub_view = active_character;
    }

    if (active_chara_view_mode == MENU_ITEM_VIEW_ROBO) {
        MenuActionChara[5]->Initialize(nullptr);
    }

    MenuCommonInfo->cursor = 0;
    key_arg_no = menuitem_initmenumode[active_character];
    view_mode = active_chara_view_mode;
    MenuLoadInfo.load_all = true;
    MenuLoadInfo.load_phase = 0;
    MenuLoadInfo.request_phase = -1;
    CheckLoadInfo(active_character);
    MenuLoadInfo.update_scene = true;
    MenuMemoryAdjust(&MenuItemMemory, &MenuCharaLoadStack, MenuActionCharaBuffer, active_character);
    ModelReadStart(view_mode, 1, 1);
    return 1;
}

void CMenuItemInfo::NextModeBuildUpInfo(CGameDataUsed *weapon) {
    char                *names[4];
    BUILDUP_WEAPON_INFO *info = &BuildUpWeaponInfo;
    info->weapon = weapon;
    info->build_up = CheckBuildUp(info->weapon, &info->select_num, info->weapon_no, info->enable);

    if (info->select_num <= 0) {
        MenuSePlay(SYSTEM_SE_CANCEL);
        return;
    }

    info->mode = 1;
    info->monster_mode = 0;
    info->select_no = 0;
    char    *hatena = GetHatena();
    CDC2Mes *msg = MenuDCMsg[6];
    msg->MsgPreset(2);
    msg->fuchi = 5;
    names[0] = GetItemMessage(info->weapon->item_no);

    for (int i = 0; i < info->select_num; i++) {
        int weapon_no = info->weapon_no[i];
        info->weapon_data[i] = GetWeaponInfoData(weapon_no);
        msg->SetItemMes(i + 1, weapon_no);
        names[i + 1] = GetItemMessage(weapon_no);

        if (!info->enable[i]) {
            names[i + 1] = hatena;
            msg->SetItemMes(i + 1, 0);
        }
    }

    msg->SetMsgItemNo(names, info->select_num + 1);
    msg->MakeMsg(0xB5);
    msg->StepMsg();
    mode = MENU_ASK_MODE_EXTEND;
    step = 0;
    ask_para.ask_mode = MENU_ITEM_EXTEND_BUILD_UP;

    if (MenuCommonInfo->cursor_form != nullptr) {
        MenuCommonInfo->cursor_form->draw_flag = true;
    }

    MenuSePlay(SYSTEM_SE_DECIDE);
}

int CMenuItemInfo::EquipDirect(int chara, CGameDataUsed *item, int &slot) {
    if (!item || chara < 0 || chara > USER_CHARA_ROBO) return 0;
    int            who = {};
    int            robo_slot4 = {};
    s16            item_no = item->item_no;
    int            status = {};
    int            robo_slot2 = {};
    int            data_type = GetItemDataType(item_no);
    CGameDataUsed *target = nullptr;

    if (item->IsFishingRod() && !CheckFishCondition()) {
        return 0;
    }

    who = IsItemtypeWhoisEquip(item_no, &slot);
    status = MenuUserDataManPtr->GetCharaStatusAttirbute(chara);

    if ((status & CHARA_STATUS_CURSE) || (status & CHARA_STATUS_STOP) || (status & CHARA_STATUS_STONE)) {
        return 0;
    }

    robo_slot4 = false;
    robo_slot2 = false;

    if (view_mode == MENU_ITEM_VIEW_ROBO && data_type == 5) {
        robo_slot4 = true;
    }

    if (view_mode == MENU_ITEM_VIEW_ROBO && data_type == 6) {
        robo_slot2 = true;
    }

    if (view_mode == MENU_ITEM_VIEW_MAX && who != USER_CHARA_MAX) {
        slot = -1;
    }

    if (view_mode == MENU_ITEM_VIEW_MONICA && who != USER_CHARA_MONICA) {
        slot = -1;
    }

    if (view_mode == MENU_ITEM_VIEW_ROBO) {
        if (who != USER_CHARA_ROBO) {
            slot = -1;
        }

        if (robo_slot4 == true) {
            chara = 0;
            slot = 4;
        }

        if (robo_slot2 == true) {
            chara = 0;
            slot = 2;
        }
    }

    if (slot < 0) {
        return 0;
    }

    MENU_SWAPITEM_INFO swap{};
    // Clothing selected on the Ridepod page still belongs to Max.
    target = EquipmentPlace(chara, MENU_MOVE_LIST_EQUIP, slot);
    if (!target) return 0;
    if (chara == USER_CHARA_ROBO && !IsEnableChangeRoboParts(&MenuCommonInfo->have_item)) return 0;
    swap.Set(chara == USER_CHARA_ROBO ? MENU_SWAP_TYPE_ROBO_PART : MENU_SWAP_TYPE_EQUIP, slot, chara, 0);
    if (robo_slot4 || robo_slot2) slot = 1;

    return MenuCommonInfo->MenuSwapItem(target, &swap, 1, true) != 0;
}

void CMenuItemInfo::CheckLoadInfo(int chara) {
    if (CheckEquipListNo(1) && chara == GetActiveCharaNo()) {
        MenuLoadInfo.update_scene = true;

        if (chara == USER_CHARA_MAX || chara == USER_CHARA_MONICA) {
            s16 weapon_no = MenuUserParam.chara[GetActiveCharaNo()]->equip[1].item_no;

            if (load_weapon_no != weapon_no) {
                sound_load = true;
            }
        }

        if (chara == USER_CHARA_ROBO && load_weapon_no != MenuUserParam.robo->parts[0].item_no) {
            sound_load = true;
        }
    } else {
        MenuLoadInfo.update_scene = false;
    }
}

int CMenuItemInfo::ItemCmdAfter(int cmd_ret, ITEMCMD_RET_PARA *ret) {
    /**
     *
     * Scripts naming the status that keeps a character from changing equipment, by ITEMCMD_RET_PARA::detail.
     *
     */
    static char *exename[4] = {nullptr, "\x8E\xF4\x82\xA2", "\x92\xE2\x8E\x7E", "\x90\xCE\x89\xBB"};

    switch (step) {
        case 0: {
            if (ret->menu_cmd < -1) {
                break;
            }

            int mes_no = ask_para.mes_no;
            MenuSePlay(ret->se_no);
            mgCMemory *load_stack = &MenuCharaLoadStack;
            int        cursor = MenuCommonInfo->cursor;

            switch (ret->menu_cmd) {
                case ITEM_MENU_COMMAND_THROW_AWAY:
                    SetPreCmdTrush(this, mes_no, ask_para.item, MenuMesForm[mes_no]);

                    if (MenuCommonInfo->cursor_form != nullptr) {
                        MenuCommonInfo->cursor_form->draw_flag = false;
                    }

                    break;
                case ITEM_MENU_COMMAND_EQUIP:
                    if (MenuItemCmdRet.result < 0) {
                        if (MenuItemCmdRet.detail > 0) {
                            ExeScript(exename[MenuItemCmdRet.detail]);
                            step = 1;
                        }

                        break;
                    }

                    if (view_mode == MENU_ITEM_VIEW_WEAPON || view_mode == MENU_ITEM_VIEW_FISHING_ROD) {
                        view_chara = view_weapon->item_no;

                        if (view_chara == ITEM_ID_FISHING_ROD || view_chara == ITEM_ID_LURE_ROD) {
                            view_mode = MENU_ITEM_VIEW_FISHING_ROD;
                        } else {
                            view_mode = MENU_ITEM_VIEW_WEAPON;
                        }

                        ModelReadStart(view_mode, 1, 1);
                    }

                    if ((view_mode == MENU_ITEM_VIEW_MAX && ret->chara == USER_CHARA_MAX) || (view_mode == MENU_ITEM_VIEW_MONICA && ret->chara == USER_CHARA_MONICA)) {
                        CheckLoadInfo(ret->chara);
                        MenuLoadInfo.request_phase = ConvertCharaLoadDataPhase(sub_view, ret->result);
                        MenuLoadInfo.load_phase = MenuLoadInfo.request_phase;
                        MenuLoadInfo.load_all = false;
                        ModelReadStart(view_mode, 1, 1);
                        GameDataSwap(ret->item2, ask_para.item, 0);
                        int movement[2][4] = {
                            {MENU_MOVE_PLACE_CHARA, 0, MENU_MOVE_LIST_EQUIP, 0},
                            {MENU_MOVE_PLACE_BAG,   0, 0,                    0}
                        };
                        movement[0][1] = ret->chara;
                        movement[0][3] = ret->result;
                        movement[1][3] = cursor;
                        CommonSetMoveItemClass(movement);
                        SetEquipListNo(GetActiveCharaNo());
                    }

                    if (view_mode == MENU_ITEM_VIEW_ROBO && ret->chara == USER_CHARA_MAX &&
                        (ask_para.item->item_type == 5 || ask_para.item->item_type == 6)) {
                        CheckLoadInfo(USER_CHARA_ROBO);
                        MenuLoadInfo.request_phase = 2;
                        MenuLoadInfo.load_phase = 2;
                        MenuLoadInfo.load_all = false;
                        ModelReadStart(view_mode, 1, 1);
                    }

                    break;
                case ITEM_MENU_COMMAND_EQUIP_RIDEPOD_PART:
                    if (ret->se_no == SYSTEM_SE_CANCEL || ret->se_no == SYSTEM_SE_DENIED) {
                        if (MenuItemCommand_RoboPackBreakFlag == 1) {
                            // Says that the ridepod lacks the capacity for the part.
                            ExeScript("\x83\x4C\x83\x83\x83\x70\x91\xAB\x82\xE8\x82\xC8\x82\xA2");
                            step = 1;
                        }

                        if (MenuItemCommand_RoboPackBreakFlag == 2) {
                            // Says that the part is broken.
                            ExeScript("\x83\x70\x81\x5B\x83\x63\x89\xF3");
                            char *name[2] = {nullptr};
                            name[0] = ask_para.item->GetName(ITEM_NAME_TYPE_LEVEL);
                            MenuDCMsg[7]->SetMsgItemNo(name, 20);
                            step = 1;
                        }

                        break;
                    }

                    if (view_mode == MENU_ITEM_VIEW_ROBO) {
                        CheckLoadInfo(USER_CHARA_ROBO);
                        MenuLoadInfo.request_phase = ConvertCharaLoadDataPhase(USER_CHARA_ROBO, ret->result);
                        MenuLoadInfo.load_phase = MenuLoadInfo.request_phase;
                        MenuLoadInfo.load_all = false;
                        ModelReadStart(view_mode, 1, 1);
                        GameDataSwap(ret->item2, ask_para.item, 0);
                        int movement[2][4] = {
                            {MENU_MOVE_PLACE_CHARA, 0, MENU_MOVE_LIST_EQUIP, 0},
                            {MENU_MOVE_PLACE_BAG,   0, 0,                    0}
                        };
                        movement[0][1] = ret->chara;
                        movement[0][3] = ret->result;
                        movement[1][3] = cursor;
                        CommonSetMoveItemClass(movement);
                        SetEquipListNo(GetActiveCharaNo());
                    }

                    if (view_mode == MENU_ITEM_VIEW_WEAPON) {
                        view_chara = view_weapon->item_no;
                        view_mode = MENU_ITEM_VIEW_WEAPON;
                        ModelReadStart(view_mode, 1, 1);
                    }

                    break;
                case ITEM_MENU_COMMAND_STATUS:
                case ITEM_MENU_COMMAND_INFO: {
                    int data_type = GetItemDataType(ask_para.item->item_no);
                    int read = true;

                    if ((data_type > ITEM_DATA_NONE && data_type <= ITEM_DATA_MONICA_MAGIC) || data_type == ITEM_DATA_ROBO_ARM) {
                        view_weapon = ask_para.item;
                        view_chara = ask_para.item->item_no;
                        view_mode = MENU_ITEM_VIEW_WEAPON;
                        key_arg_no = ITEM_MENU_PANEL_WEAPON;
                        MenuCommonInfo->cursor = 0;

                        if (view_weapon->IsFishingRod()) {
                            view_mode = MENU_ITEM_VIEW_FISHING_ROD;
                            key_arg_no = ITEM_MENU_PANEL_FISHING_ROD;
                        }
                    } else if ((data_type >= 16 && data_type <= 18) || data_type == 34) {
                        MenuFormUpdataAttachInfo(MenuSpectolSatusCheckForm, ask_para.item, ask_para.item->item_no, 1, nullptr);
                        read = false;
                        status_check_ready = true;
                    } else if (view_mode == MENU_ITEM_VIEW_ROBO) {
                        read = false;
                    } else {
                        MenuCommonInfo->cursor = 0;
                        view_mode = MENU_ITEM_VIEW_ROBO;
                        key_arg_no = ITEM_MENU_PANEL_RIDEPOD;
                        MenuLoadInfo.request_phase = -1;
                        MenuLoadInfo.load_all = false;
                        MenuLoadInfo.load_phase = 0;
                        CheckLoadInfo(USER_CHARA_ROBO);
                        MenuMemoryAdjust(&MenuItemMemory, load_stack, MenuActionCharaBuffer, 2);
                        MenuActionChara[5]->Initialize(nullptr);
                    }

                    if (read) {
                        ModelReadStart(view_mode, 1, 1);
                    }

                    break;
                }
                case ITEM_MENU_COMMAND_REPAIR:
                case ITEM_MENU_COMMAND_USE_ON_PRIMARY_WEAPON:
                case ITEM_MENU_COMMAND_USE_ON_SECONDARY_WEAPON:
                case ITEM_MENU_COMMAND_REPAIR_RIDEPOD:
                case ITEM_MENU_COMMAND_RECHARGE_RIDEPOD:
                    if (MenuItemCmdRet.result == 1) {
                        CheckEnableHaveItemNum();
                        SetItemEffect();
                    }

                    break;
                case ITEM_MENU_COMMAND_SET_ACTIVE_ITEM:
                    if (0 <= ret->result && ((view_mode != MENU_ITEM_VIEW_MONSTER && view_mode != MENU_ITEM_VIEW_ROBO) || sub_view == 1)) {
                        int move_type = MENU_MOVE_PLACE_BAG;

                        if (ret->detail == 10) {
                            dc2::memory::CopyTrackedBytes(&MenuMoveTempGameDataUsed, ask_para.item, sizeof(CGameDataUsed));
                            ask_para.item->DeleteNum(ret->num);
                            MenuMoveTempGameDataUsed.DeleteNum(ask_para.item->GetNum());
                            move_type = MENU_MOVE_PLACE_TEMP;
                        }

                        int movement[2][4] = {{0}};
                        movement[0][1] = sub_view;
                        movement[0][3] = ret->result;
                        movement[1][0] = move_type;
                        movement[1][3] = cursor;
                        CommonSetMoveItemClass(movement);
                    }

                    break;
                case ITEM_MENU_COMMAND_REMOVE_ACTIVE_ITEM:
                    if (ret->result >= 0) {
                        int movement[2][4] = {
                            {MENU_MOVE_PLACE_BAG,   0, 0,                          0},
                            {MENU_MOVE_PLACE_CHARA, 0, MENU_MOVE_LIST_ACTIVE_ITEM, 0}
                        };
                        movement[0][3] = ret->result;
                        movement[1][1] = sub_view;
                        movement[1][3] = cursor;
                        CommonSetMoveItemClass(movement);
                    }

                    break;
                case ITEM_MENU_COMMAND_UNEQUIP:
                    if (ret->result >= 0) {
                        int movement[2][4] = {
                            {MENU_MOVE_PLACE_BAG,   0, 0,                    0},
                            {MENU_MOVE_PLACE_CHARA, 0, MENU_MOVE_LIST_EQUIP, 0}
                        };
                        movement[0][3] = ret->result;
                        movement[1][1] = sub_view;
                        movement[1][3] = cursor;
                        CommonSetMoveItemClass(movement);
                    }

                    MenuItemCharaDataLoadEndCheckAfter(MenuCharaBuild2, sub_view);
                    break;
                case ITEM_MENU_COMMAND_SPECTRUMIZE:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        SetPreCmdSpectolBreak(this, 4, MenuMesForm[4], ask_para.item, ret->item);
                        step = 10;
                        CDC2Mes      *mes = MenuDCMsg[4];
                        CGameDataUsed spectol;
                        ask_para.item->ToSpectolTrans(&spectol, SpectolBreakNum);

                        if (ask_para.item->used_type == USED_ITEM_TYPE_WEAPON) {
                            SpectolBreakSpPoint = ask_para.item->data.weapon.fusion_point;
                        } else {
                            SpectolBreakSpPoint = 1;
                        }

                        if (SpectolBreakNum_Limit > 1) {
                            MenuHowHaveMuchNum = SpectolBreakNum;
                            ExeScript("SPBREAK");
                            int volumes[4] = {0};
                            volumes[0] = MenuHowHaveMuchNum;
                            volumes[1] = SpectolBreakSpPoint * MenuHowHaveMuchNum;
                            mes->SetMsgVolumeNo(volumes, 2);
                        } else {
                            ExeScript("SPBREAKONE");
                            step = 0;
                        }

                        char *name = ask_para.item->GetName(ITEM_NAME_TYPE_LEVEL);

                        if (name != nullptr) {
                            dc2::text::Copy(mes->name[0], dc2::text::View(name));
                        }

                        mes->put_centering = 1;

                        lowLevelSpectrum = static_cast<s8>(spectol.data.attach.spectol_type) == SPECTOL_TYPE_WEAPON_LOW;
                        if (lowLevelSpectrum) {
                            mes->MakeMsg(0xBF);
                            mes->SetAbsPos(5);
                        } else {
                            mes->StepMsg();
                            MenuFormUpdataAttachInfo(MenuSpectolSatusCheckForm, &spectol, ask_para.item->item_no, 1, nullptr);

                            if (MenuSpectolSatusCheckBGFadeForm != nullptr) {
                                MenuSpectolSatusCheckBGFadeForm->draw_flag = true;
                            }
                        }
                    }

                    break;
                case ITEM_MENU_COMMAND_OPEN_AQUARIUM:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        next_sub_menu = MENU_ITEM_SUB_MENU_AQUARIUM;
                        FadeOutMenu(40, 0.0f);
                    }

                    break;
                case ITEM_MENU_COMMAND_OPEN_MONSTER_BOX:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        next_sub_menu = MENU_ITEM_SUB_MENU_MONSTER_BOX;

                        if (chara_poly_form[0] != nullptr) {
                            chara_poly_form[0]->draw_flag = false;
                        }

                        if (chara_poly_form[1] != nullptr) {
                            chara_poly_form[1]->draw_flag = false;
                        }

                        FadeOutMenu(40, 0.0f);
                    }

                    break;
                case ITEM_MENU_COMMAND_GIFT_BOX_CONTENTS:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        NowGiftBoxPtr = ask_para.item;
                        SetPreCmdGiftBoxSelect(CMenuItemInfoPt, ask_para.item);

                        if (MenuCommonInfo->cursor_form != nullptr) {
                            MenuCommonInfo->cursor_form->draw_flag = false;
                        }
                    }

                    break;
                case ITEM_MENU_COMMAND_VIEW_QUESTS:
                case ITEM_MENU_COMMAND_VIEW_SCOOP_MEMO:
                case ITEM_MENU_COMMAND_OPEN_MONSTER_BOOK:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        if (ret->menu_cmd == ITEM_MENU_COMMAND_VIEW_QUESTS) {
                            next_sub_menu = MENU_ITEM_SUB_MENU_QUEST_LIST;
                        }

                        if (ret->menu_cmd == ITEM_MENU_COMMAND_VIEW_SCOOP_MEMO) {
                            next_sub_menu = MENU_ITEM_SUB_MENU_SCOOP_MEMO;
                        }

                        if (ret->menu_cmd == ITEM_MENU_COMMAND_OPEN_MONSTER_BOOK) {
                            next_sub_menu = MENU_ITEM_SUB_MENU_MONSTER_BOOK;
                        }

                        FadeOutMenu(40, 0.0f);
                    }

                    break;
                case ITEM_MENU_COMMAND_VIEW_BUILD_UP:
                    view_weapon = ask_para.item;
                    view_chara = ask_para.item->item_no;
                    view_mode = MENU_ITEM_VIEW_WEAPON;
                    key_arg_no = ITEM_MENU_PANEL_WEAPON;
                    ModelReadStart(view_mode, 1, 1);
                    CMenuItemInfoPt->NextModeBuildUpInfo(CMenuItemInfoPt->view_weapon);
                    break;
                case ITEM_MENU_COMMAND_USE_ON_MAX:
                case ITEM_MENU_COMMAND_USE_ON_MONICA:
                case ITEM_MENU_COMMAND_USE_ON_MONSTER:
                    if (MenuItemCmdRet.result == 1) {
                        SetItemEffect();
                        CheckEnableHaveItemNum();

                        if (MenuItemCmdRet.detail == ITEM_ID_POTATO_PIE || MenuItemCmdRet.detail == ITEM_ID_WITCH_PARFAIT) {
                            step = 2;
                            int msg = 0xB8;

                            if (MenuItemCmdRet.detail == ITEM_ID_WITCH_PARFAIT) {
                                msg = 0xB9;
                            }

                            // Says that the defence went up.
                            ExeScript("\x96\x68\x8C\xE4\x82\x74\x82\x6F");
                            MenuDCMsg[7]->MakeMsg(msg);
                            mode = MENU_ASK_MODE_ITEM_COMMAND;
                        }
                    }

                    if (MenuItemCmdRet.result == 10) {
                        // Says that the character is too thirsty to use the item.
                        ExeScript("\x8A\x89\x82\xAB");
                        step = 1;
                    }

                    if (MenuItemCmdRet.result == 20) {
                        step = 2;
                        int msg_no[2] = {10, -1};

                        if (MenuItemCmdRet.detail == ITEM_ID_WITCH_PARFAIT) {
                            msg_no[0] = 11;
                        }

                        // Says that the defence cannot go up any further.
                        ExeScript("\x96\x68\x8C\xE4\x4E\x4F\x54\x55\x50");
                        MenuDCMsg[7]->SetMsgItemNo(msg_no, 1);
                        mode = MENU_ASK_MODE_ITEM_COMMAND;
                    }

                    break;
                case ITEM_MENU_COMMAND_RENAME:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        Nameregi_Target.target = 0;
                        Nameregi_Target.item = ask_para.item;

                        if (ask_para.item->item_type == ITEM_DATA_ROBO_CORE) {
                            Nameregi_Target.target = 1;
                            Nameregi_Target.item = nullptr;
                        }

                        next_sub_menu = MENU_ITEM_SUB_MENU_NAME_REGIST;
                        FadeOutMenu(40, 0.0f);
                    }

                    break;
                case ITEM_MENU_COMMAND_SET_BAIT:
                case ITEM_MENU_COMMAND_SET_LURE:
                    if (ret->se_no == SYSTEM_SE_DECIDE && view_mode == MENU_ITEM_VIEW_MAX && ret->item2 != nullptr) {
                        int esa_no = ret->item2->item_no;
                        ret->item2->Init();
                        ask_para.item->CopyDataItem(esa_no);
                        int movement[2][4] = {
                            {MENU_MOVE_PLACE_BAIT, 0, 0, 0},
                            {MENU_MOVE_PLACE_BAG,  0, 0, 0}
                        };
                        movement[1][3] = ret->result;
                        CommonSetMoveItemClass(movement);
                    }

                    break;
                case ITEM_MENU_COMMAND_REMOVE_BAIT:
                case ITEM_MENU_COMMAND_REMOVE_LURE:
                case ITEM_MENU_COMMAND_TAKE_BAIT:
                case ITEM_MENU_COMMAND_TAKE_LURE:
                    if (ret->se_no == SYSTEM_SE_DECIDE && view_mode == MENU_ITEM_VIEW_MAX && ret->no_equipped_rod == 0) {
                        GameDataSwap(ret->item2, GetUserDataMan()->GetActiveEsa(), 0);
                        int movement[2][4] = {
                            {MENU_MOVE_PLACE_BAG,  0, 0, 0},
                            {MENU_MOVE_PLACE_BAIT, 0, 0, 0}
                        };
                        movement[0][3] = ret->result;
                        CommonSetMoveItemClass(movement);
                    }

                    break;
                case ITEM_MENU_COMMAND_VIEW_FISHING_ROD:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        view_weapon = ask_para.item;
                        view_chara = ask_para.item->item_no;
                        viewing_weapon = true;
                        SpectolInfoStay.CopyGameData(ask_para.item);
                        MenuCommonInfo->cursor = 0;
                        key_arg_no = ITEM_MENU_PANEL_FISHING_ROD_STATS;
                        view_mode = MENU_ITEM_VIEW_FISHING_ROD;
                        ModelReadStart(view_mode, 1, 1);
                        ExeScript("FPMODEIN");
                        mode = MENU_ASK_MODE_ROD_POINTS;
                        step = 0;
                    }

                    break;
                case ITEM_MENU_COMMAND_TAKE_ONE: {
                    MENU_SWAPITEM_INFO swap{};
                    swap.Set(MENU_SWAP_TYPE_ITEM_BOARD, MenuCommonInfo->cursor, -1, 0);
                    MenuSePlay(menu_item_swap_sndtbl[MenuCommonInfo->MenuSwapItem(MenuItemCmdRet.item2, &swap, 1, true)]);
                    break;
                }
                case ITEM_MENU_COMMAND_USE_ON_CORE:
                    if (ret->result == 0) {
                        // Says that the core did not level up.
                        ExeScript("\x83\x52\x83\x41\x4E\x4F\x54\x55\x50");
                        mode = MENU_ASK_MODE_ITEM_COMMAND;
                        step = 1;
                    }

                    break;
                case ITEM_MENU_COMMAND_ESCAPE_DUNGEON:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        // Asks whether to escape from the dungeon.
                        ExeScript("\x92\x45\x8F\x6F\x3F");
                        mode = MENU_ASK_MODE_ITEM_COMMAND;
                        step = 3;
                    }

                    break;
                case ITEM_MENU_COMMAND_SHOW_FISH_CODE:
                    if (ret->se_no == SYSTEM_SE_DECIDE) {
                        mode = MENU_ASK_MODE_ITEM_COMMAND;
                        step = 2;
                        // Shows the password of the fish.
                        ExeScript("\x8B\x9B\x88\xC3\x8D\x86");
                        ask_para.item->CheckParamLimmit();
                        std::array<std::uint8_t, 16> code{};
                        ask_para.item->TransToPassword(reinterpret_cast<char *>(code.data()), 14);
                        const auto key = dc2::password::KeyFromText(dc2::text::View(ask_para.item->GetName(ITEM_NAME_TYPE_PLAIN)));
                        const auto encoded = dc2::password::Encode(code, key);
                        if (!encoded) {
                            MenuSePlay(SYSTEM_SE_CANCEL);
                            break;
                        }
                        auto  text = *encoded;
                        char  space[0x20] = "  ";
                        char *names[3] = {nullptr};
                        names[0] = ask_para.item->GetName(ITEM_NAME_TYPE_PLAIN);
                        names[1] = space;
                        names[2] = text.data();
                        MenuDCMsg[7]->SetMsgItemNo(names, 3);
                    }

                    break;
                case ITEM_MENU_COMMAND_BREAK_SEAL:
                    if (ret->result == 1) {
                        load_stack->stReset();
                        load_stack->Align64();
                        StartReadBG();
                        int size = {};
                        LoadFileBG("snd2/sp/SP_053.sound.json", dc2::memory::RemainingBytes(*load_stack), &size);
                        DNG_BATTLE_AREA *battle_scene = menu_GetBattleAreaScene();
                        ask_para.item->DeleteNum(1);

                        if (battle_scene != nullptr) {
                            battle_scene->floor_status &= ~DNG_FLOOR_SEAL_MASK;
                        }

                        step = 4;
                        mode = MENU_ASK_MODE_ITEM_COMMAND;
                    }

                    break;
                case ITEM_MENU_COMMAND_BOIL_FISH: {
                    load_stack->stReset();
                    StartReadBG();
                    load_stack->Align64();
                    int size = {};
                    LoadFileBG("snd2/sp/SP_046.sound.json", dc2::memory::RemainingBytes(*load_stack), &size);
                    u32 file_size = size;
                    load_stack->Alloc((file_size & 0xF) ? (file_size >> 4) + 1 : file_size >> 4);
                    step = 10;
                    mode = MENU_ASK_MODE_ITEM_COMMAND;
                    int pos[2]{};
                    if (menu_debug_flag) picker::Position(pos, MenuCommonInfo->cursor, picker::Anchor::Icon);
                    else inventory_browser::RowPosition(pos, MenuCommonInfo->cursor, false);
                    InitFishBoiledEffect(pos, mgTexManager.GetTexture("menueff0", -1));
                    break;
                }
            }

            break;
        }
        case 1:
            if (cmd_ret != 0) {
                IsAskEnd(SYSTEM_SE_DECIDE, MenuMesForm[7]);
                MenuMesForm[7]->draw_flag = false;
            }

            break;
        case 2:
            if (cmd_ret != 0) {
                IsAskEnd(SYSTEM_SE_DECIDE, MenuMesForm[7]);
                MenuMesForm[7]->draw_flag = false;

                if (MenuCommonInfo->cursor_form != nullptr) {
                    MenuCommonInfo->cursor_form->draw_flag = false;
                }

                step = 0;
                mode = MENU_ASK_MODE_NONE;
            }

            break;
        case 3: {
            const int answer = cmd_ret;

            if (answer == 1) {
                ask_para.item->DeleteNum(1);
                MenuSePlay(SYSTEM_SE_DECIDE);
                mode = MENU_ASK_MODE_CLOSE;
                step = 0;
                item_consumed = true;
                sound_loaded = false;
                chara_reload = false;
                FadeOutMenu(40, 0.0f);
            }

            if (answer == 2) {
                IsAskEnd(SYSTEM_SE_CANCEL, MenuMesForm[7]);
                MenuMesForm[7]->draw_flag = false;

                if (MenuCommonInfo->cursor_form != nullptr) {
                    MenuCommonInfo->cursor_form->draw_flag = false;
                }

                step = 0;
                mode = MENU_ASK_MODE_NONE;
            }

            break;
        }
        case 10:
            if (ReadBGSync() == 0) {
                dc2::io::FileRead file = dc2::io::FindBackgroundRead(0);

                if (static_cast<bool>(file)) {
                    MenuSePlay(0, reinterpret_cast<u32 *>(file.Bytes().data()), &MenuSoundBuffer);
                }

                step = 0;
                mode = MENU_ASK_MODE_NONE;
            }

            break;
        case 4:
            if (ReadBGSync() == 0) {
                dc2::io::FileRead file = dc2::io::FindBackgroundRead(0);

                if (static_cast<bool>(file)) {
                    MenuSePlay(0, reinterpret_cast<u32 *>(file.Bytes().data()), &MenuSoundBuffer);
                }

                // Says that the seals of the floor are broken.
                ExeScript("\x95\x95\x88\xF3\x89\xF0\x8F\x9C\x3F");
                mode = MENU_ASK_MODE_ITEM_COMMAND;
                step = 2;
            }

            break;
    }

    return 1;
}

/**
 *
 * Stages of the item-menu repair animation.
 *
 */
enum MENU_REPAIR_STEP {
    MENU_REPAIR_LOAD = 0,     /**< Starts loading the repair resources. */
    MENU_REPAIR_GENERATE = 1, /**< Creates the repair effect after loading. */
    MENU_REPAIR_ANIMATE = 2,  /**< Waits for the repair animation to finish. */
};

/**
 *
 * Stages of the item-menu weapon build-up preview.
 *
 */
enum MENU_BUILD_UP_STEP {
    MENU_BUILD_UP_SELECT = 0,  /**< Selects a prospective build-up weapon. */
    MENU_BUILD_UP_CONFIRM = 1, /**< Asks whether to perform the build-up. */
    MENU_BUILD_UP_LOAD = 2,    /**< Creates the build-up character after loading. */
    MENU_BUILD_UP_ANIMATE = 3, /**< Transforms the weapon during the preview animation. */
    MENU_BUILD_UP_FINISH = 4,  /**< Waits for dismissal of the completion message. */
    MENU_BUILD_UP_BLOCKED = 5, /**< Waits for dismissal of a failed condition message. */
    MENU_BUILD_UP_PLAN = weapon_build_up::layout::menu_step,
};

namespace {

using dc2::weapon_build_up::Route;
using dc2::weapon_build_up::TreeLayout;
using dc2::weapon_build_up::TreeNode;
namespace plan_layout = weapon_build_up::layout;

constexpr int kTreeColumns = 3;
constexpr int kTreeRows = 6;
constexpr int kTreeColumnWidth = 139;
constexpr int kTreeRowHeight = 36;

struct BuildUpPlanner {
    int source = 0;
    std::vector<int> pin;
    std::vector<Route> choices;
    int choice = 0;
    bool tracking = false;
    bool compare = false;
    bool write_failed = false;
    std::vector<Route> routes;
    TreeLayout tree;
    int target = 0;
    int first_visible = 0;
    int stage = 0;
    int column = 0;
    int row = 0;
    bool show_tree = false;

    std::filesystem::path PinPath() const {
        return PathsSaveRoot() / std::format("weapon-plan-{}.txt", GameItemDataManage.GetDataType(source));
    }

    void Open(int item, int initial) {
        source = item;
        std::ifstream input(PinPath());
        int id;
        while (pin.size() < 128 && input >> id) pin.push_back(id);
        if (!pin.empty() && std::ranges::find(pin, source) != pin.end()) {
            const auto goal = std::ranges::find(routes, pin.back(), &Route::goal);
            if (goal != routes.end()) initial = static_cast<int>(goal - routes.begin());
        }
        target = -1;
        Select(initial);
    }

    bool Pinned() const {
        return dc2::weapon_build_up::FollowsPin(pin, source, routes[target]);
    }

    void TogglePin() {
        const auto path = PinPath();
        std::error_code error;
        if (Pinned()) {
            std::filesystem::remove(path, error);
            if (!error) pin.clear();
        } else {
            auto tmp = path;
            tmp += ".tmp";
            std::ofstream output(tmp);
            output << source;
            for (int id : routes[target].steps) output << ' ' << id;
            output << '\n';
            output.close();
            if (output) std::filesystem::rename(tmp, path, error);
            else error = std::make_error_code(std::errc::io_error);
            if (!error) {
                pin = routes[target].steps;
                pin.insert(pin.begin(), source);
            }
        }
        write_failed = bool(error);
        if (!write_failed) qol::ResetRoutes();
    }

    int LastColumn() const {
        return std::max(0, static_cast<int>(tree.column_counts.size()) - kTreeColumns);
    }

    void RevealGoal() {
        const int goal = routes[target].goal;
        const auto node = std::ranges::find(tree.nodes, goal, &TreeNode::item_id);
        if (node != tree.nodes.end()) {
            column = std::clamp(column, std::max(0, node->column - kTreeColumns + 1), node->column);
            column = std::min(column, LastColumn());
            row = std::clamp(row, std::max(0, node->row - kTreeRows + 1), node->row);
        }
    }

    void Select(int index) {
        if (routes.empty()) {
            return;
        }
        const int next = std::clamp(index, 0, static_cast<int>(routes.size()) - 1);
        if (next == target) {
            return;
        }
        target = next;
        choices = dc2::weapon_build_up::Alternatives(source, routes[target].goal, GetWeaponInfoData);
        choice = 0;
        for (int i = 0; i < static_cast<int>(choices.size()); ++i) {
            if (choices[i].steps == routes[target].steps) choice = i;
            if (dc2::weapon_build_up::FollowsPin(pin, source, choices[i])) {
                choice = i;
                break;
            }
        }
        if (!choices.empty()) routes[target] = choices[choice];
        stage = 0;
        first_visible = std::clamp(first_visible, std::max(0, target - plan_layout::visible_targets + 1), target);
        if (show_tree) {
            RevealGoal();
        }
        MenuSePlay(SYSTEM_SE_CURSOR);
    }

    plan_layout::Rect NodeRect(const TreeNode &node) const {
        return {plan_layout::tree_view.x + (node.column - column) * kTreeColumnWidth + 2,
                plan_layout::tree_view.y + (node.row - row) * kTreeRowHeight + 5, 112, 26};
    }

    bool NodeVisible(const TreeNode &node) const {
        return node.column >= column && node.column < column + kTreeColumns && node.row >= row &&
               node.row < row + kTreeRows;
    }
};

BuildUpPlanner weapon_plan;

} // namespace

void MenuSelectWeaponPlanTargetRow(int visible_row) {
    if (visible_row >= 0 && visible_row < plan_layout::visible_targets &&
        weapon_plan.first_visible + visible_row < static_cast<int>(weapon_plan.routes.size())) {
        weapon_plan.Select(weapon_plan.first_visible + visible_row);
    }
}

bool MenuWeaponPlanShowsTree() {
    return weapon_plan.show_tree;
}

bool MenuWeaponPlanTracking() { return weapon_plan.tracking; }

void MenuSelectWeaponPlanTreeNode(float x, float y) {
    for (const auto &node : weapon_plan.tree.nodes) {
        if (!weapon_plan.NodeVisible(node) || !weapon_plan.NodeRect(node).Contains(x, y)) {
            continue;
        }
        const auto target = std::ranges::find(weapon_plan.routes, node.item_id, &Route::goal);
        if (target != weapon_plan.routes.end()) {
            weapon_plan.Select(static_cast<int>(target - weapon_plan.routes.begin()));
        }
        return;
    }
}

/**
 *
 * Rounds a byte count up to a number of 16-byte allocation blocks.
 *
 */
static inline u_int align16_blocks(u_int size) {
    if (size & 0xF) {
        return (size >> 4) + 1;
    }

    return size >> 4;
}

int CMenuItemInfo::IsAskExtend(int select_key, int push_button) {
    mgCMemory         *load_stack = &MenuCharaLoadStack;
    MENU_ASKMODE_PARA *para = &ask_para;
    /**
     *
     * Counter of the extended weapon build-up effect.
     *
     */
    static int         Effect_Counter = 0;
    mgCTextureManager *tex_manager = &mgTexManager;
    CMenuPosDataForm  *mes_form = MenuMesForm[7];
    int                reading = ReadBGSync();
    float              position[4];
    int                size = {};

    switch (para->ask_mode) {
        case MENU_ITEM_EXTEND_NONE:
            break;
        case MENU_ITEM_EXTEND_REPAIR:
            switch (step) {
                case MENU_REPAIR_LOAD:
                    MenuRepairMan->LoadDataBG(load_stack);
                    step++;
                    break;
                case MENU_REPAIR_GENERATE:
                    if (reading == 0) {
                        int repair_tex_block = tex_block[2];
                        MenuRepairMan->CheckDataBG(repair_tex_block);
                        MenuActionChara[0]->GetPosition(position);

                        if (repair_running) {
                            MenuRepairMan->GeneratePoly(position, repair_tex_block);

                            if (MenuActionChara[0] != nullptr) {
                                MenuActionChara[0]->pallet[0].SetAnim(0xEB, 0xEB, 0x3C, 1, 0x29, 0);
                            }
                        }

                        MenuRepairMan->Generate(MenuRepairTargetWeaponPos[0], MenuRepairTargetWeaponPos[1]);
                        step++;
                    }

                    break;
                case MENU_REPAIR_ANIMATE:
                    if (repair_running == false || (repair_running == true && !MenuRepairMan->IsRun())) {
                        if (MenuCommonInfo->cursor_form != nullptr) {
                            MenuCommonInfo->cursor_form->draw_flag = true;
                        }

                        repair_running = false;
                        step = MENU_REPAIR_LOAD;
                        para->ask_mode = MENU_ITEM_EXTEND_NONE;
                        mode = MENU_ASK_MODE_NONE;
                    }

                    break;
            }

            break;
        case MENU_ITEM_EXTEND_BUILD_UP: {
            int                  close = {};
            BUILDUP_WEAPON_INFO *info = &BuildUpWeaponInfo;
            /**
             *
             * Non-zero when the extended weapon build-up finishes.
             *
             */
            static u8     BuildEndFlag = false;
            CActionChara *chara = MenuActionChara[0];
            CDC2Mes      *name_message = MenuDCMsg[6];
            CDC2Mes      *message = MenuDCMsg[7];
            close = false;

            switch (step) {
                case MENU_BUILD_UP_SELECT: {
                    int old_select = info->select_no;

                    if (select_key & MENU_SELECT_KEY_UP) {
                        info->select_no--;
                    }

                    if (select_key & MENU_SELECT_KEY_DOWN) {
                        info->select_no++;
                    }

                    if (info->select_no < 0) {
                        info->select_no = 0;
                    }

                    if (info->select_num <= info->select_no) {
                        info->select_no = info->select_num - 1;
                    }

                    int          select = info->select_no;
                    CDataWeapon *data = info->weapon_data[select];

                    if (old_select != select) {
                        MenuSePlay(SYSTEM_SE_CURSOR);
                    }

                    MenuWeaponStatusInfoFormSet(info->weapon, data);

                    switch (push_button) {
                        case MENU_PUSH_BUTTON_SQUARE: {
                            weapon_plan = {};
                            weapon_plan.routes = dc2::weapon_build_up::FindRoutes(info->weapon->item_no);
                            if (weapon_plan.routes.empty()) {
                                MenuSePlay(SYSTEM_SE_CANCEL);
                                break;
                            }
                            weapon_plan.tree = dc2::weapon_build_up::BuildTree(info->weapon->item_no, weapon_plan.routes);
                            weapon_plan.Open(info->weapon->item_no, select);
                            if (MenuCommonInfo->cursor_form != nullptr) {
                                MenuCommonInfo->cursor_form->draw_flag = false;
                            }
                            step = MENU_BUILD_UP_PLAN;
                            MenuSePlay(SYSTEM_SE_DECIDE);
                            break;
                        }
                        case MENU_PUSH_BUTTON_DECIDE:
                        case MENU_PUSH_BUTTON_TRIANGLE:
                            if (info->enable[select] == true) {
                                if (CheckBuildUpMonsterCondition(data)) {
                                    // Asks whether to build the weapon up.
                                    ExeScript("\x83\x72\x83\x8B\x83\x68\x83\x41\x83\x62\x83\x76\x81\x48");

                                    if (name_message->name[select + 1] != nullptr) {
                                        dc2::text::Copy(message->name[0], dc2::text::View(name_message->name[select + 1]));
                                    }

                                    message->StepMsg();
                                    step++;
                                } else {
                                    // Says that the build-up conditions are not met.
                                    ExeScript("\x83\x72\x83\x8b\x83\x68\x83\x41\x83\x62\x83\x76\x4e\x47");
                                    step = MENU_BUILD_UP_BLOCKED;
                                }
                            } else {
                                MenuSePlay(SYSTEM_SE_CANCEL);
                            }

                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            info->mode = 0;
                            close = true;
                            MenuSePlay(SYSTEM_SE_CANCEL);
                            break;
                    }

                    break;
                }
                case MENU_BUILD_UP_PLAN: {
                    if (weapon_plan.tracking) {
                        auto &p = weapon_plan;
                        if (push_button == MENU_PUSH_BUTTON_CANCEL || push_button == MENU_PUSH_BUTTON_SQUARE) {
                            p.tracking = false;
                            MenuSePlay(SYSTEM_SE_CANCEL);
                        } else if (push_button == MENU_PUSH_BUTTON_DECIDE) {
                            p.TogglePin();
                            MenuSePlay(p.write_failed ? SYSTEM_SE_CANCEL : SYSTEM_SE_DECIDE);
                        } else if (push_button == MENU_PUSH_BUTTON_TRIANGLE && p.choices.size() > 1) {
                            p.compare = !p.compare;
                            MenuSePlay(SYSTEM_SE_DECIDE);
                        } else {
                            const int move = int(bool(select_key & MENU_SELECT_KEY_RIGHT)) -
                                             int(bool(select_key & MENU_SELECT_KEY_LEFT));
                            const int index = std::clamp(p.choice + move, 0, int(p.choices.size()) - 1);
                            if (index != p.choice) {
                                p.choice = index;
                                p.routes[p.target] = p.choices[index];
                                p.stage = 0;
                                MenuSePlay(SYSTEM_SE_CURSOR);
                            }
                        }
                        break;
                    }
                    if (push_button == MENU_PUSH_BUTTON_DECIDE && !weapon_plan.show_tree && !weapon_plan.choices.empty()) {
                        weapon_plan.tracking = true;
                        weapon_plan.compare = weapon_plan.choices.size() > 1;
                        weapon_plan.write_failed = false;
                        MenuSePlay(SYSTEM_SE_DECIDE);
                        break;
                    }
                    if (push_button == MENU_PUSH_BUTTON_CANCEL || push_button == MENU_PUSH_BUTTON_SQUARE) {
                        weapon_plan = {};
                        step = MENU_BUILD_UP_SELECT;
                        if (MenuCommonInfo->cursor_form != nullptr) {
                            MenuCommonInfo->cursor_form->draw_flag = true;
                        }
                        MenuSePlay(SYSTEM_SE_CANCEL);
                        break;
                    }
                    if (push_button == MENU_PUSH_BUTTON_TRIANGLE) {
                        weapon_plan.show_tree = !weapon_plan.show_tree;
                        if (weapon_plan.show_tree) {
                            weapon_plan.RevealGoal();
                        }
                        MenuSePlay(SYSTEM_SE_DECIDE);
                        break;
                    }
                    if (select_key & MENU_SELECT_KEY_UP) {
                        weapon_plan.Select(weapon_plan.target - 1);
                    } else if (select_key & MENU_SELECT_KEY_DOWN) {
                        weapon_plan.Select(weapon_plan.target + 1);
                    }
                    const auto &route = weapon_plan.routes[weapon_plan.target];
                    const int change = (select_key & MENU_SELECT_KEY_RIGHT ? 1 : 0) -
                                       (select_key & MENU_SELECT_KEY_LEFT ? 1 : 0);
                    if (weapon_plan.show_tree) {
                        const int column = std::clamp(weapon_plan.column + change, 0, weapon_plan.LastColumn());
                        if (column != weapon_plan.column) {
                            weapon_plan.column = column;
                            MenuSePlay(SYSTEM_SE_CURSOR);
                        }
                        break;
                    }
                    const int stage = std::clamp(weapon_plan.stage + change, 0, static_cast<int>(route.steps.size()) - 1);
                    if (stage != weapon_plan.stage) {
                        weapon_plan.stage = stage;
                        MenuSePlay(SYSTEM_SE_CURSOR);
                    }
                    break;
                }
                case MENU_BUILD_UP_CONFIRM: {
                    int choice = inventory_browser::Answer(*this, ask_para.mes_no);

                    switch (push_button) {
                        case MENU_PUSH_BUTTON_DECIDE:
                        case MENU_PUSH_BUTTON_TRIANGLE:
                        case MENU_PUSH_BUTTON_SQUARE:
                            if (choice == 0) {
                                MenuSePlay(SYSTEM_SE_DECIDE);
                                BuildEndFlag = false;
                                info->mode = 0;
                                load_stack->stReset();
                                load_stack->Align64();
                                u_long128 *buffer = load_stack->stGetTop();
                                StartReadBG();
                                LoadFileBG("menu/eff/buildup.gltf", dc2::memory::AvailableFrom(*load_stack, buffer), &size);
                                load_stack->Alloc(QuadwordsFor(size + 0x800));
                                load_stack->Align64();
                                LoadFileBG("snd2/sp/SP_045.sound.json", dc2::memory::RemainingBytes(*load_stack), &size);
                                load_stack->Alloc(QuadwordsFor(size + 0x800));
                                itemmenu_chr_rotflag = false;
                                step++;
                                break;
                            }
                        case MENU_PUSH_BUTTON_CANCEL:
                            if (MenuCommonInfo->cursor_form != nullptr) {
                                MenuCommonInfo->cursor_form->draw_flag = true;
                            }

                            step = MENU_BUILD_UP_SELECT;
                            MenuSePlay(SYSTEM_SE_CANCEL);
                            break;
                    }

                    if (push_button != 0) {
                        mes_form->draw_flag = false;
                    }

                    break;
                }
                case MENU_BUILD_UP_LOAD:
                    if (reading == 0) {
                        dc2::io::FileRead model_file = dc2::io::FindBackgroundRead(0);
                        dc2::io::FileRead sound_file = dc2::io::FindBackgroundRead(1);

                        if (static_cast<bool>(sound_file)) {
                            mgCMemory sound_stack;
                            sound_stack.stSetChildBuffer(*load_stack, load_stack->Alloc(0x1C0), 0x1C0);
                            MenuSePlay(0, reinterpret_cast<u_int *>(sound_file.Bytes().data()), &sound_stack);
                        }

                        chara->GetPosition(position);
                        tex_manager->DeleteBlock(tex_block[2]);
                        load_stack->Align64();
                        // The effect's mesh and motion allocations must stay live through MENU_BUILD_UP_ANIMATE.
                        build_up_chara = new (load_stack->Alloc(align16_blocks(sizeof(CActionChara)) + 2)) CActionChara;
                        build_up_chara->Initialize(nullptr);
                        build_up_chara->LoadPack(reinterpret_cast<u_int *>(model_file.Bytes().data()), "info", load_stack, load_stack, load_stack, tex_block[2], nullptr);
                        build_up_chara->SetScale(1.5f, 1.5f, 1.5f);
                        build_up_chara->SetPosition(position);
                        build_up_chara->SetMotion("\x94\xAD\x93\xAE", 0, 1);
                        build_up_chara->Step();
                        mgCFrame *frame = build_up_chara->CObjectFrame::frame;

                        if (frame != nullptr) {
                            mgCFrameAttr *const attr = frame->attr;

                            if (attr != nullptr) {
                                attr->z_test = -1;
                                frame->SetAttrParam(*attr, 1, MG_FRAME_ATTR_Z_TEST);
                            }
                        }

                        load_stack->Alloc(0x100);
                        BuildEndFlag = false;
                        const auto path = ItemFilePath(name_message->item_mes[info->select_no + 1], 1);
                        load_stack->Align64();
                        StartReadBG();
                        if (path) {
                            std::string owned_path = *path;
                            LoadFileBG(owned_path.data(), dc2::memory::RemainingBytes(*load_stack), &size);
                        }
                        build_loading = true;
                        step++;
                    }

                    break;
                case MENU_BUILD_UP_ANIMATE: {
                    build_up_chara->Step();

                    if (!BuildEndFlag) {
                        float frame_no = build_up_chara->GetNowFrame(nullptr);

                        if (28.0f < frame_no) {
                            chara->Show(0, 1);
                        }

                        if (34.0f < frame_no) {
                            chara_poly_form[0]->counter = -6;
                        }

                        if (reading == 0 && 40.0f < frame_no) {
                            dc2::io::FileRead file = dc2::io::FindBackgroundRead(0);
                            int               new_item_no = name_message->item_mes[info->select_no + 1];
                            if (file.Bytes().empty() || !BuildUpWeaponTrans(info->weapon, new_item_no)) {
                                // A failed target load must not replace the source weapon or
                                // hand an empty model buffer to the animation renderer.
                                build_loading = false;
                                build_up_chara = nullptr;
                                itemmenu_chr_rotflag = true;
                                mes_form->draw_flag = false;
                                close = true;
                                MenuSePlay(SYSTEM_SE_CANCEL);
                                break;
                            }
                            int weapon_tex_block = tex_block[1];
                            tex_manager = &mgTexManager;
                            mgCTextureManager *const textures = tex_manager;
                            textures->DeleteBlock(weapon_tex_block);
                            dc2::text::Copy(textures->name_suffix, dc2::text::View("_mn"));
                            MenuActionCharaBuffer[0].stReset();
                            chara->Initialize(nullptr);
                            chara->LoadPack(reinterpret_cast<u_int *>(file.Bytes().data()), "info", MenuActionCharaBuffer, MenuActionCharaBuffer,
                                            MenuActionCharaBuffer, weapon_tex_block, nullptr);
                            textures->name_suffix[0] = '\0';
                            WeaponBuildCheck(chara, new_item_no, weapon_tex_block);
                            BuildEndFlag = true;
                        }
                    }

                    if (BuildEndFlag == true && build_up_chara->CheckMotionEnd(nullptr)) {
                        build_loading = false;
                        build_up_chara = nullptr;
                        // Says that the build-up is finished.
                        ExeScript("\x83\x72\x83\x8B\x83\x68\x83\x41\x83\x62\x83\x76\x8F\x49\x97\xB9");

                        if (name_message->name[info->select_no + 1] != nullptr) {
                            dc2::text::Copy(message->name[0], dc2::text::View(name_message->name[info->select_no + 1]));
                        }

                        step++;
                    }

                    break;
                }
                case MENU_BUILD_UP_FINISH:
                    if (push_button != 0) {
                        close = true;
                        mes_form->draw_flag = false;
                        itemmenu_chr_rotflag = true;
                        MenuSePlay(SYSTEM_SE_DECIDE);
                    }

                    break;
                case MENU_BUILD_UP_BLOCKED:
                    if (push_button != 0) {
                        mes_form->draw_flag = false;

                        if (MenuCommonInfo->cursor_form != nullptr) {
                            MenuCommonInfo->cursor_form->draw_flag = true;
                        }

                        step = MENU_BUILD_UP_SELECT;
                        MenuSePlay(SYSTEM_SE_CANCEL);
                    }

                    break;
            }

            if (close == true) {
                MenuWeaponStatusInfoFormSet(nullptr, nullptr);
                step = MENU_BUILD_UP_SELECT;
                mode = MENU_ASK_MODE_NONE;
                para->ask_mode = MENU_ITEM_EXTEND_NONE;
            }

            break;
        }
    }

    return 0;
}

void MenuMoveItemPos(int *row, int *pos, int phase) {
    pos[0] = pos[1] = 0;
    if (row[0] == MENU_MOVE_PLACE_CHARA) {
        if (!EquipmentPlace(row[1], row[2], row[3])) return;
        int index = row[3];
        int panel = row[2] == MENU_MOVE_LIST_ACTIVE_ITEM ? ITEM_MENU_PANEL_ACTIVE_ITEMS : ITEM_MENU_PANEL_EQUIPMENT;
        if (row[1] == USER_CHARA_ROBO) {
            panel = ITEM_MENU_PANEL_RIDEPOD_PARTS;
            index = int(std::ranges::find(RidepodRows, index) - RidepodRows);
        } else if (panel == ITEM_MENU_PANEL_EQUIPMENT && index >= 2) {
            // Clothes have a model preview but no weapon socket.
            if (auto *form = MenuPosData->GetFormInfo(row[1] ? "form_view01" : "form_view00"))
                form->GetPutPosXY("chara", pos[0], pos[1]);
            return;
        }
        const auto icon = inventory_browser::SlotIcon(panel, index);
        pos[0] = icon.x;
        pos[1] = icon.y;
        return;
    }
    if (phase == 0 || phase == 1) {
        const int kind = row[0];
        if (kind == MENU_MOVE_PLACE_BAG) {
            if (menu_debug_flag || MenuCommonInfo->now_mode != MENU_MODE_ITEM)
                picker::Position(pos, row[3], picker::Anchor::Icon);
            else inventory_browser::RowPosition(pos, row[3], false);
        } else if (kind == MENU_MOVE_PLACE_CURSOR) {
            MenuCommonInfo->GetItemPos(pos);
        } else if (phase == 0 && kind == MENU_MOVE_PLACE_OVERFLOW && row[3] >= 0 &&
                   std::cmp_less(row[3], std::size(local_over_flow_baseposname))) {
            if (auto *form = MenuPosData->GetFormInfo(OverFlowFormName))
                form->GetPutPosXY(local_over_flow_baseposname[row[3]], pos[0], pos[1]);
        } else if (phase == 0 && kind == MENU_MOVE_PLACE_BAIT) {
            if (auto *form = MenuPosData->GetFormInfo("form_view00"))
                form->GetPutPosXY("esa0", pos[0], pos[1]);
        }
    }
}

void CommonSetMoveItemClass(int (*table)[4]) {
    int                 goal[2]{};
    int                 start[2]{};
    int                 clear_source = false;
    CGameDataUsed      *items[2] = {nullptr, nullptr};
    MENU_ITEM_MOVE_INFO info[2];

    for (int i = 0; i < 2; i++) {
        MENU_ITEM_MOVE_INFO *move = &info[i];
        move->active = true;
        move->mode = MENU_MOVE_ITEM_COPY;

        for (int j = 0; j < 4; j++) {
            move->from[j] = table[i][j];
        }

        int *slot = table[i];

        if (move->from[0] == MENU_MOVE_PLACE_CHARA) {
            items[i] = EquipmentPlace(slot[1], slot[2], slot[3]);
        } else if (move->from[0] == MENU_MOVE_PLACE_BAG) {
            items[i] = BagPlace(slot[3]);
            clear_source = true;
        } else if (move->from[0] == MENU_MOVE_PLACE_CURSOR) {
            clear_source = true;
            items[i] = &MenuCommonInfo->have_item;
        } else if (move->from[0] == MENU_MOVE_PLACE_TEMP) {
            clear_source = false;
            items[i] = &MenuMoveTempGameDataUsed;
            move->from[0] = MENU_MOVE_PLACE_BAG;
            slot[0] = MENU_MOVE_PLACE_BAG;
        } else if (move->from[0] == MENU_MOVE_PLACE_BAIT) {
            items[i] = GetUserDataMan()->GetActiveEsa();
            clear_source = true;
        }
    }

    if (!items[0] || !items[1]) return;
    MenuMoveItemPos(table[0], start, 0);
    MenuMoveItemPos(table[1], goal, 0);
    info[0].dest = items[1];
    info[1].dest = items[0];
    dc2::memory::CopyTrackedBytes(&info[0].item, items[0], sizeof(CGameDataUsed));
    dc2::memory::CopyTrackedBytes(&info[1].item, items[1], sizeof(CGameDataUsed));

    if (info[0].from[0] == MENU_MOVE_PLACE_BAIT) {
        info[1].mode = MENU_MOVE_ITEM_ONE;
        MenuMoveItemPtr->SetMoveItemInfo(&info[1], goal, start);

        if (clear_source && items[1] != nullptr) {
            items[1]->DeleteNum(1);
        }
    } else if (info[0].item.CheckTypeEnableStack() && info[0].item.item_no == info[1].item.item_no) {
        info[1].mode = MENU_MOVE_ITEM_STACK;
        MenuMoveItemPtr->SetMoveItemInfo(&info[1], goal, start);

        if (clear_source && items[1] != nullptr) {
            items[1]->Init();
        }
    } else {
        MenuMoveItemPtr->SetMoveItemInfo(&info[0], start, goal);
        MenuMoveItemPtr->SetMoveItemInfo(&info[1], goal, start);

        if (info[0].dest != nullptr) {
            info[0].dest->Init();
        }

        if (info[1].dest != nullptr) {
            info[1].dest->Init();
        }
    }
}

void CMenuItemInfo::EnterDataMenu(unsigned int *pack) {
    int                sound_size = {};
    mgCTextureManager *textures = {};
    u8                *item_image = reinterpret_cast<u8 *>(AssetDirectoryRead(pack, "item.json", nullptr));
    int                block = tex_block[0];
    textures = &mgTexManager;
    textures->DeleteBlock(block);
    textures->EnterIMGFile(item_image, block, nullptr, nullptr);
    MenuPosData->ResetTextureInfoAll();
    dc2::text::SetMenuValue(*money_form, "num", MenuUserDataManPtr->money, dc2::text::MenuValueStyle::Price);
    Tex_BuildUpBoard = textures->GetTexture("item0", -1);
    MenuItemSpectolTransSoundBuffer = AssetDirectoryRead(pack, "SP_002.sound.json", &sound_size);

    if (MenuDCMsg[3] != nullptr) {
        int i = 0;

        do {
            dc2::text::Copy(MenuDCMsg[3]->name[0], dc2::text::View(" "));
            i += 1;
            MenuDCMsg[3]->item_mes[0] = 1;
        } while (i < 4);

        MenuDCMsg[3]->MakeMsg(-1);
    }

    MenuStatusMode = 0;
    MenuStatusTex = textures->GetTexture("mtetc", -1);
    MenuLevelUpMan.label_tex = textures->GetTexture("mt0", -1);
}

int CMenuItemInfo::GetActiveCharaIDForItemCmd() {
    short current = view_mode;

    if (current == MENU_ITEM_VIEW_MAX) {
        return USER_CHARA_MAX;
    }

    if (current == MENU_ITEM_VIEW_MONICA) {
        return USER_CHARA_MONICA;
    }

    if (current == MENU_ITEM_VIEW_WEAPON || current == MENU_ITEM_VIEW_FISHING_ROD) {
        return MenuUserDataManPtr->active_chr_no;
    }

    if (current == MENU_ITEM_VIEW_ROBO) {
        return USER_CHARA_ROBO;
    }

    if (current == MENU_ITEM_VIEW_MONSTER) {
        return USER_CHARA_MONSTER;
    }

    return USER_CHARA_MAX;
}

int CMenuItemInfo::GetActiveCharaNo() {
    int chara_no = {};

    chara_no = MenuCommonInfo->GetActiveCharaNo();

    if (chara_no == USER_CHARA_MONSTER && sub_view == 1) {
        sub_view = 0;
        chara_no = USER_CHARA_MONSTER;
    }

    return chara_no;
}

void CMenuItemInfo::ExitEnd() {
    CActionChara *field_chara = {};
    int           chara_no = {};
    CActionChara *chara = {};
    int           equip_list_no = {};
    mgCMemory    *stack = {};

    field_chara = static_cast<CActionChara *>(MenuMainScene->GetCharacter(0));

    if (sound_loaded != 0) {
        MenuCharaSoundEnter(MenuMainScene, field_chara, 1);
    }

    if (chara_reload != 0) {
        chara_no = GetActiveCharaNo();
        chara = static_cast<CActionChara *>(MenuMainScene->GetCharacter(0));
        DeleteOutLineMenu(chara, 0);
        chara->DeleteImage();
        stack = MorattaStack;
        stack->stClearUsed();
        stack->stSetLocked(false);
        chara->AllDeleteDamage();
        chara->Initialize(MorattaStack);
        AccumulateEffect.frame = nullptr;
        AccumulateEffect.unk_320 = 0;
        AccumulateEffect.mode = 0;
        chara->accume_effect = &AccumulateEffect;
        // The block's texture animations live in the arena just cleared; the model would append to them there.
        mgTexManager.DeleteTexAnime(MenuArg.chara_tex_block);
        chara->LoadPack(MainCharaReadBuffer.model, "info", MorattaStack, MorattaStack, MorattaStack,
                        MenuArg.chara_tex_block, nullptr);
        SwordEffectStack.stClearUsed();
        SwordEffectStack.stSetLocked(false);
        SetSwordBlurEffect(chara, &SwordEffectStack, chara_no);
        stack = MorattaStack;
        stack[1].stClearUsed();
        stack[1].stSetLocked(false);
        mgCTextureManager *textures = &mgTexManager;
        textures->DeleteTexAnime(MenuArg.chara_tex_block);
        chara->LoadSkin(MainCharaReadBuffer.skin, "info", "", &MorattaStack[1],
                        MenuArg.chara_tex_block);
        stack = MorattaStack;
        stack[5].stClearUsed();
        stack[5].stSetLocked(false);
        chara->LoadSkin(MainCharaReadBuffer.outline, "info", "skin3", &MorattaStack[5],
                        MenuArg.chara_tex_block);
        SetupUnitMan(MenuMainScene, GetUserDataMan(), chara_no, nullptr);
        chara->effect_man = FxScriptMan;
        int attached = 0;
        for (const CActionChara *part = chara->next; part != nullptr; part = part->next) {
            ++attached;
        }
        CT_LOG_DEBUG(Menu, "item menu exit: character={} body reloaded with {} attached parts", chara_no, attached);
    }

    equip_list_no = CheckEquipListNo(0);

    if ((equip_list_no != 0 || GetActiveCharaNo() == USER_CHARA_ROBO) && MenuMainScene != nullptr &&
        GetMenuLoopType() == MENU_LOOP_DUNGEON) {
        if (field_chara != nullptr) {
            if (equip_list_no != 0) {
                field_chara->InitScript();
            }
        }

        if (GetActiveCharaNo() == USER_CHARA_ROBO) {
            CharaSndBuffer = nullptr;
            MenuCharaSoundEnter(MenuMainScene, field_chara, 0);
            field_chara->sound_info.se_bank = Robo_Sound_ID_Save;
            field_chara->effect_man = FxScriptMan;
        }
    }

    MenuSystemDataPtr->item_board_select = MenuItem_ItemBoardTopSelect;
    MenuSystemDataPtr->item_board_top = 0;
    MenuSystemDataPtr->unk_6 = 0;
    MenuSystemDataPtr->unk_4 = 0;
    MenuSystemDataPtr->item_key_arg_no = key_arg_no;
    const int max_cursor = inventory_browser::PanelCount(key_arg_no) - 1;
    MenuSystemDataPtr->item_cursor = static_cast<s16>(std::clamp(MenuCommonInfo->cursor, -1, max_cursor));
    CopyActiveItemAndWeapon(MenuArg.active_chara_no, -1);
    ExeScript("EXITEND");
    MenuPosData->TexGetInfoClear(0x5A, 0x100);
    MenuPosData->EtcTblClear(0x1E, 0x60);
    MenuCommonInfo->have_item.Init();
    MenuMainFrameModeSet(MENU_MAIN_FRAME_OPEN, false);
}

void CMenuItemInfo::AttachFormInfo() {
    int i = {};

    for (i = 0; i < 6; i++) {
        view_form[i] = MenuPosData->GetFormInfo(ItemMenuFormNameTbl[i]);
    }

    MenuSpectolSatusCheckForm = MenuPosData->GetFormInfo("SPECHECK");
    MenuSpectolSatusCheckBGFadeForm = MenuPosData->GetFormInfo("SPEFADE");
    status_check_ready = false;

    for (i = 0; i < 2; i++) {
        CMenuPosDataForm *form = view_form[i];
        hp_bar[i] = form->GetPartInfo("hp_bar");
        if (!menu_debug_flag) {
            // Yoga owns these sockets. Keep only the authored frame, HP and bait artwork.
            for (const char *name : {"itemfrm","item0","item1","item2","item0num","item1num","item2num",
                    "wepfrm0","wepfrm1","wep0","wep1","whp00","whp01","whp10","whp11","slu1","slu2",
                    "batu0","batu1","abs0","abs1","whp0","whp1"}) {
                if (auto *part = form->GetPartInfo(const_cast<char *>(name))) part->draw_flag = false;
            }
        }
    }

    for (i = 0; i < 10; i++) {
        BuildUpFormInfoIndex[i] = view_form[2]->GetPartInfo(WepStatusInfoStrTable[i]);
    }

    BuildUpFormInfoStatusVol[0] = view_form[2]->GetPartInfo(WepStatusInfoStatusVolStrTable[0]);
    BuildUpFormInfoStatusVol[1] = view_form[2]->GetPartInfo(WepStatusInfoStatusVolStrTable[1]);

    for (i = 0; i < 8; i++) {
        BuildUpFormInfoStatusVol[i + 2] = view_form[2]->GetPartInfo(WepStatusInfoStatusVolStrTable[i + 2]);
    }

    CMenuPosDataForm *robo_form = view_form[3];
    voice_part = robo_form->GetPartInfo("VOICE");
    item_board_form = MenuPosData->GetFormInfo("itembrd");
    money_form = MenuPosData->GetFormInfo("moneybrd");
    fill_form = MenuPosData->GetFormInfo("mainform_filldmy");
    chara_poly_form[0] = MenuPosData->GetFormInfo("poly_chr0");
    chara_poly_form[1] = MenuPosData->GetFormInfo("poly_chr1");
    GiftBoxViewForm = MenuPosData->GetFormInfo("giftview");
}

namespace {
/**
 * Owns the inventory repair controller and the allocator lifetimes of its effects and model.
 */
std::unique_ptr<CRepairManager> inventory_repair_manager;
} // namespace

CRepairManager &dc2::menu::CreateInventoryRepairManager() {
    ResetInventoryRepairManager();
    inventory_repair_manager = std::make_unique<CRepairManager>();
    inventory_repair_manager->Initialize();
    MenuRepairMan = inventory_repair_manager.get();
    return *MenuRepairMan;
}

void dc2::menu::ResetInventoryRepairManager() {
    if (MenuRepairMan == inventory_repair_manager.get()) {
        MenuRepairMan = nullptr;
    }
    inventory_repair_manager.reset();
}

void CMenuItemInfo::MenuModeMalloc(mgCMemory *stack) {
    if (stack == nullptr) {
        throw std::invalid_argument("inventory objects require a workspace");
    }
    constexpr auto character_blocks = static_cast<std::size_t>(dc2::memory::ArrayQuadwords<CActionChara>(1).value_or(0));
    constexpr auto background_blocks = static_cast<std::size_t>(dc2::memory::ArrayQuadwords<MENU_BGREAD_INFO2>(1).value_or(0));
    constexpr auto move_blocks = static_cast<std::size_t>(dc2::memory::ArrayQuadwords<CMenuMoveItem>(1).value_or(0));
    constexpr auto effect_blocks = static_cast<std::size_t>(dc2::memory::ArrayQuadwords<CMenuEffect>(1).value_or(0));
    constexpr auto streak_count = 8;
    constexpr auto streak_blocks = static_cast<std::size_t>(dc2::memory::ArrayQuadwords<CEffVerticalLine>(streak_count).value_or(0));
    constexpr auto required_blocks = (MENU_CHARA_LOAD_MAX + 1) * character_blocks + MENU_CHARA_LOAD_MAX * background_blocks +
                                     move_blocks + 2 * effect_blocks + streak_blocks;
    const auto     bytes = dc2::memory::RemainingBytes(*stack);
    if (stack->lock != 0 || bytes.size() / sizeof(u_long128) <= required_blocks ||
        !MenuItemMemory2.stShareBuffer(*stack, std::span(stack->stGetTop(), bytes.size() / sizeof(u_long128)))) {
        throw std::length_error("inventory objects do not fit their workspace");
    }

    for (auto &character : MenuActionChara) {
        character = dc2::memory::NewObject<CActionChara>(MenuItemMemory2);
        if (character == nullptr) {
            throw std::length_error("inventory character does not fit its workspace");
        }
        character->Initialize(nullptr);
    }
    std::array<int, MENU_CHARA_LOAD_MAX> wanted{};
    wanted.fill(1);
    MenuBGReadInfo2Malloc(&MenuItemMemory2, wanted.data());

    MenuMoveItemPtr = dc2::memory::NewObject<CMenuMoveItem>(MenuItemMemory2);
    SpectolFrame = dc2::memory::NewObject<CActionChara>(MenuItemMemory2);
    if (MenuMoveItemPtr == nullptr || SpectolFrame == nullptr) {
        throw std::length_error("inventory animation objects do not fit their workspace");
    }
    MenuMoveItemPtr->AttachForm();
    for (auto &effect : MenuEffect) {
        effect = dc2::memory::NewObject<CMenuEffect>(MenuItemMemory2, CMenuEffect{});
        if (effect == nullptr) {
            throw std::length_error("inventory effects do not fit their workspace");
        }
        effect->Initialize();
    }
    dc2::menu::CreateInventoryRepairManager();
    MenuLevelUpMan.Initialize();
    InitBuildUpInfoEffect(&MenuItemMemory2, mgTexManager.GetTexture("menueff0", -1), streak_count, 20.0f);
    const auto remaining = dc2::memory::RemainingBytes(MenuItemMemory2);
    if (!MenuItemMemory.stShareBuffer(MenuItemMemory2, std::span(MenuItemMemory2.stGetTop(), remaining.size() / sizeof(u_long128)))) {
        throw std::length_error("inventory model workspace is unavailable");
    }
}

void CMenuItemInfo::CalcTex() {
    /**
     *
     * Page that each page form shows.
     *
     */
    static u8 itemmenu_calcmode_tbl[6] = {MENU_ITEM_VIEW_MAX, MENU_ITEM_VIEW_MONICA, MENU_ITEM_VIEW_WEAPON,
                                          MENU_ITEM_VIEW_ROBO, MENU_ITEM_VIEW_MONSTER, MENU_ITEM_VIEW_FISHING_ROD};

    int slot = {};
    if (menu_debug_flag) {
        int slot = MenuCommonInfo->cursor, first = MenuCommonInfo->top_line;
        picker::Bind(slot, first, MenuItemBoardTotalNum, picker::Page::Bag, key_arg_no == ITEM_MENU_PANEL_BAG);
    }
    int cursor = MenuCommonInfo->cursor;
    /**
     *
     * Previous preview movement state used when refreshing character data.
     *
     */
    static s8 checkmoveFlag = 0;
    int       i = {};
    int       check_move = MenuMoveItemPtr->CheckMove();
    int       view_flag[6];

    // Every page form but the shown page's slides out; the shown page's slides in.
    for (i = 0; i < 6; i++) {
        if (itemmenu_calcmode_tbl[i] != view_mode) {
            view_form[i]->SetAction("\x8A\x4F\x82\xD6");
        } else {
            view_form[i]->SetAction("\x92\x86\x82\xD6");

            if (mode == MENU_ASK_MODE_CLOSE && CheckTrushMenu() == 0 && item_consumed == false) {
                view_form[i]->SetAction("\x8A\x4F\x82\xD6");
            }
        }

        view_flag[i] = -1;
    }

    MenuItemInfoCursorSet(CMenuItemInfoPt->mode);

    if (view_form[0]->x < -180.0f) {
        view_form[0]->draw_flag = false;
    } else {
        view_form[0]->draw_flag = true;

        if (view_form[0]->rgba[3] <= 0) {
            view_form[0]->draw_flag = false;
        }

        MenuItemCharaViewCheck(MenuUserParam.chara[0], 0, view_flag[0]);
    }

    if (view_form[1]->x < -180.0f) {
        view_form[1]->draw_flag = false;
    } else {
        view_form[1]->draw_flag = true;

        if (view_form[1]->rgba[3] <= 0) {
            view_form[1]->draw_flag = false;
        }

        MenuItemCharaViewCheck(MenuUserParam.chara[1], 1, view_flag[0]);
    }

    if (view_form[2]->x < -172.0f) {
        view_form[2]->draw_flag = false;
    } else {
        view_form[2]->draw_flag = true;
        MenuPosFormValueSetWeapon(view_weapon);
    }

    if (view_form[3]->x < -172.0f) {
        view_form[3]->draw_flag = false;
    } else {
        view_form[3]->draw_flag = true;
        MenuPosFormValueSetCharaRobo(MenuUserParam.robo, view_flag[3]);
    }

    if (view_form[4]->x < -172.0f) {
        view_form[4]->draw_flag = false;
    } else {
        view_form[4]->draw_flag = true;
        MenuPosFormValueSetMonster(MenuUserParam.monster1, MenuUserParam.chara[1]);
    }

    if (view_form[5] != nullptr) {
        if (view_form[5]->x < -172.0f) {
            view_form[5]->draw_flag = false;
        } else {
            view_form[5]->draw_flag = true;
            MenuPosFormValueSetFishingRod(view_weapon);
        }
    }

    for (i = 0; i < 2; i++) {
        if (i != view_mode) {
            view_form[i]->SetRGBACalcParam(3, -4, 0);
        } else {
            view_form[i]->SetRGBACalcParam(3, 6, 0x80);
        }
    }

    s16 reference_ids[6] = {0, 1, view_chara, 2, 3, view_chara};
    int held_item_no = MenuCommonInfo->have_item.item_no;
    int reference_id = reference_ids[view_mode];
    int reference_no = -1;

    if (view_mode == MENU_ITEM_VIEW_WEAPON || view_mode == MENU_ITEM_VIEW_FISHING_ROD) {
        reference_id = 4;
        reference_no = 0;
    } else if (held_item_no <= 0) {
        if (key_arg_no == ITEM_MENU_PANEL_EQUIPMENT || key_arg_no == ITEM_MENU_PANEL_RIDEPOD_PARTS) {
            reference_no = cursor;
        }
    } else {
        int held_type = GetItemDataType(held_item_no);

        for (slot = 0; slot < 4; slot++) {
            if (held_type == SearchEquipType(reference_id, slot)) {
                reference_no = slot;
            }
        }
    }

    CActionChara *chara = MenuActionChara[0];
    menu_camera_reference_id = reference_id;
    menu_camera_reference_no = !menu_debug_flag && (view_mode == MENU_ITEM_VIEW_MAX || view_mode == MENU_ITEM_VIEW_MONICA)
                                   ? -1 : reference_no;

    if (chara != nullptr) {
        chara_poly_form[0]->ambient[0] = 64.0f;
        chara_poly_form[0]->ambient[1] = 64.0f;
        chara_poly_form[0]->ambient[2] = 64.0f;
        chara_poly_form[0]->ambient[3] = 128.0f;

        switch (view_mode) {
            case MENU_ITEM_VIEW_MAX:
            case MENU_ITEM_VIEW_MONICA:
                if (reference_id == 1) {
                    sceVu0FVECTOR rotation;
                    chara->GetRotation(rotation);

                    if (reference_no == 2) {
                        if (rotation[1] < PI) {
                            rotation[1] += 0.15707964f;
                        } else {
                            rotation[1] = PI;
                        }
                    } else {
                        if (rotation[1] > 0.0f) {
                            rotation[1] -= 0.15707964f;
                        } else {
                            rotation[1] = 0.0f;
                        }
                    }

                    chara->SetRotation(rotation);
                }

                MenuWeaponRealStepEnvFunc(MenuWeaponEnvSetChara, MenuWeaponEnvSetListNo);
                break;
            case MENU_ITEM_VIEW_ROBO:
            case MENU_ITEM_VIEW_MONSTER:
                AddRotationCharaY(chara, 0.01308997f);
                break;
            case MENU_ITEM_VIEW_WEAPON:
            case MENU_ITEM_VIEW_FISHING_ROD:
                if (itemmenu_chr_rotflag != 0) {
                    AddRotationCharaY(chara, 0.01308997f);
                    MenuWeaponRealStepEnvFunc(MenuWeaponEnvSetChara, MenuWeaponEnvSetListNo);
                }

                break;
        }
    }

    int fusing = false;
    int spectol_view = false;
    int chara_view = false;

    if ((view_mode == MENU_ITEM_VIEW_WEAPON || view_mode == MENU_ITEM_VIEW_FISHING_ROD) && SpectolInfo[0] != nullptr && view_weapon == SpectolInfo[0]) {
        spectol_view = true;
    }

    if (view_mode == MENU_ITEM_VIEW_MAX || view_mode == MENU_ITEM_VIEW_MONICA) {
        chara_view = true;
    }

    int effect_pos[2]{};

    if (mode == MENU_ASK_MODE_FUSION && step > 0) {
        if (step == 1) {
            fusing = true;
        }

        if (menu_debug_flag) picker::Position(effect_pos, trans_spectol_pos, picker::Anchor::Icon);
        else inventory_browser::RowPosition(effect_pos, trans_spectol_pos, false);

        if (key_arg_no == ITEM_MENU_PANEL_BAG) {
            MenuEffect[0]->base_info[0] = effect_pos[0];
            MenuEffect[0]->base_info[1] = effect_pos[1];
        } else if ((spectol_view || (chara_view && sub_view >= 0 && sub_view < 2)) &&
                   MenuActionChara[0] && SpectolFusionTargetChara == MenuActionChara[0] &&
                   chara_poly_form[0] != nullptr && chara_poly_form[0]->draw_flag != 0) {
            mgCFrame *frame = nullptr;

            if (spectol_view != 0) {
                frame = MenuActionChara[0]->GetFrame();
            }

            if (chara_view != 0) {
                frame = MenuActionChara[0]->SearchObject(
                    focusnametbl[sub_view * 4 + SpectolFusion_LeftOrRight]);
            }

            if (!frame) frame = MenuActionChara[0]->GetFrame();
            if (frame) {
                // A hand is a child bone. Project its animated world origin, not its local translation.
                sceVu0FMATRIX view;
                sceVu0FVECTOR camera, point;
                MenuDrawEnv->camera.GetCameraMatrix(view);
                MenuDrawEnv->camera.GetPos(camera);
                mgSetViewMatrix(view, camera);
                frame->GetWorldPosition0(point);
                sceVu0IVECTOR screen_pos{};
                mgTransWorldScreen(screen_pos, point);
                const auto model = menuworld::ItemModelOffset();
                float x = screen_pos[0] / 16.f, y = screen_pos[1] / 16.f;
                if (mgPortRendererReady()) {
                    const gfx::UiAnchorScope layer({.layer = gfx::UiLayer::Menu});
                    const auto scene = gfx::GetLogicalMapping(gfx::kMainTarget);
                    const auto ui = gfx::GetUiMapping(gfx::kMainTarget);
                    if (ui.scale_x > 0 && ui.scale_y > 0) {
                        x = (x * scene.scale_x + scene.offset_x - ui.offset_x) / ui.scale_x;
                        y = (y * scene.scale_y + scene.offset_y - ui.offset_y) / ui.scale_y;
                    }
                }
                effect_pos[0] = std::lround(x) + model.x;
                effect_pos[1] = std::lround(y) + model.y;
            }
            MenuEffect[0]->base_info[0] = effect_pos[0];
            MenuEffect[0]->base_info[1] = effect_pos[1];
        }

        MenuEffect[1]->base_info[0] = effect_pos[0];
        MenuEffect[1]->base_info[1] = effect_pos[1];
    }

    if (mode == MENU_ASK_MODE_SPECTOL && step > 0) {
        if (menu_debug_flag) picker::Position(effect_pos, ask_para.arg0, picker::Anchor::Effect);
        else inventory_browser::RowPosition(effect_pos, ask_para.arg0, true);
        MenuEffect[0]->base_info[0] = effect_pos[0];
        MenuEffect[0]->base_info[1] = effect_pos[1];
        if (menu_debug_flag) picker::Position(effect_pos, trans_spectol_pos, picker::Anchor::Effect);
        else inventory_browser::RowPosition(effect_pos, trans_spectol_pos, true);
        MenuEffect[0]->base_info[4] = effect_pos[0];
        MenuEffect[0]->base_info[5] = effect_pos[1];
    }

    FusionColor(fusing, spectol_view, chara_poly_form[0]->ambient);

    if (view_mode == MENU_ITEM_VIEW_WEAPON || view_mode == MENU_ITEM_VIEW_FISHING_ROD) {
        SpectolFrameCalc(MenuActionChara[0], fusing && spectol_view);
        CMenuPosDataForm *poly_form = chara_poly_form[1];
        poly_form->draw_flag = (fusing && spectol_view) != 0;
    }

    int   item_mes[6] = {10, 11, 1, 1, 1, 1};
    int   volumes[6] = {0};
    char *names[8] = {" ", " ", " ", " ", " ", " ", " "};

    if (view_weapon != nullptr) {
        names[2] = view_weapon->GetName(ITEM_NAME_TYPE_LEVEL);
        names[5] = names[2];
    }

    if (MenuUserDataManPtr != nullptr) {
        names[3] = MenuUserDataManPtr->GetRoboName();
    }

    int monster_id = GetUserDataMan()->monster_id;

    if (0 <= monster_id) {
        names[4] = GetMonsterName(monster_id);
        MOS_CHANGE_PARAM *badge = MenuUserDataManPtr->GetMonsterBajjiDataPtrMosId(monster_id);

        if (badge != nullptr) {
            volumes[0] = badge->level + 1;
        }
    }

    CDC2Mes *status_mes = MenuDCMsg[3];
    status_mes->value_sign = 0;

    if (view_form[0]->rgba[3] < 0x80) {
        item_mes[0] = 1;
    }

    if (view_form[1]->rgba[3] < 0x80) {
        item_mes[1] = 1;
    }

    int name_pos[6][2];
    int mes_index = 0;

    for (i = 0; i < 6; i++) {
        view_form[i]->GetPutPosXY("name", name_pos[i][0], name_pos[i][1]);
        name_pos[i][1] += 4;
        if (i < 2 && !menu_debug_flag) {
            const auto statusOffset = ItemStatusOffset();
            name_pos[i][0] += statusOffset.x;
            name_pos[i][1] += statusOffset.y;
        }
        // All six names share one message form. A hidden page's name must
        // disappear with that page even if layout reordering brings its
        // parked animation coordinates back inside the viewport.
        if (!view_form[i]->draw_flag) {
            name_pos[i][1] = static_cast<int>(mgPortVisibleUiExtent(gfx::kMainTarget).top)
                             - std::max(32, static_cast<int>(status_mes->font_h) * 2);
        }

        if (i == 2) {
            continue;
        }

        if (name_pos[i][0] - menuworld::ItemFormOffset(*view_form[i]).x < 10) {
            item_mes[mes_index] = 1;
        }

        mes_index++;
    }

    status_mes->SetMsgItemNo(item_mes, 6);
    status_mes->SetMsgItemNo(names, 6);
    status_mes->SetMsgVolumeNo(volumes, 2);
    status_mes->SetMsgItemPos(&name_pos[0][0], 6);
    status_mes->MakeMsg(0x91);
    CDC2Mes *info_mes = MenuDCMsg[0];
    int      insert_mes[6] = {-1, -1, -1, -1, -1, -1};
    int      key_no = key_arg_no;
    int      mes_no = key_no;

    switch (view_mode) {
        case MENU_ITEM_VIEW_MAX:
        case MENU_ITEM_VIEW_MONICA:
            if (key_no == ITEM_MENU_PANEL_CHARA) {
                mes_no = 0x6A;
                insert_mes[0] = sub_view + 10;
                info_mes->SetMsgItemNo(insert_mes, 20);
            }

            break;
        case MENU_ITEM_VIEW_WEAPON: {
            s16 slot_mes[2] = {10000, 22};

            if (key_no == ITEM_MENU_PANEL_WEAPON) {
                mes_no = GetItemMessageNo(view_chara, 1);
            } else if (key_no != ITEM_MENU_PANEL_BAG) {
                mes_no = cursor + (slot_mes[key_no - 4U] + 100);
                info_mes->SetMsgItemNo(insert_mes, 4);
            }

            break;
        }
        case MENU_ITEM_VIEW_ROBO:
            if (key_no == ITEM_MENU_PANEL_RIDEPOD) {
                insert_mes[0] = 12;
                mes_no = 0x6A;
                info_mes->SetMsgItemNo(insert_mes, 20);
            }

            break;
        case MENU_ITEM_VIEW_MONSTER: {
            char *monster_name[1] = {nullptr};
            mes_no = 0x6C;
            monster_name[0] = GetMonsterName(GetUserDataMan()->monster_id);
            info_mes->SetMsgItemNo(monster_name, 1);
            break;
        }
        case MENU_ITEM_VIEW_FISHING_ROD:
            mes_no = cursor + 0x85;

            if (key_no == ITEM_MENU_PANEL_FISHING_ROD) {
                mes_no = GetItemMessageNo(view_chara, 1);
            }

            break;
    }

    CGameDataUsed *item = SearchNowPosItemExist();

    if (item != nullptr) {
        info_mes->MakeMsg(item);
        CGameDataUsed *held = &MenuCommonInfo->have_item;

        if (held->item_no == ITEM_ID_SPECTOL && item != nullptr) {
            info_mes->MakeMsg(held, item);
        }
    } else {
        info_mes->MakeMsg(mes_no);
    }

    NowGiftBoxPtr = SearchNowPosItemExist();

    if (GiftBoxViewForm != nullptr) {
        int gift_pos[2]{};

        if (key_arg_no == ITEM_MENU_PANEL_BAG) {
            if (menu_debug_flag) picker::Position(gift_pos, cursor, picker::Anchor::Icon);
            else inventory_browser::RowPosition(gift_pos, cursor, false);
        } else if (key_arg_no == ITEM_MENU_PANEL_ACTIVE_ITEMS) {
            const auto icon = inventory_browser::SlotIcon(ITEM_MENU_PANEL_ACTIVE_ITEMS, std::clamp<int>(cursor, 0, 2));
            gift_pos[0] = icon.x;
            gift_pos[1] = icon.y;
        }

        CMenuPosDataForm *gift_form = GiftBoxViewForm;
        gift_form->x = gift_pos[0];
        gift_form->y = gift_pos[1];

        if (mode == MENU_ASK_MODE_CLOSE) {
            NowGiftBoxPtr = nullptr;
        }
    }

    if (check_move != checkmoveFlag) {
        if (view_mode == MENU_ITEM_VIEW_MAX) {
            MenuItemCharaDataLoadEndCheckAfter(MenuCharaBuild2, USER_CHARA_MAX);
        } else if (view_mode == MENU_ITEM_VIEW_MONICA) {
            MenuItemCharaDataLoadEndCheckAfter(MenuCharaBuild2, USER_CHARA_MONICA);
        } else if (view_mode == MENU_ITEM_VIEW_ROBO) {
            MenuItemCharaDataLoadEndCheckAfter(MenuCharaBuild2, USER_CHARA_ROBO);
        }
    }

    checkmoveFlag = check_move;
    EffectDrawCheck(item_board_form);
}

void CMenuItemInfo::CalcCursorPosition() {
    /**
     *
     * Cursor frame type for each key layout.
     *
     */
    static s8 wakutypeTbl[ITEM_MENU_PANEL_NUM] = {1, 1, 0, -1, -1, -1, -1, 1, -1, -1, -1, 1};

    /**
     *
     * Cursor frame width and height for each key layout.
     *
     */
    static s8 waku_infotbl[ITEM_MENU_PANEL_NUM][2] = {
        {72, 72},
        {82, 82},
        {36, 42},
        {0,  0 },
        {0,  0 },
        {80, 40},
        {0,  0 },
        {72, 72},
        {0,  0 },
        {0,  0 },
        {0,  0 },
        {66, 66}
    };

    const bool native = !menu_debug_flag && (key_arg_no == ITEM_MENU_PANEL_BAG ||
        key_arg_no == ITEM_MENU_PANEL_ACTIVE_ITEMS || key_arg_no == ITEM_MENU_PANEL_EQUIPMENT ||
        key_arg_no == ITEM_MENU_PANEL_RIDEPOD_PARTS);
    if (mode == MENU_ASK_MODE_CLOSE || native || key_arg_no < 0 || key_arg_no >= ITEM_MENU_PANEL_NUM ||
        sub_view < 0 || sub_view >= 2) {
        MenuCommonInfo->SetWakuType(-1);
        return;
    }

    char              name[0x20];
    CMenuPosDataForm *form = nullptr;
    int               pos[2] = {0, 0};
    int               cursor = {};
    int               arg_no = key_arg_no;
    cursor = MenuCommonInfo->cursor;
    int waku_no = arg_no;

    CMenuPosDataForm *forms[ITEM_MENU_PANEL_NUM] = {view_form[sub_view], view_form[sub_view], item_board_form,
        view_form[sub_view], view_form[2], view_form[2], view_form[3], view_form[3], view_form[4],
        view_form[5], view_form[5], view_form[sub_view]};
    form = forms[arg_no];
    if (!form || ((arg_no == ITEM_MENU_PANEL_WEAPON_STATS || arg_no == ITEM_MENU_PANEL_FISHING_ROD_STATS) &&
                  (cursor < 0 || cursor >= 10))) {
        MenuCommonInfo->SetWakuType(-1);
        return;
    }

    form->GetPutPosXY(nullptr, pos[0], pos[1]);
    int msg_pos[2];

    if (arg_no == ITEM_MENU_PANEL_BAG) {
        picker::Position(pos, cursor, picker::Anchor::Cursor);
        msg_pos[0] = pos[0];
        msg_pos[1] = pos[1];
    } else {
        char part_name[0x20];
        int  offset[2] = {0, 0};

        if (arg_no == ITEM_MENU_PANEL_WEAPON || arg_no == ITEM_MENU_PANEL_FISHING_ROD) {
            dc2::text::Copy(part_name, dc2::text::View("chrpos"));

            if (form != nullptr) {
                form->GetPutPosXY(part_name, pos[0], pos[1]);
                pos[0] += offset[0];
                pos[1] += offset[1];
            }
        } else if (arg_no == ITEM_MENU_PANEL_WEAPON_STATS || arg_no == ITEM_MENU_PANEL_FISHING_ROD_STATS) {
            dc2::text::Copy(part_name, dc2::text::View(WepStatusInfoStrTable[cursor]));

            if (form != nullptr) {
                form->GetPutPosXY(part_name, pos[0], pos[1]);
                pos[0] += offset[0];
                pos[1] += offset[1];
            }
        } else if (arg_no == ITEM_MENU_PANEL_ACTIVE_ITEMS) {
            std::snprintf(name, sizeof(name), "c_i%d", cursor);
            form->GetPutPosXY(name, pos[0], pos[1]);
            pos[1] -= 8;
        } else if (arg_no == ITEM_MENU_PANEL_EQUIPMENT || arg_no == ITEM_MENU_PANEL_RIDEPOD_PARTS) {
            int no = cursor;

            if (cursor < 0 || cursor > 1) {
                no = 0;
            }

            std::snprintf(name, sizeof(name), "c_w%d", no);
            form->GetPutPosXY(name, pos[0], pos[1]);
        } else if (arg_no == ITEM_MENU_PANEL_CHARA || arg_no == ITEM_MENU_PANEL_RIDEPOD || arg_no == ITEM_MENU_PANEL_MONSTER) {
            form->GetPutPosXY("chr_cur", pos[0], pos[1]);
        } else if (arg_no == ITEM_MENU_PANEL_FISHING_BAIT) {
            form->GetPutPosXY("esac", pos[0], pos[1]);
        }

        msg_pos[0] = pos[0];
        msg_pos[1] = pos[1];
    }

    if (mode == MENU_ASK_MODE_NONE) {
        for (int i = 0; i < 10; i++) {
            if (!BuildUpFormInfoIndex[i]) continue;
            BuildUpFormInfoIndex[i]->rgba[0] = 0x80;
            BuildUpFormInfoIndex[i]->rgba[1] = 0x80;
            BuildUpFormInfoIndex[i]->rgba[2] = 0x80;
        }
    }

    if (arg_no == ITEM_MENU_PANEL_WEAPON_STATS && BuildUpFormInfoIndex[cursor]) {
        BuildUpFormInfoIndex[cursor]->rgba[0] = 0xA4;
        BuildUpFormInfoIndex[cursor]->rgba[1] = 0xA4;
        BuildUpFormInfoIndex[cursor]->rgba[2] = 0xA4;
    }

    if (BuildUpWeaponInfo.mode != 0) {
        pos[0] = BuildUpNameXY[BuildUpWeaponInfo.select_no][0] - 0x20;
        pos[1] = BuildUpNameXY[BuildUpWeaponInfo.select_no][1];
    }

    if (menu_debug_flag != 0 && key_arg_no == ITEM_MENU_PANEL_BAG) {
        pos[0] = 0x64;
        pos[1] = 0x50;
    }

    MenuItemCommandDir = -1;

    if (mode == MENU_ASK_MODE_ITEM_COMMAND) {
        if (!inventory_browser::CommandsActive(*this)) SetItemCmdMsgPos(msg_pos);
    }

    int cursor_offset[2] = {0, 0};

    if (arg_no < ITEM_MENU_PANEL_NUM) {
        std::snprintf(name, sizeof(name), "cur_off%d", arg_no);
        MenuPosData->GetEtcTblValue(name, cursor_offset[0], cursor_offset[1]);
    }

    MenuCommonInfo->MenuPosStep(pos, cursor_offset);

    if (MenuCommonInfo->cursor_form->draw_flag == false) {
        waku_no = -1;
    }

    if (waku_no >= 0) {
        MenuCommonInfo->SetWakuWH(wakutypeTbl[arg_no], waku_infotbl[waku_no][0], waku_infotbl[waku_no][1]);
        MenuCommonInfo->SetWakuType(wakutypeTbl[arg_no]);
    } else {
        MenuCommonInfo->SetWakuType(-1);
    }

    if (reset_cursor_pos) {
        MenuCommonInfo->MenuSetPos(pos[0], pos[1]);
        reset_cursor_pos = false;
    }
}

void CBaseMenuClass::EffectDrawCheck(CMenuPosDataForm *) {
    // The list paints the live row. Effect clocks must also run for equipped
    // targets and filtered items that have no corresponding visible row.
    if (!MenuEffect[0]) return;
    const int effect = MenuEffect[0]->type;
    if (mode == MENU_ASK_MODE_SPECTOL && step == 1 && effect == MENU_EFFECT_TYPE_SPECTOL_FLASH) {
        trans_spectol_rgb = static_cast<int>(128.0f + 96.0f * sinf(0.05235988f * trans_spectol_cnt));
        trans_spectol_cnt += 1.0f;
    } else if (mode == MENU_ASK_MODE_FUSION) {
        if (effect == MENU_EFFECT_TYPE_FUSION_SWIRL && step == 1) trans_spectol_cnt += 1.0f;
        if (MenuEffect[1] && MenuEffect[1]->run && MenuEffect[1]->info)
            MenuEffect[1]->info->alpha = fusion_ambient[3] / 3.0f;
    }
}

int MenuItemInit(mgCMemory *stack, int *tex_block, int mode);

/**
 *
 * Handles debug controls for item previews, character parameters and equipment.
 *
 */
static void MenuItemDebugKey() {
    /**
     *
     * Character-status flags offered by the debug preview.
     *
     */
    static u32 table[7] = {CHARA_STATUS_POISON, CHARA_STATUS_SLOW, CHARA_STATUS_CURSE, CHARA_STATUS_STOP, CHARA_STATUS_POWER, CHARA_STATUS_STONE, CHARA_STATUS_DRY};

    /**
     *
     * Fallback model path used when the selected item has no model.
     *
     */
    static char    dbox_path[] = "item/d_box.gltf";
    float          rotation[4];
    s32            file_size = {};
    s32            buttons = {};
    CGameDataUsed *item = {};

    buttons = MenuCommonInfo->CheckPushButton();
    item = CMenuItemInfoPt->view_weapon;

    switch (CMenuItemInfoPt->key_arg_no) {
        case ITEM_MENU_PANEL_BAG:
            if (MenuDebugModelDrawFlag == 0) {
                s32              direction = {};
                mgCCameraFollow *camera = {};
                CActionChara    *model = {};
                s32              count_step = {};
                s32              item_no = {};
                s32              model_loaded = {};
                void            *buffer = {};
                s32              stack_used_before_load = {};

                direction = MenuCommonInfo->CheckSelectKey();

                if (direction & MENU_SELECT_KEY_R1) {
                    CMenuItemInfoPt->debug_item_no += 0x40;
                }

                if (direction & MENU_SELECT_KEY_L1) {
                    CMenuItemInfoPt->debug_item_no -= 0x40;
                }

                if (direction & MENU_SELECT_KEY_UP) {
                    CMenuItemInfoPt->debug_item_no -= 8;
                }

                if (direction & MENU_SELECT_KEY_DOWN) {
                    CMenuItemInfoPt->debug_item_no += 8;
                }

                if (direction & MENU_SELECT_KEY_RIGHT) {
                    CMenuItemInfoPt->debug_item_no += 1;
                }

                if (direction & MENU_SELECT_KEY_LEFT) {
                    CMenuItemInfoPt->debug_item_no -= 1;
                }

                count_step = 1;

                if (GamePad__2.On(PAD_CROSS)) {
                    count_step = 5;
                }

                if (direction & MENU_SELECT_KEY_R2) {
                    CMenuItemInfoPt->debug_item_count += count_step;
                }

                if (direction & MENU_SELECT_KEY_L2) {
                    CMenuItemInfoPt->debug_item_count -= count_step;
                }

                if (CMenuItemInfoPt->debug_item_count <= 0) {
                    CMenuItemInfoPt->debug_item_count = 1;
                }

                if (CMenuItemInfoPt->debug_item_count > 0x64) {
                    CMenuItemInfoPt->debug_item_count = 0x64;
                }

                if (CMenuItemInfoPt->debug_item_no <= 0) {
                    CMenuItemInfoPt->debug_item_no = 1;
                }

                item_no = CMenuItemInfoPt->debug_item_no;

                if (GetGameDataPt()->max_item_no < item_no) {
                    CMenuItemInfoPt->debug_item_no = GetGameDataPt()->max_item_no;
                }

                debug_common_data = GetCommonItemData(CMenuItemInfoPt->debug_item_no);

                if (GamePad__2.Down(PAD_TRIANGLE)) {
                    MenuSePlay(SYSTEM_SE_DECIDE);
                    DebugGetItem(nullptr, 0);
                    CheckEnableHaveItemNum();
                }

                if (buttons & MENU_PUSH_BUTTON_DECIDE) {
                    if (debug_common_data != nullptr) {
                        MenuUserDataManPtr->GetItemNotOver(
                            CMenuItemInfoPt->debug_item_no,
                            CMenuItemInfoPt->debug_item_count);

                        if (CheckItemOver() &&
                            (MenuCommonInfo->open_type == MENU_OPEN_MAIN_TOWN ||
                             MenuCommonInfo->open_type == MENU_OPEN_MAIN_DUNGEON)) {
                            MenuCommonInfo->open_type += 0x10;
                            ItemOverFlowCheckFlag = true;
                        }

                        if (CheckTrushMenu()) {
                            MenuItemBoardTotalNum = GetNowBagMax(ITEM_BOARD_ALL);
                            MenuItem_ItemBoardTopSelect = GetNowBagMax(ITEM_BOARD_MAIN);
                        }

                        CheckEnableHaveItemNum();
                    }
                } else if (buttons & MENU_PUSH_BUTTON_L3) {
                    GameItemDataManage.LoadData();
                    GameItemDataManage.LoadItemSystemMes(LanguageCode);
                } else if (buttons & MENU_PUSH_BUTTON_SQUARE) {
                    MenuDebugStack.stClearUsed();
                    MenuDebugStack.stSetLocked(false);
                    MenuDebugCamera = nullptr;
                    MenuDebugItemModel = nullptr;
                    MenuDebugModelDrawFlag = 1;

                    camera = new (MenuDebugStack.Alloc(sizeof(mgCCameraFollow) / 16 + 2))
                        mgCCameraFollow(40.0f, 30.0f, 0.0f, 8.0f);
                    MenuDebugCamera = camera;

                    MenuDebugItemModel = model = new (MenuDebugStack.Alloc(sizeof(CActionChara) / 16 + 2)) CActionChara;
                    model->Initialize(nullptr);
                    MenuDebugStack.Align64();

                    buffer = MenuDebugStack.stGetTop();
                    model_loaded = false;

                    if (debug_common_data != nullptr) {
                        const auto model_path = ItemFilePath(CMenuItemInfoPt->debug_item_no, 0);

                        std::string owned_model_path = model_path.value_or("");
                        if (!owned_model_path.empty() &&
                            LoadFile2(owned_model_path.data(), dc2::memory::RemainingBytes(MenuDebugStack),
                                      &file_size, LOAD_FILE_READ)) {
                            MenuDebugStack.Alloc(file_size / 16 + 1);
                            stack_used_before_load = MenuDebugStack.stack_used;
                            mgTexManager.DeleteBlock(CMenuItemInfoPt->tex_block[4]);
                            MenuDebugItemModel->LoadPack(static_cast<u_int *>(buffer), "info", &MenuDebugStack,
                                                         &MenuDebugStack, &MenuDebugStack,
                                                         CMenuItemInfoPt->tex_block[4], nullptr);
                            MenuDebugItemModel->SetPosition(0.0f, 0.0f, 0.0f);
                            MenuDebugItemModel->SetScale(1.0f, 1.0f, 1.0f);
                            MenuDebugCamera->SetRef(0.0f, 0.0f, 0.0f);
                            MenuDebugCamera->SetPos(0.0f, 0.0f, 100.0f);
                            MenuDebugSize = MenuDebugStack.stack_used - stack_used_before_load;
                            MenuDebugSize = MenuDebugSize * 16 / 1024;
                            model_loaded = true;
                        }
                    }

                    if (model_loaded == false) {
                        buffer = MenuDebugStack.stGetTop();
                        LoadFile2(dbox_path, dc2::memory::RemainingBytes(MenuDebugStack), &file_size, LOAD_FILE_READ);
                        MenuDebugStack.Alloc(file_size / 16 + 1);
                        stack_used_before_load = MenuDebugStack.stack_used;
                        mgTexManager.DeleteBlock(CMenuItemInfoPt->tex_block[4]);
                        MenuDebugItemModel->LoadPack(static_cast<u_int *>(buffer), "info", &MenuDebugStack,
                                                     &MenuDebugStack, &MenuDebugStack,
                                                     CMenuItemInfoPt->tex_block[4], nullptr);
                        MenuDebugItemModel->SetPosition(0.0f, 0.0f, 0.0f);
                        MenuDebugItemModel->SetScale(1.0f, 1.0f, 1.0f);
                        MenuDebugItemModel->Step();
                        MenuDebugCamera->SetRef(0.0f, 0.0f, 0.0f);
                        MenuDebugCamera->SetPos(0.0f, 0.0f, 100.0f);
                        MenuDebugSize = MenuDebugStack.stack_used - stack_used_before_load;
                        MenuDebugSize = MenuDebugSize * 16 / 1024;
                    }

                    if (MenuDebugModel_AdjustFlag != 0 && MenuDebugItemModel != nullptr) {
                        float scale =
                            MenuAdjustPolygonScale(MenuDebugItemModel->CObjectFrame::frame, 7.0f);
                        MenuDebugItemModel->SetScale(scale, scale, scale);
                    }

                    GamePad__2.MenuModeOff();
                }
            } else if (MenuDebugModelDrawFlag == 1) {
                if (MenuDebugItemModel != nullptr) {
                    float x = {};
                    float y = {};
                    s32   camera_control = {};

                    MenuDebugItemModel->GetRotation(rotation);
                    x = GamePad__2.GetLXf() / 10.0f;
                    y = GamePad__2.GetLYf() / 10.0f;
                    camera_control = false;

                    if (GamePad__2.On(PAD_L2)) {
                        camera_control = true;
                    }

                    if (camera_control) {
                        MenuDebugCamera->GetAngle();
                    } else {
                        rotation[1] += x;
                        rotation[0] += y;
                    }

                    if (rotation[0] > PI) {
                        rotation[0] -= TWO_PI;
                    } else if (rotation[0] < -PI) {
                        rotation[0] += TWO_PI;
                    }

                    if (rotation[1] > PI) {
                        rotation[1] -= TWO_PI;
                    } else if (rotation[1] < -PI) {
                        rotation[1] += TWO_PI;
                    }

                    if (rotation[2] > PI) {
                        rotation[2] -= TWO_PI;
                    } else if (rotation[2] < -PI) {
                        rotation[2] += TWO_PI;
                    }

                    MenuDebugItemModel->SetRotation(rotation);
                    MenuDebugItemModel->GetScale(rotation);
                    rotation[0] += GamePad__2.GetRYf() / 10.0f;

                    if (rotation[0] <= 0.1f) {
                        rotation[0] = 0.1f;
                    }

                    if (rotation[0] >= 100.0f) {
                        rotation[0] = 100.0f;
                    }

                    MenuDebugItemModel->SetScale(rotation[0], rotation[0], rotation[0]);
                }

                MenuDebugCamera->Step(1);

                if (buttons & MENU_PUSH_BUTTON_TRIANGLE) {
                    MenuDebugItemModel->SetScale(1.0f, 1.0f, 1.0f);
                    MenuDebugItemModel->SetRotation(0.0f, 0.0f, 0.0f);
                    MenuDebugModel_AdjustFlag = 0;
                } else if (buttons & MENU_PUSH_BUTTON_SQUARE) {
                    if (MenuDebugItemModel != nullptr) {
                        MenuDebugModel_AdjustFlag ^= 1;

                        if (MenuDebugModel_AdjustFlag != 0) {
                            float scale = MenuAdjustPolygonScale(
                                MenuDebugItemModel->CObjectFrame::frame, 7.0f);
                            MenuDebugItemModel->SetScale(scale, scale, scale);
                        } else {
                            MenuDebugItemModel->SetScale(1.0f, 1.0f, 1.0f);
                        }
                    }
                } else if (buttons & MENU_PUSH_BUTTON_CANCEL) {
                    MenuDebugModelDrawFlag = 0;
                    MenuDebugItemModel = nullptr;
                    MenuDebugCamera = nullptr;
                    GamePad__2.MenuModeOn(0x78);
                }
            }

            break;

        case ITEM_MENU_PANEL_CHARA: {
            CHARA_DATA *chara = {};
            s32         change_maximum = {};

            chara = MenuUserParam.chara[CMenuItemInfoPt->sub_view];

            if (chara != nullptr) {
                float health_input[2] = {0.0f, 0.0f};
                MenuCommonInfo->CheckAnalogKey(0, health_input);
                change_maximum = false;

                if (GamePad__2.On(PAD_L2)) {
                    change_maximum = true;
                }

                if (change_maximum == false) {
                    chara->hp.now = chara->hp.now + static_cast<float>(static_cast<s32>(health_input[0]));
                }

                if (change_maximum == true) {
                    chara->hp.max = chara->hp.max + static_cast<float>(static_cast<s32>(health_input[0]));
                }

                chara->hp.max = GetDispVolumeForFloat(chara->hp.max);

                if (chara->hp.now >= chara->hp.max) {
                    chara->hp.now = chara->hp.max;
                }

                if (chara->hp.now <= 0.0f) {
                    chara->hp.now = 0.0f;
                }

                if (chara->hp.max > 255.0f) {
                    chara->hp.max = 255.0f;
                }

                if (chara->hp.max <= 0.0f) {
                    chara->hp.max = 0.0f;
                }
            }

            if (GamePad__2.On(PAD_CIRCLE)) {
                // The increment wraps at 16 bits before the stored value is capped.
                u16 defence = chara->defence;
                defence++;
                chara->defence = defence;

                if (chara->defence > 0x80) {
                    chara->defence = 0x80;
                }
            } else if (GamePad__2.On(PAD_CROSS)) {
                s32 count = chara->defence;

                if (0 < count) {
                    chara->defence = count - 1;
                }
            }

            if (buttons & MENU_PUSH_BUTTON_TRIANGLE) {
                MenuUserDataManPtr->AddMoney(1000);
                dc2::text::SetMenuValue(*CMenuItemInfoPt->money_form, "num", MenuUserDataManPtr->AddMoney(0),
                                        dc2::text::MenuValueStyle::Price);
            }

            if (buttons & MENU_PUSH_BUTTON_SQUARE) {
                /**
                 *
                 * Counter of the debug character-status selection.
                 *
                 */
                static int cnt = 0;
                MenuUserDataManPtr->SetCharaStatusAttirbuteVol(
                    CMenuItemInfoPt->sub_view, table[cnt], 0x78);
                cnt += 1;

                if (cnt > 6) {
                    cnt = 0;
                }
            }

            return;
        }

        case ITEM_MENU_PANEL_WEAPON: {
            s32 change_maximum = {};
            s32 change_durability = {};
            s32 change_experience = {};

            if (item == nullptr) {
                break;
            }

            change_maximum = false;
            change_durability = false;
            change_experience = false;

            if (GamePad__2.On(PAD_L2 | PAD_R2)) {
                change_durability = true;
            }

            if (GamePad__2.On(PAD_L1 | PAD_R1)) {
                change_experience = true;
            }

            if (GamePad__2.On(PAD_L2 | PAD_L1)) {
                change_maximum = true;
            }

            float gauge_input[2] = {0.0f, 0.0f};
            MenuCommonInfo->CheckAnalogKey(0, gauge_input);

            if (item->used_type == USED_ITEM_TYPE_WEAPON) {
                if (change_durability) {
                    if (change_maximum == false) {
                        item->data.weapon.whp.now += gauge_input[0];
                    }

                    if (change_maximum == true) {
                        item->data.weapon.whp.max += gauge_input[0];
                    }

                    if (item->data.weapon.whp.max < 1.0f) {
                        item->data.weapon.whp.max = 1.0f;
                    }

                    if (255.0f < item->data.weapon.whp.max) {
                        item->data.weapon.whp.max = 255.0f;
                    }

                    item->data.weapon.whp.max = GetDispVolumeForFloat(item->data.weapon.whp.max);

                    if (item->data.weapon.whp.now < 0.0f) {
                        item->data.weapon.whp.now = 0.0f;
                    }

                    if (item->data.weapon.whp.max < item->data.weapon.whp.now) {
                        item->data.weapon.whp.now = item->data.weapon.whp.max;
                    }
                }

                if (change_experience) {
                    if (change_maximum == false) {
                        item->data.weapon.abs.now += gauge_input[0];
                    }

                    if (change_maximum == true) {
                        item->data.weapon.abs.max += gauge_input[0];
                    }

                    if (item->data.weapon.abs.max < 1.0f) {
                        item->data.weapon.abs.max = 1.0f;
                    }

                    if (99999.0f < item->data.weapon.abs.max) {
                        item->data.weapon.abs.max = 99999.0f;
                    }

                    item->data.weapon.abs.max = GetDispVolumeForFloat(item->data.weapon.abs.max);

                    if (item->data.weapon.abs.now < 0.0f) {
                        item->data.weapon.abs.now = 0.0f;
                    }

                    if (item->data.weapon.abs.max < item->data.weapon.abs.now) {
                        item->data.weapon.abs.now = item->data.weapon.abs.max;
                    }
                }

                if (buttons & MENU_PUSH_BUTTON_DECIDE) {
                    item->AddFusionPoint(1);
                }

                if (buttons & MENU_PUSH_BUTTON_CANCEL) {
                    item->AddFusionPoint(-1);
                }

                if (buttons & MENU_PUSH_BUTTON_SQUARE) {
                    item->AddFusionPoint(500);
                }

                if (buttons & MENU_PUSH_BUTTON_TRIANGLE) {
                    item->LevelUp();
                    MenuSePlay(SYSTEM_SE_DECIDE);
                }
            }

            return;
        }

        case ITEM_MENU_PANEL_WEAPON_STATS: {
            s32          status_index = {};
            CDataWeapon *info = {};

            if (item == nullptr) {
                break;
            }

            if (item->used_type == USED_ITEM_TYPE_WEAPON) {
                info = GetWeaponInfoData(item->item_no);
                MenuCommonInfo->CheckSelectKey();
                CMenuKeyFunc *common = MenuCommonInfo;

                status_index = common->cursor;
                float weapon_status_input[2] = {0.0f, 0.0f};
                common->CheckAnalogKey(0, weapon_status_input);

                if (status_index < 2) {
                    item->data.weapon.status[status_index] += static_cast<s16>(static_cast<s32>(weapon_status_input[0]));

                    if (item->data.weapon.status[status_index] < 0) {
                        item->data.weapon.status[status_index] = 0;
                    }

                    if (info->status_max[status_index] < item->data.weapon.status[status_index]) {
                        item->data.weapon.status[status_index] = info->status_max[status_index];
                    }
                } else {
                    int attr = status_index - 2;

                    item->data.weapon.attribute[attr] += static_cast<s16>(static_cast<s32>(weapon_status_input[0]));

                    if (item->data.weapon.attribute[attr] < 0) {
                        item->data.weapon.attribute[attr] = 0;
                    }

                    if (info->attribute_max[attr] < item->data.weapon.attribute[attr]) {
                        item->data.weapon.attribute[attr] = info->attribute_max[attr];
                    }
                }
            }

            if (item->used_type == USED_ITEM_TYPE_ROBO_PART) {
                MenuCommonInfo->CheckSelectKey();
                CMenuKeyFunc *common = MenuCommonInfo;

                status_index = common->cursor;
                float ridepod_status_input[2] = {0.0f, 0.0f};
                common->CheckAnalogKey(0, ridepod_status_input);

                if (status_index < 2) {
                    item->data.robopart.status[status_index] += static_cast<s16>(static_cast<s32>(ridepod_status_input[0]));

                    if (item->data.robopart.status[status_index] < 0) {
                        item->data.robopart.status[status_index] = 0;
                    }

                    if (item->data.robopart.status[status_index + 1] > 255) {
                        item->data.robopart.status[status_index + 1] = 255;
                    }
                } else {
                    // Entries 2 through 9 hold the eight ridepod attributes.
                    s16 *attribute = &item->data.robopart.status[2];
                    int  attr = status_index - 2;
                    s16 *field = &attribute[attr];

                    *field += static_cast<s16>(static_cast<s32>(ridepod_status_input[0]));

                    if (*field < 0) {
                        *field = 0;
                    }

                    if (*field > 0xFF) {
                        *field = 0xFF;
                    }
                }
            }

            break;
        }

        case ITEM_MENU_PANEL_RIDEPOD: {
            float amount = {};

            amount = 1.0f;

            if (GamePad__2.On(PAD_L1 | PAD_R1)) {
                amount = 100.0f;
            }

            if (GamePad__2.On(PAD_CIRCLE)) {
                MenuUserDataManPtr->AddRoboAbs(amount);
            }

            if (GamePad__2.On(PAD_CROSS)) {
                MenuUserDataManPtr->AddRoboAbs(-amount);
            }

            if (GamePad__2.Down(PAD_TRIANGLE)) {
                MenuUserParam.robo->voice_unit ^= 1;
            }

            return;
        }

        case ITEM_MENU_PANEL_RIDEPOD_PARTS: {
            s32 status_index = {};

            CMenuKeyFunc *common = MenuCommonInfo;

            status_index = common->cursor;
            float ridepod_gauge_input[2] = {0.0f, 0.0f};
            common->CheckAnalogKey(0, ridepod_gauge_input);

            if (status_index == 0) {
                MenuUserParam.robo->AddPoint(ridepod_gauge_input[WEAPON_STAT_ATTACK]);
            } else if (status_index == 1) {
                MenuUserDataManPtr->AddWhp(2, 0, static_cast<s32>(ridepod_gauge_input[WEAPON_STAT_ATTACK]));
            }

            break;
        }

        case ITEM_MENU_PANEL_FISHING_ROD_STATS: {
            s32          status_index = {};
            CDataWeapon *info = {};

            if (item->IsFishingRod()) {
                info = GetWeaponInfoData(item->item_no);
                MenuCommonInfo->CheckSelectKey();
                CMenuKeyFunc *common = MenuCommonInfo;

                status_index = common->cursor;
                float rod_status_input[2] = {0.0f, 0.0f};
                common->CheckAnalogKey(0, rod_status_input);

                item->data.weapon.attribute[status_index] += static_cast<s16>(static_cast<s32>(rod_status_input[0]));

                if (item->data.weapon.attribute[status_index] < 0) {
                    item->data.weapon.attribute[status_index] = 0;
                }

                if (info->attribute_max[status_index] < item->data.weapon.attribute[status_index]) {
                    item->data.weapon.attribute[status_index] = info->attribute_max[status_index];
                }

                if (GamePad__2.On(PAD_CIRCLE)) {
                    item->AddFusionPoint(1);
                }

                if (GamePad__2.On(PAD_CROSS)) {
                    item->AddFusionPoint(-1);
                }

                if (GamePad__2.On(PAD_TRIANGLE)) {
                    item->AddFusionPoint(-500);
                }

                if (GamePad__2.On(PAD_SQUARE)) {
                    item->AddFusionPoint(500);
                }
            }

            break;
        }

        case ITEM_MENU_PANEL_FISHING_BAIT:
            break;
    }

    switch (CMenuItemInfoPt->key_arg_no) {
        case ITEM_MENU_PANEL_WEAPON_STATS:
            if (item != nullptr) {
                CDataWeapon *info = GetWeaponInfoData(item->item_no);

                if (buttons & MENU_PUSH_BUTTON_TRIANGLE) {
                    item->data.weapon.status[WEAPON_STAT_ATTACK] = info->status_max[WEAPON_STAT_ATTACK];
                    item->data.weapon.status[WEAPON_STAT_DURABILITY] = info->status_max[WEAPON_STAT_DURABILITY];
                    item->data.weapon.attribute[0] = info->attribute_max[0];
                    item->data.weapon.attribute[1] = info->attribute_max[1];
                    item->data.weapon.attribute[2] = info->attribute_max[2];
                    item->data.weapon.attribute[3] = info->attribute_max[3];
                    item->data.weapon.attribute[4] = info->attribute_max[4];
                    item->data.weapon.attribute[5] = info->attribute_max[5];
                    item->data.weapon.attribute[6] = info->attribute_max[6];
                    item->data.weapon.attribute[7] = info->attribute_max[7];
                }

                if (buttons & MENU_PUSH_BUTTON_SQUARE) {
                    item->data.weapon.status[WEAPON_STAT_ATTACK] = info->status[WEAPON_STAT_ATTACK];
                    item->data.weapon.status[WEAPON_STAT_DURABILITY] = info->status[WEAPON_STAT_DURABILITY];
                    item->data.weapon.attribute[0] = info->attribute[0];
                    item->data.weapon.attribute[1] = info->attribute[1];
                    item->data.weapon.attribute[2] = info->attribute[2];
                    item->data.weapon.attribute[3] = info->attribute[3];
                    item->data.weapon.attribute[4] = info->attribute[4];
                    item->data.weapon.attribute[5] = info->attribute[5];
                    item->data.weapon.attribute[6] = info->attribute[6];
                    item->data.weapon.attribute[7] = info->attribute[7];
                }

                if (GamePad__2.Down(PAD_R1)) {
                    /**
                     *
                     * Counter of the debug spectrumisation effect test.
                     *
                     */
                    static int testcnt = 0;

                    u32 mask = 0;

                    mask |= 1 << testcnt;
                    item->data.weapon.special = CheckWeaponAttribute(item->data.weapon.special, mask);
                    testcnt += 1;

                    if (testcnt >= 0xC) {
                        testcnt = 0;
                    }
                }
            }

            break;
    }
}

/**
 *
 * Draws the debug item browser and the character and weapon information pages.
 *
 * @mangled MenuItemDebugDraw__Fv
 * @address 0x2494E0
 * @size 0x13A4
 */
static void MenuItemDebugDraw() {
    /**
     *
     * Character-status labels of the debug preview.
     *
     */
    static char *attrtable[7] = {"Poison,", "Slowly,", "Curse,", "Stop,", "Binbin,", "Stone", "Dry"};

    /**
     *
     * Weapon special-ability labels of the debug preview.
     *
     */
    static char *stchar[13] = {"Rich", "Poor", "Poison", "Stop", "Steal", "Break Easy", "Break Hard", "Drain", "Heal", "Dark", "Critical", "ABS2", nullptr};

    CMenuFont          menu_font;
    mgCTextureManager *tex_manager = &mgTexManager;
    CMenuFont         *font = &menu_font;
    mgCDrawPrim        prim;
    CGameDataUsed     *weapon = CMenuItemInfoPt->view_weapon;
    char               text[0x100];
    int                attribute = {};
    int                count = {};
    int                i = {};

    switch (CMenuItemInfoPt->key_arg_no) {
        case ITEM_MENU_PANEL_BAG: {
            tex_manager->ReloadTexture(MenuCommonInfo->tex_block[1], (sceVif1Packet *) nullptr);
            SetSpriteEnv(&prim, MENU_SPRITE_ENV_COLOR_AA);
            prim.Begin(MG_PRIM_SPRITE);
            prim.Color(0, 0, 0, 0x40);
            prim.Vertex(0, 0, 0);
            prim.Vertex(mgScreenWidth, mgScreenHeight, 0);
            prim.Color(0, 0, 0, 0x80);
            prim.Vertex(20, 60, 0);
            prim.Vertex(276, 316, 0);
            prim.End();
            SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
            u8  color[4] = {0x80, 0x80, 0x80, 0x80};
            int page = (CMenuItemInfoPt->debug_item_no - 1) / 64;

            for (int row = 0; row < 8; row++) {
                int col = {};

                for (col = 0; col < 8; col++) {
                    int item_no = page * 64 + 1 + row * 8 + col;

                    if (item_no == CMenuItemInfoPt->debug_item_no) {
                        int x = col * 32 + 24;
                        int y = row * 32 + 60;
                        SetSpriteEnv(&prim, MENU_SPRITE_ENV_COLOR_AA);
                        prim.Begin(MG_PRIM_SPRITE);
                        prim.Color(0x40, 0x40, 0x40, 0x94);
                        prim.Vertex(x, y, 0);
                        prim.Vertex(x + 32, y + 32, 0);
                        prim.End();
                        SetSpriteEnv(&prim, MENU_SPRITE_ENV_TEXTURE);
                    }

                    DrawOneItem(&prim, mgRect<float>(col * 32 + 24, row * 32 + 60, 32.0f, 32.0f), item_no, 0, nullptr, color, 0);
                }
            }

            tex_manager->ReloadTexture(MenuArg.mes_tex_block, (sceVif1Packet *) nullptr);
            DrawMenuFillBox(20.0f, 40.0f, 340.0f, 20.0f, 0x60, 0, 0, 0);
            char title[0x80];
            std::snprintf(title, sizeof(title), "[%3d]%s :Now GetNum : %d", CMenuItemInfoPt->debug_item_no,
                          GetItemMessage(CMenuItemInfoPt->debug_item_no), CMenuItemInfoPt->debug_item_count);
            font->SetStr(title);
            font->SetPos(26, 40);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);

            if (MenuDebugModelDrawFlag == 1) {
                DrawMenuFillBox(0.0f, 0.0f, mgScreenWidth, mgScreenHeight, 0x80, 0, 0, 0);
            }

            DrawMenuFillBox(20.0f, 330.0f, 500.0f, 200.0f, 0x52, 0, 0, 0);

            if (MenuDebugModelDrawFlag == 0) {
                font->SetStr("\x4D\x6F\x76\x65\x3A\x81\xAA\x81\xAB\x81\xA9\x81\xA8");
                font->SetPos(20, 350);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                font->SetStr("Num: R2:+1 L2:-1");
                font->SetPos(20, 370);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                font->SetStr("\x4E\x75\x6D\x35\x3A\x20\x81\x7E\x2B\x52\x32\x20\x6F\x72\x20\x81\x7E\x2B\x4C\x32");
                font->SetPos(20, 390);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                font->SetStr("L3:Load DataFile");
                font->SetPos(170, 370);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                const auto file_name = ItemFileName(CMenuItemInfoPt->debug_item_no, 0);

                if (file_name) {
                    std::string file_text = "\x81\xA1\x3A\x44\x69\x73\x70\x6C\x61\x79\x20\x4D\x6F\x64\x65\x6C\x20\x20" + *file_name;
                    font->SetStr(file_text.data());
                    font->SetPos(150, 330);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                } else {
                    font->SetStr("\x81\xA1\x3A\x43\x61\x6E\x27\x74\x20\x4C\x6F\x61\x64");
                    font->SetPos(150, 330);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                }

                font->SetStr("(O):Get");
                font->SetPos(20, 330);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                dc2::text::Copy(text, dc2::text::View("Item: None"));

                if (debug_common_data != nullptr) {
                    std::snprintf(text, sizeof(text), "Limmit   : %d", debug_common_data->max_num);
                    font->SetStr(text);
                    font->SetPos(300, 350);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                    std::snprintf(text, sizeof(text), "ModelName: %s", debug_common_data->file_name);
                    font->SetStr(text);
                    font->SetPos(300, 370);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                    std::snprintf(text, sizeof(text), "Remain: %d", CheckGetItemRemainNum(debug_common_data->item_no));
                    font->SetStr(text);
                    font->SetPos(300, 390);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                }
            } else {
                font->SetStr("\x82\x77\x3A\x52\x65\x74\x75\x72\x6E");
                font->SetPos(290, 60);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                font->SetStr("\x81\xA2\x3A\x44\x65\x66\x61\x75\x6C\x74");
                font->SetPos(290, 80);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                font->SetStr("\x53\x63\x61\x6C\x65\x81\x40\x20\x20\x3A\x20\x41\x6E\x61\x6C\x6F\x67\x52");
                font->SetPos(290, 100);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                font->SetStr("Rotation : AnalogL");
                font->SetPos(290, 120);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                char size_text[0x40];
                std::snprintf(size_text, sizeof(size_text), "BuildSize: %d K", MenuDebugSize);
                font->SetStr(size_text);
                font->SetPos(290, 140);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);

                if (debug_common_data == nullptr && MenuDebugItemModel != nullptr) {
                    font->SetStr("\x83\x41\x83\x43\x83\x65\x83\x80\x82\xC9\x0A\x93\x6F\x98\x5E\x82\xB3\x82\xEA\x82\xC4\x82\xA2\x82\xDC\x82\xB9\x82\xF1");
                    font->SetPos(290, 20);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                }
            }

            if (MenuDebugModelDrawFlag != 0) {
                if (MenuDebugCamera != nullptr && MenuDebugItemModel != nullptr) {
                    sceVu0FVECTOR rotation;
                    sceVu0FVECTOR scale;
                    MenuDebugItemModel->GetRotation(rotation);
                    MenuDebugItemModel->GetScale(scale);
                    std::snprintf(text, sizeof(text), "SCALE %5f", scale[0]);
                    font->SetStr(text);
                    font->SetPos(290, 260);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                    std::snprintf(text, sizeof(text), "ROTATION X:%4f\n         Y:%4f\n         Z:%4f", rotation[0], rotation[1], rotation[2]);
                    font->SetStr(text);
                    font->SetPos(290, 280);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                    sceVu0FVECTOR camera_pos;
                    sceVu0FMATRIX camera_matrix;
                    sceVu0FMATRIX world_matrix;
                    sceVu0FMATRIX unit_matrix;
                    MenuDebugCamera->GetCameraMatrix(camera_matrix);
                    MenuDebugCamera->GetPos(camera_pos);
                    sceVu0UnitMatrix(unit_matrix);
                    sceVu0MulMatrix(world_matrix, unit_matrix, camera_matrix);
                    tex_manager->ReloadTexture(CMenuItemInfoPt->tex_block[4], (sceVif1Packet *) nullptr);
                    MenuDebugItemModel->Step();
                    MenuDebugItemModel->DrawDirect();
                } else {
                    font->SetStr("CAN'T BUILD MODEL");
                    font->SetPos(290, 260);
                    font->DrawDirect(font->str, font->pos_x, font->pos_y);
                }
            }

            break;
        }
        case ITEM_MENU_PANEL_CHARA: {
            DrawMenuFillBox(236.0f, 60.0f, 230.0f, 200.0f, 0x80, 0, 0, 0);
            font->SetStr("HP control");
            font->SetPos(236, 60);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr(" Now : Press AnalogR with none");
            font->SetPos(236, 80);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr(" Max : Press AnalogR with L2");
            font->SetPos(236, 100);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr(" Money");
            font->SetPos(236, 120);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x41\x64\x64\x20\x2B\x31\x30\x30\x30\x20\x3A\x20\x81\xA2");
            font->SetPos(236, 140);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x44\x65\x66\x55\x70\x20\x20\x20\x20\x20\x3A\x20\x81\x9B");
            font->SetPos(236, 160);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x44\x65\x66\x44\x6F\x77\x6E\x20\x20\x20\x3A\x20\x81\x7E");
            font->SetPos(236, 180);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            attribute = MenuUserDataManPtr->GetCharaStatusAttirbute(CMenuItemInfoPt->sub_view);
            char status[0x100] = "Status : ";
            count = 0;

            for (i = 0; i < 6; i++) {
                if (attribute & (1 << i)) {
                    if (count == 3) {
                        dc2::text::Append(status, dc2::text::View("\n         "));
                    }

                    dc2::text::Append(status, dc2::text::View(attrtable[i]));
                    count++;
                }
            }

            font->SetStr(status);
            font->SetPos(236, 200);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            break;
        }
        case ITEM_MENU_PANEL_WEAPON: {
            DrawMenuFillBox(236.0f, 60.0f, 230.0f, 300.0f, 0x80, 0, 0, 0);
            font->SetStr("WHP control");
            font->SetPos(236, 60);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr(" Now : AnalogR with R2");
            font->SetPos(236, 80);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr(" Max : AnalogR with L2");
            font->SetPos(236, 100);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("Change Abs");
            font->SetPos(236, 120);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            int   build_item[3];
            char *build_name[3];

            if (weapon != nullptr) {
                std::snprintf(text, sizeof(text), "%d/%d", static_cast<int>(weapon->data.weapon.abs.now), static_cast<int>(weapon->data.weapon.abs.max));
                font->SetStr(text);
                font->SetPos(336, 120);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                CheckBuildUp(weapon, nullptr, build_item, nullptr);

                for (i = 0; i < 3; i++) {
                    build_name[i] = GetItemMessage(build_item[i]);
                }
            }

            font->SetStr(" Now : AnalogR with R1");
            font->SetPos(236, 140);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr(" Max : AnalogR with L1");
            font->SetPos(236, 160);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x4C\x65\x76\x65\x6C\x55\x70\x3A\x20\x81\xA2");
            font->SetPos(236, 180);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("Spectol Point");
            font->SetPos(236, 200);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x75\x70\x20\x20\x20\x3A\x20\x81\x9B");
            font->SetPos(236, 220);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x64\x6F\x77\x6E\x20\x3A\x20\x81\x7E");
            font->SetPos(236, 240);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("BuildUp");
            font->SetPos(236, 260);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);

            for (int i = 0; i < 3; i++) {
                std::snprintf(text, sizeof(text), "%d : %s", i + 1,
                              build_name[i] != nullptr ? build_name[i] : "None ");

                font->SetStr(text);
                font->SetPos(236, i * 20 + 280);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
            }

            break;
        }
        case ITEM_MENU_PANEL_WEAPON_STATS: {
            if (weapon == nullptr) {
                break;
            }

            DrawMenuFillBox(236.0f, 60.0f, 230.0f, 260.0f, 0x80, 0, 0, 0);
            font->SetStr("Change Status\n  Press AnalogR");
            font->SetPos(236, 60);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x53\x65\x74\x20\x4D\x61\x78\x20\x53\x74\x61\x74\x75\x73\x20\x20\x20\x20\x20\x3A\x20\x81\xA2");
            font->SetPos(236, 100);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x53\x65\x74\x20\x44\x65\x66\x61\x75\x6C\x74\x20\x53\x74\x61\x74\x75\x73\x20\x3A\x20\x81\xA1");
            font->SetPos(236, 120);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            char special[0x100];
            special[0] = '\0';
            int count = 0;

            for (int i = 0; i < 12 && stchar[i] != nullptr; i++) {
                if (weapon->data.weapon.special & (1 << i)) {
                    dc2::text::Append(special, dc2::text::View(stchar[i]));
                    count++;

                    if (count % 4 == 3) {
                        dc2::text::Append(special, dc2::text::View("\n"));
                    }
                }
            }

            font->SetStr(" Set Special : R1");
            font->SetPos(236, 140);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr(special);
            font->SetPos(236, 160);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            break;
        }
        case ITEM_MENU_PANEL_RIDEPOD:
            DrawMenuFillBox(236.0f, 60.0f, 230.0f, 260.0f, 0x80, 0, 0, 0);
            font->SetStr("Change Abs");
            font->SetPos(236, 80);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x75\x70\x20\x20\x2B\x31\x20\x3A\x20\x81\x9B");
            font->SetPos(236, 100);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x20\x64\x6F\x77\x6E\x2D\x31\x20\x3A\x20\x82\x77");
            font->SetPos(236, 120);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            font->SetStr("\x56\x6F\x69\x63\x65\x20\x55\x6E\x69\x74\x20\x4F\x6E\x4F\x66\x66\x20\x3A\x20\x81\xA2");
            font->SetPos(236, 140);
            font->DrawDirect(font->str, font->pos_x, font->pos_y);
            break;
        case ITEM_MENU_PANEL_RIDEPOD_PARTS: {
            DrawMenuFillBox(236.0f, 60.0f, 230.0f, 260.0f, 0x80, 0, 0, 0);
            int cursor = MenuCommonInfo->cursor;

            if (cursor == 0) {
                font->SetStr("\x20\x43\x68\x61\x6E\x67\x65\x20\x28\x83\x6F\x83\x62\x83\x4F\x83\x70\x83\x62\x83\x4E\x29");
                font->SetPos(236, 60);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                font->SetStr("\x20\x4E\x6F\x77\x20\x3A\x20\x83\x41\x83\x69\x83\x8D\x83\x4F\x82\x71\x8D\xB6\x89\x45");
                font->SetPos(236, 80);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
            }

            if (cursor == 1) {
                font->SetStr("\x20\x43\x68\x61\x6E\x67\x65\x20\x57\x48\x70\x20\x28\x83\x41\x81\x5B\x83\x80\x29");
                font->SetPos(236, 60);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
                font->SetStr("\x20\x4E\x6F\x77\x20\x3A\x20\x83\x41\x83\x69\x83\x8D\x83\x4F\x82\x71\x8D\xB6\x89\x45");
                font->SetPos(236, 80);
                font->DrawDirect(font->str, font->pos_x, font->pos_y);
            }

            break;
        }
        case ITEM_MENU_PANEL_ACTIVE_ITEMS:
        case ITEM_MENU_PANEL_EQUIPMENT:
        case ITEM_MENU_PANEL_MONSTER:
        case ITEM_MENU_PANEL_FISHING_ROD:
        case ITEM_MENU_PANEL_FISHING_ROD_STATS:
        case ITEM_MENU_PANEL_FISHING_BAIT:
            break;
    }
}

int CMenuItemInfo::PushKey(int pad, int trigger) {
    /**
     *
     * Item being spectrumised, remembered so that its weapon page can be left once it is gone.
     *
     */
    static CGameDataUsed *Save_AskParamInfo;

    int               leaving = false;
    CHARA_DATA       *chara = {};
    short             held_item_no = {};
    int               area = {};
    int               command = {};
    CGameDataUsed    *target = {};
    CGameDataUsed    *held_item = {};
    int               cursor = {};
    int               item_type = {};
    int               fusion_target = {};
    CMenuPosDataForm *message_form = {};

    MENU_SWAPITEM_INFO swap{};
    int                equip_slot = {};
    int                robo_equip_slot = {};

    if (MenuCommonInfo->key_enable == false) {
        return 0;
    }

    short state = this->mode;

    switch (state) {
        case MENU_ASK_MODE_NONE: {
            held_item_no = MenuCommonInfo->have_item.item_no;
            cursor = MenuCommonInfo->cursor;
            command = MENU_ITEM_KEY_ACTION_NONE;
            target = nullptr;
            area = -1;
            chara = sub_view >= 0 && sub_view < 2 ? MenuUserParam.chara[sub_view] : nullptr;
            item_type = ConvertUsedItemType(GetItemDataType(held_item_no));
            fusion_target = 0;

            if (pad != 0 || trigger != 0) {
                if (MenuSpectolSatusCheckForm != nullptr && this->status_check_ready != 0) {
                    MenuSpectolSatusCheckForm->SetAction("\x8A\x4F\x82\xD6");
                    this->status_check_ready = 0;
                    return 1;
                }
            }

            swap.Set(MENU_SWAP_TYPE_NONE, 0, -1, 0);

            switch (this->key_arg_no) {
                case ITEM_MENU_PANEL_ACTIVE_ITEMS:
                    if (!chara || cursor < 0 || cursor >= 3) return 0;
                    target = &chara->active_item[cursor];
                    swap.Set(MENU_SWAP_TYPE_ACTIVE_ITEM, cursor, this->sub_view, 0);
                    area = MENU_SWAP_TYPE_ACTIVE_ITEM;

                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                            command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            break;
                        case MENU_PUSH_BUTTON_SQUARE:
                            command = MENU_ITEM_KEY_ACTION_TAKE_ALL;
                            break;
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_OPEN_COMMAND;

                            if (held_item_no > 0) {
                                command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            }

                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_CANCEL;
                            break;
                    }

                    break;
                case ITEM_MENU_PANEL_EQUIPMENT:
                    fusion_target = 1;
                    if (!chara || cursor < 0 || cursor >= 2) return 0;
                    target = &chara->equip[cursor];
                    swap.Set(MENU_SWAP_TYPE_EQUIP, cursor, this->sub_view, 0);
                    area = MENU_SWAP_TYPE_EQUIP;

                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                        case MENU_PUSH_BUTTON_SQUARE:
                            command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            break;
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_OPEN_COMMAND;

                            if (held_item_no > 0) {
                                command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            }

                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_CANCEL;
                            break;
                    }

                    break;
                case ITEM_MENU_PANEL_BAG:
                    fusion_target = 1;
                    target = BagPlace(cursor);
                    if (!target && trigger != MENU_PUSH_BUTTON_CANCEL) return 0;
                    swap.Set(MENU_SWAP_TYPE_ITEM_BOARD, cursor, -1, 0);
                    area = MENU_SWAP_TYPE_ITEM_BOARD;

                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                            command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            break;
                        case MENU_PUSH_BUTTON_SQUARE:
                            command = MENU_ITEM_KEY_ACTION_TAKE_ALL;
                            break;
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_OPEN_COMMAND;

                            if (held_item_no > 0) {
                                command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            }

                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_CANCEL;
                            break;
                        case MENU_PUSH_BUTTON_SELECT:
                            command = MENU_ITEM_KEY_ACTION_SORT_BAG;
                            break;
                    }

                    break;
                case ITEM_MENU_PANEL_CHARA:
                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                        case MENU_PUSH_BUTTON_SQUARE:
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_USE_ON_CHARA;
                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_CANCEL;
                            break;
                    }

                    break;
                case ITEM_MENU_PANEL_WEAPON:
                case ITEM_MENU_PANEL_FISHING_ROD:
                    fusion_target = 1;
                    target = this->view_weapon;
                    if (!target && trigger != MENU_PUSH_BUTTON_CANCEL) return 0;
                    swap.Set(MENU_SWAP_TYPE_VIEW_WEAPON, -1, -1, 0);
                    area = MENU_SWAP_TYPE_VIEW_WEAPON;

                    if (trigger != MENU_PUSH_BUTTON_CANCEL) {
                        switch (trigger) {
                            case MENU_PUSH_BUTTON_TRIANGLE:
                            case MENU_PUSH_BUTTON_SQUARE:
                            case MENU_PUSH_BUTTON_DECIDE:
                                command = MENU_ITEM_KEY_ACTION_OPEN_COMMAND;

                                if (0 < held_item_no) {
                                    command = MENU_ITEM_KEY_ACTION_USE_ON_WEAPON;
                                }

                                break;
                        }
                    } else {
                        command = MENU_ITEM_KEY_ACTION_CANCEL;
                    }

                    break;
                case ITEM_MENU_PANEL_WEAPON_STATS:
                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                        case MENU_PUSH_BUTTON_SQUARE:
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_DENIED;
                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_LEAVE_PAGE;
                            break;
                    }

                    break;
                case ITEM_MENU_PANEL_FISHING_ROD_STATS:
                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                        case MENU_PUSH_BUTTON_SQUARE:
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_DENIED;
                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_LEAVE_PAGE;
                            break;
                    }

                    break;
                case ITEM_MENU_PANEL_RIDEPOD:
                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                        case MENU_PUSH_BUTTON_SQUARE:
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_USE_ON_ROBO;
                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_CANCEL;
                            break;
                    }

                    break;
                case ITEM_MENU_PANEL_RIDEPOD_PARTS: {
                    if (!MenuUserParam.robo || cursor < 0 || cursor >= RidepodRowCount) return 0;
                    s8 robo_slot = RidepodRows[cursor];
                    target = &MenuUserParam.robo->parts[robo_slot];
                    swap.Set(MENU_SWAP_TYPE_ROBO_PART, robo_slot, USER_CHARA_ROBO, 0);
                    area = MENU_SWAP_TYPE_ROBO_PART;

                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                        case MENU_PUSH_BUTTON_SQUARE:
                            command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            break;
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_OPEN_COMMAND;

                            if (0 < held_item_no) {
                                command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            }

                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_CANCEL;
                            break;
                    }

                    break;
                }
                case ITEM_MENU_PANEL_MONSTER:
                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                        case MENU_PUSH_BUTTON_SQUARE:
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_USE_ON_MONSTER;
                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_CANCEL;
                            break;
                    }

                    break;
                case ITEM_MENU_PANEL_FISHING_BAIT:
                    target = GetUserDataMan()->GetActiveEsa();
                    if (!target && trigger != MENU_PUSH_BUTTON_CANCEL) return 0;
                    swap.Set(MENU_SWAP_TYPE_ACTIVE_ESA, cursor, this->sub_view, 0);
                    area = MENU_SWAP_TYPE_ACTIVE_ESA;

                    switch (trigger) {
                        case MENU_PUSH_BUTTON_TRIANGLE:
                            command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            break;
                        case MENU_PUSH_BUTTON_SQUARE:
                            command = MENU_ITEM_KEY_ACTION_TAKE_ALL;
                            break;
                        case MENU_PUSH_BUTTON_DECIDE:
                            command = MENU_ITEM_KEY_ACTION_OPEN_COMMAND;

                            if (held_item_no > 0) {
                                command = MENU_ITEM_KEY_ACTION_PLACE_ITEM;
                            }

                            break;
                        case MENU_PUSH_BUTTON_CANCEL:
                            command = MENU_ITEM_KEY_ACTION_CANCEL;
                            break;
                    }

                    break;
            }

            if (menu_debug_flag != 0) {
                MenuItemDebugKey();
                return 0;
            }

            int item_used = 0;
            message_form = MenuMesForm[4];
            held_item = &MenuCommonInfo->have_item;
            this->SaveViewWeaponStatus();

            switch (command) {
                case MENU_ITEM_KEY_ACTION_DENIED:
                    MenuSePlay(SYSTEM_SE_CANCEL);
                    break;
                case MENU_ITEM_KEY_ACTION_OPEN_COMMAND:
                    if (MenuItemMoveItemCommand(target, area, 5, MenuMesForm[5],
                                                GetActiveCharaIDForItemCmd()) != 0) {
                        CMenuPosDataForm *form = MenuCommonInfo->cursor_form;

                        if (form != nullptr) {
                            form->draw_flag = false;
                        }
                    }

                    break;
                case MENU_ITEM_KEY_ACTION_PLACE_ITEM:
                    if (fusion_target != 0 &&
                        this->CheckSpectolFusion(target, 4, message_form) != 0) {
                        CMenuPosDataForm *form = MenuCommonInfo->cursor_form;

                        if (form != nullptr) {
                            form->draw_flag = false;
                        }

                        MenuSePlay(SYSTEM_SE_DECIDE);

                        if (target == this->view_weapon) {
                            itemmenu_chr_rotflag = false;
                        }
                    } else {
                        unsigned int swap_state = MenuCommonInfo->EnableSwapNowPos(&swap);

                        switch (swap_state) {
                            case MENU_SWAP_CHECK_OK: {
                                int moved = MenuCommonInfo->MenuSwapItem(target, &swap, 1, true);
                                MenuSePlay(menu_item_swap_sndtbl[moved]);
                                this->CheckViewWeaponStatus(0);

                                if (moved > 0) {
                                    switch (area) {
                                        case MENU_SWAP_TYPE_EQUIP:
                                            this->CheckLoadInfo(this->sub_view);
                                            MenuLoadInfo.request_phase =
                                                ConvertCharaLoadDataPhase(this->sub_view, cursor);
                                            MenuLoadInfo.load_phase = MenuLoadInfo.request_phase;
                                            MenuLoadInfo.load_all = false;
                                            this->ModelReadStart(this->view_mode, 1, 1);
                                            break;
                                        case MENU_SWAP_TYPE_ROBO_PART:
                                            this->CheckLoadInfo(USER_CHARA_ROBO);
                                            MenuLoadInfo.request_phase = ConvertCharaLoadDataPhase(
                                                2, RidepodRows[cursor]);
                                            MenuLoadInfo.load_all = false;
                                            this->ModelReadStart(this->view_mode, 1, 1);
                                            break;
                                    }
                                }

                                break;
                            }
                            case MENU_SWAP_CHECK_WRONG_ITEM:
                            case MENU_SWAP_CHECK_REFUSED:
                            case MENU_SWAP_CHECK_STATUS:
                            case MENU_SWAP_CHECK_INVALID:
                                MenuSePlay(SYSTEM_SE_CANCEL);
                                break;
                            case MENU_SWAP_CHECK_HOW_MUCH:
                                this->SetAskHowMuchItemNum(&swap, target);
                                MenuSePlay(SYSTEM_SE_DECIDE);
                                break;
                            case MENU_SWAP_CHECK_NO_CAPACITY:
                                MenuSePlay(SYSTEM_SE_DENIED);
                                break;
                            case MENU_SWAP_CHECK_USE_ITEM:
                                if (MenuItemUse.CheckItemUseEnable(held_item, 1, target) != 0) {
                                    item_used = MenuItemUse.UseItem(held_item, ITEM_USE_TARGET_ITEM, target);
                                    MenuCommonInfo->SetHaveItemInfo(1, 1);

                                    if (held_item->GetNum() <= 0) {
                                        MenuCommonInfo->SetHaveItemInfo(0, 1);
                                    }
                                } else {
                                    MenuSePlay(SYSTEM_SE_CANCEL);
                                }

                                break;
                        }
                    }

                    break;
                case MENU_ITEM_KEY_ACTION_TAKE_ALL:
                    if (MenuCommonInfo->EnableSwapNowPos(&swap) == 0 ||
                        MenuCommonInfo->have_item.item_no <= 0) {
                        MenuCommonInfo->GetItemAll(target, &swap);
                        this->CheckViewWeaponStatus(0);
                    }

                    break;
                case MENU_ITEM_KEY_ACTION_SORT_BAG: {
                    int           found = false;
                    CGameDataUsed saved_item;
                    short         view_mode = this->view_mode;

                    if ((view_mode == MENU_ITEM_VIEW_WEAPON || view_mode == MENU_ITEM_VIEW_FISHING_ROD) &&
                        0 <= GetSameAdrressUserData(this->view_weapon, 0)) {
                        found = true;
                        saved_item.CopyGameData(this->view_weapon);
                    }

                    MenuSeiton(MenuUserParam.used_data, MENU_BAG_PLACE_MAX);

                    if (found != 0) {
                        int i = 0;

                        do {
                            if (memcmp(&saved_item, &MenuUserParam.used_data[i], sizeof(CGameDataUsed)) ==
                                0) {
                                this->view_weapon = &MenuUserParam.used_data[i];
                                break;
                            }

                            i += 1;
                        } while (i < MENU_BAG_PLACE_MAX);
                    }

                    CheckEnableHaveItemNum();
                    MenuSePlay(SYSTEM_SE_DECIDE);
                    break;
                }
                case MENU_ITEM_KEY_ACTION_USE_ON_CHARA:
                    switch (item_type) {
                        case USED_ITEM_TYPE_WEAPON:
                        case USED_ITEM_TYPE_COSTUME:
                        case USED_ITEM_TYPE_ROBO_PART: {
                            equip_slot = -1;

                            if (this->EquipDirect(this->sub_view, held_item, equip_slot) == 0) {
                                MenuSePlay(SYSTEM_SE_DENIED);
                            } else {
                                MenuSePlay(SYSTEM_SE_EQUIP);
                                this->CheckLoadInfo(this->sub_view);
                                MenuLoadInfo.request_phase =
                                    ConvertCharaLoadDataPhase(this->sub_view, equip_slot);
                                MenuLoadInfo.load_phase = MenuLoadInfo.request_phase;
                                MenuLoadInfo.load_all = false;
                                this->ModelReadStart(this->view_mode, 1, 1);
                            }

                            break;
                        }
                        default: {
                            CHARA_DATA *chr = MenuUserParam.chara[this->sub_view];

                            if (held_item_no == ITEM_ID_MELEE_REPAIR) {
                                if (MenuItemUse.UseItem(held_item, ITEM_USE_TARGET_ITEM, &chr->equip[0]) == 0 &&
                                    MenuItemUse.UseItem(held_item, ITEM_USE_TARGET_ITEM, &chr->equip[1]) == 0) {
                                    MenuSePlay(SYSTEM_SE_CANCEL);
                                }
                            } else if (MenuItemUse.CheckItemUseEnable(held_item, 0, chr) != 0) {
                                item_used = MenuItemUse.UseItem(held_item, ITEM_USE_TARGET_CHARA, chr);

                                if (held_item->GetNum() <= 0) {
                                    MenuCommonInfo->SetHaveItemInfo(0, 1);
                                } else {
                                    MenuCommonInfo->SetHaveItemInfo(1, 1);
                                }
                            } else {
                                MenuSePlay(SYSTEM_SE_CANCEL);
                            }

                            break;
                        }
                    }

                    break;
                case MENU_ITEM_KEY_ACTION_USE_ON_WEAPON:
                    if (this->CheckSpectolFusion(this->view_weapon, 4, message_form) != 0) {
                        CMenuPosDataForm *form = MenuCommonInfo->cursor_form;

                        if (form != nullptr) {
                            form->draw_flag = false;
                        }

                        MenuSePlay(SYSTEM_SE_DECIDE);
                        itemmenu_chr_rotflag = false;
                    } else {
                        item_used = MenuItemUse.UseItem(held_item, ITEM_USE_TARGET_ITEM, this->view_weapon);
                        MenuCommonInfo->SetHaveItemInfo(1, 1);

                        if (held_item->GetNum() <= 0) {
                            MenuCommonInfo->SetHaveItemInfo(0, 1);
                        }

                        if (item_used == 0) {
                            MenuSePlay(SYSTEM_SE_CANCEL);
                        }
                    }

                    break;
                case MENU_ITEM_KEY_ACTION_USE_ON_ROBO:
                    switch (item_type) {
                        case USED_ITEM_TYPE_WEAPON:
                        case USED_ITEM_TYPE_COSTUME:
                        case USED_ITEM_TYPE_ROBO_PART: {
                            robo_equip_slot = -1;

                            if (this->EquipDirect(USER_CHARA_ROBO, held_item, robo_equip_slot) == 0) {
                                MenuSePlay(SYSTEM_SE_DENIED);
                            } else {
                                this->CheckLoadInfo(USER_CHARA_ROBO);
                                MenuSePlay(SYSTEM_SE_EQUIP);
                                MenuLoadInfo.request_phase =
                                    ConvertCharaLoadDataPhase(this->load_item_no, robo_equip_slot);
                                MenuLoadInfo.load_all = false;
                                this->ModelReadStart(this->view_mode, 1, 1);
                            }

                            break;
                        }
                        default:
                            item_used = MenuItemUse.UseItem(held_item, ITEM_USE_TARGET_ROBO, MenuUserParam.robo);

                            if (held_item->GetNum() <= 0) {
                                MenuCommonInfo->SetHaveItemInfo(0, 1);
                            } else {
                                MenuCommonInfo->SetHaveItemInfo(1, 1);
                            }

                            if (item_used == 0) {
                                MenuSePlay(SYSTEM_SE_CANCEL);
                            }

                            break;
                    }

                    break;
                case MENU_ITEM_KEY_ACTION_USE_ON_MONSTER:
                    item_used = MenuItemUse.UseItem(held_item, ITEM_USE_TARGET_MONSTER, MenuUserParam.monster);
                    MenuCommonInfo->SetHaveItemInfo(1, 1);

                    if (held_item->GetNum() <= 0) {
                        MenuCommonInfo->SetHaveItemInfo(0, 1);
                    }

                    if (item_used == 0) {
                        MenuSePlay(SYSTEM_SE_CANCEL);
                    }

                    break;
                case MENU_ITEM_KEY_ACTION_CANCEL:
                    if (this->IsCancelLoadItem() == 2) {
                        int over_item_no = {};
                        leaving = true;
                        over_item_no = CheckItemLimmitOver();

                        if (CheckItemOver() != 0 || over_item_no != 0) {
                            CDC2Mes *msg = {};
                            leaving = false;
                            this->mode = MENU_ASK_MODE_ITEM_OVER;
                            MenuMesForm[7]->draw_flag = true;
                            msg = MenuDCMsg[7];
                            msg->MsgPreset(0xA);
                            msg->SetAbsPos(5);
                            msg->MakeMsg(0x96);

                            if (over_item_no != 0) {
                                msg->MakeMsg(0x99);

                                char *item_name[1] = {nullptr};
                                item_name[0] = GetItemMessage(over_item_no);
                                CDataCommon *data = GetCommonItemData(over_item_no);
                                msg->SetMsgItemNo(item_name, 1);
                                msg->SetMsgVolumeNoOne(data->max_num);
                            }

                            CMenuPosDataForm *form = MenuCommonInfo->cursor_form;

                            if (form != nullptr) {
                                form->draw_flag = false;
                            }
                        }
                    }

                    break;
                case MENU_ITEM_KEY_ACTION_LEAVE_PAGE:
                    this->IsCancelNoneLoadItem();
                    break;
                case MENU_ITEM_KEY_ACTION_UNUSED:
                    break;
                case MENU_ITEM_KEY_ACTION_BUILD_UP_INFO:
                    this->NextModeBuildUpInfo(this->view_weapon);
                    break;
            }

            if (item_used != 0) {
                this->SetItemEffect();
            }

            if (leaving == true) {
                this->mode = MENU_ASK_MODE_CLOSE;
                MenuCommonInfo->key_enable = false;
                MenuRepairMan->Clear();

                if (MenuSpectolSatusCheckForm != nullptr) {
                    MenuSpectolSatusCheckForm->SetAction("\x8A\x4F\x82\xD6");
                    this->status_check_ready = false;
                }

                if (CheckTrushMenu() != 0 && ItemOverFlowCheckFlag == true) {
                    MenuCommonInfo->open_type -= 0x10;
                }

                StartReadBG();
                this->chara_reload = false;

                if (0 <= this->equipped_model_no) {
                    int          chara_no = {};
                    CHARA_DATA **chr_ptr =
                        &MenuUserParam.chara[chara_no = this->GetActiveCharaNo()];
                    int model_no = (*chr_ptr)->equip[0].GetModelNo();

                    if (this->equipped_model_no != model_no) {
                        if (const auto model_name = MainCharaModelName(chara_no, 0)) {
                            std::string full_path = "mainchr/" + *model_name;
                            int         file_size = {};
                            SetMenuEtcFlag(MENU_ETC_FLAG_CHARA_RELOAD);
                            MainCharaReadStackReadAdr =
                                reinterpret_cast<u8 *>(MainCharaReadStack.stGetTop());
                            MainCharaReadBuffer.model = reinterpret_cast<u_int *>(MainCharaReadStackReadAdr);
                            LoadFileBG(full_path.data(), dc2::memory::RemainingBytes(MainCharaReadStack), &file_size);
                            unsigned int blocks = QuadwordsFor(file_size);
                            MainCharaReadStack.Alloc(blocks);
                            MainCharaReadStack.Align64();
                            MainCharaReadBuffer.skin =
                                reinterpret_cast<u_int *>(MainCharaReadStack.stGetTop());

                            auto skin_path = (*chr_ptr)->equip[4].DataPath();

                            if (skin_path) {
                                file_size = 0;
                                LoadFileBG(skin_path->data(), dc2::memory::RemainingBytes(MainCharaReadStack), &file_size);
                                blocks = QuadwordsFor(file_size);
                                MainCharaReadStack.Alloc(blocks);
                            }

                            MainCharaReadStack.Align64();
                            MainCharaReadBuffer.outline =
                                reinterpret_cast<u_int *>(MainCharaReadStack.stGetTop());
                            auto outline_path = (*chr_ptr)->equip[3].DataPath();

                            if (outline_path) {
                                file_size = 0;
                                LoadFileBG(outline_path->data(), dc2::memory::RemainingBytes(MainCharaReadStack), &file_size);
                                blocks = QuadwordsFor(file_size);
                                MainCharaReadStack.Alloc(blocks);
                            }

                            this->chara_reload = true;
                        }
                    }
                }

                InitFishBoiledEffect(nullptr, nullptr);
                this->CheckSoundLoad();

                if (CheckTrushMenu() != 0) {
                    this->FadeOutMenu(0x28, 0.0f);
                } else {
                    // Runs the script that starts closing the menu.
                    this->ExeScript("\x91\x4F\x8F\x49\x97\xB9\x8F\x88\x97\x9D");
                    MenuMainFrameModeSet(MENU_MAIN_FRAME_SLIDE_BACK, true);
                    ReturnMenuIntern(0);

                    if (MenuActionChara[0] != nullptr) {
                        MenuActionChara[0]->SetFadeFlag(1);
                        MenuActionChara[0]->Show(0, 1);
                    }
                }
            }

            break;
        }
        case MENU_ASK_MODE_ITEM_OVER:
            if (trigger != 0) {
                this->mode = MENU_ASK_MODE_NONE;
                MenuMesForm[7]->draw_flag = false;
                CMenuPosDataForm *form = MenuCommonInfo->cursor_form;

                if (form != nullptr) {
                    form->draw_flag = true;
                }

                MenuSePlay(SYSTEM_SE_DECIDE);
            }

            break;
        case MENU_ASK_MODE_ROD_POINTS: {
            switch (this->step) {
                case MENU_ROD_POINTS_STEP_ADJUST: {
                    int previous = MenuCommonInfo->cursor;

                    if (pad & MENU_SELECT_KEY_UP) {
                        MenuCommonInfo->cursor = previous - 1;
                    }

                    if (pad & MENU_SELECT_KEY_DOWN) {
                        MenuCommonInfo->cursor += 1;
                    }

                    if (MenuCommonInfo->cursor < 0) {
                        MenuCommonInfo->cursor = 0;
                    }

                    if (MenuCommonInfo->cursor > 4) {
                        MenuCommonInfo->cursor = 4;
                    }

                    if (previous != MenuCommonInfo->cursor) {
                        MenuSePlay(SYSTEM_SE_CURSOR);
                    }

                    CGameDataUsed *item = this->view_weapon;
                    WEAPON_USED   *saved_weapon = &SpectolInfoStay.data.weapon;
                    WEAPON_USED   *weapon = &item->data.weapon;
                    int            spare_points = weapon->fusion_point / MENU_ROD_POINTS_PER_LEVEL;
                    int            selected = MenuCommonInfo->cursor;
                    short          value = weapon->attribute[selected];

                    if (0 < value - saved_weapon->attribute[selected]) {
                        if (0 < value) {
                            if (pad & MENU_SELECT_KEY_LEFT) {
                                weapon->attribute[selected] = value - 1;
                                weapon->fusion_point += MENU_ROD_POINTS_PER_LEVEL;
                                MenuSePlay(SYSTEM_SE_CURSOR);
                            }
                        }
                    }

                    if (0 < spare_points) {
                        if (weapon->attribute[MenuCommonInfo->cursor] < MENU_ROD_PARAM_MAX &&
                            (pad & MENU_SELECT_KEY_RIGHT)) {
                            weapon->fusion_point -= MENU_ROD_POINTS_PER_LEVEL;
                            weapon->attribute[MenuCommonInfo->cursor] += 1;

                            if (weapon->fusion_point < 0) {
                                weapon->fusion_point = 0;
                            }

                            MenuSePlay(SYSTEM_SE_CURSOR);
                        }
                    }

                    if (trigger & MENU_PUSH_BUTTON_DECIDE) {
                        int changed = false;
                        int i = 0;

                        do {
                            if (saved_weapon->attribute[i] < weapon->attribute[i]) {
                                changed = true;
                            }

                            i += 1;
                        } while (i < 5);

                        if (changed != 0) {
                            this->step = MENU_ROD_POINTS_STEP_CONFIRM_SAVE;
                            this->ExeScript("FPOK");
                            MenuSePlay(SYSTEM_SE_DECIDE);
                        } else {
                            MenuSePlay(SYSTEM_SE_CANCEL);
                        }
                    } else if (trigger & MENU_PUSH_BUTTON_CANCEL) {
                        this->step = MENU_ROD_POINTS_STEP_CONFIRM_DISCARD;
                        this->ExeScript("FPCANCEL");
                    }

                    break;
                }
                case MENU_ROD_POINTS_STEP_CONFIRM_SAVE: {
                    int answer = trigger == MENU_PUSH_BUTTON_DECIDE && inventory_browser::Answer(*this, 7) == 0 ? 1 : 2;

                    if (answer == 1) {
                        MenuSePlay(SYSTEM_SE_PARAM_UP);
                        this->viewing_weapon = false;
                        this->mode = MENU_ASK_MODE_NONE;
                        this->ExeScript("RET_FPMODE");
                    }

                    if (answer == 2) {
                        this->step = MENU_ROD_POINTS_STEP_ADJUST;
                        this->ExeScript("RET_FPMODE");
                        MenuSePlay(SYSTEM_SE_CANCEL);
                    }

                    break;
                }
                case MENU_ROD_POINTS_STEP_CONFIRM_DISCARD: {
                    int answer = trigger == MENU_PUSH_BUTTON_DECIDE && inventory_browser::Answer(*this, 7) == 0 ? 1 : 2;

                    if (answer == 1) {
                        this->view_weapon->CopyGameData(&SpectolInfoStay);
                        this->viewing_weapon = false;
                        this->mode = MENU_ASK_MODE_NONE;
                        this->step = MENU_ROD_POINTS_STEP_ADJUST;
                        this->ExeScript("RET_FPMODE");
                        MenuSePlay(SYSTEM_SE_DECIDE);
                    }

                    if (answer == 2) {
                        this->step = MENU_ROD_POINTS_STEP_ADJUST;
                        this->ExeScript("RET_FPMODE");
                        MenuSePlay(SYSTEM_SE_CANCEL);
                    }

                    break;
                }
            }

            break;
        }
        default: {
            mgCMemory *load_stack = &MenuCharaLoadStack;
            int        extend_result = this->ExtendCommand(pad, trigger);

            switch (this->mode) {
                case MENU_ASK_MODE_SPECTOL:
                    if (extend_result == 2) {
                        SetEffectSpectolBreak(load_stack, MenuEffect[0], this->ask_para.item->item_no);
                        MenuCommonInfo->FadeOutMenuBGMVol(-6, 0x18);
                        MenuSePlay(0, MenuItemSpectolTransSoundBuffer, load_stack);
                        Save_AskParamInfo = this->ask_para.item;
                    }

                    if (extend_result == 3) {
                        int index = GetSameAdrressUserData(this->ask_para.item2, 0);
                        MenuCommonInfo->top_line = 0;
                        MenuItem_ItemBoardTopSelect = index;
                        MenuCommonInfo->cursor = static_cast<short>(index);
                    }

                    break;
                case MENU_ASK_MODE_FUSION:
                    /**
                     *
                     * Blink counter of the raised fusion parameters.
                     *
                     */
                    static s8 fusion_blinkcnt = 0;

                    fusion_blinkcnt += 1;

                    if (fusion_blinkcnt >= MENU_FUSION_BLINK_PERIOD) {
                        fusion_blinkcnt = 0;
                    }

                    /**
                     *
                     * Non-zero while a different weapon's fusion preview is shown.
                     *
                     */
                    static s8 diffent_weapon_dispflag = false;

                    if (extend_result == 2) {
                        diffent_weapon_dispflag = false;
                        SetEffectSpectolFusion(load_stack, MenuEffect, SpectolInfo[0],
                                               this->key_arg_no == ITEM_MENU_PANEL_WEAPON);
                        int origin[2]{};
                        if (!menu_debug_flag && !inventory_browser::RowPosition(origin, trans_spectol_pos, true)) {
                            MenuEffect[1]->SetTexInfo(nullptr, nullptr);
                        }

                        if (this->key_arg_no == ITEM_MENU_PANEL_WEAPON) {
                            MenuEffect[1]->SetTexInfo(nullptr, nullptr);
                        }

                        load_stack->Alloc(0x100);
                        MenuCommonInfo->FadeOutMenuBGMVol(-6, 0x18);
                        StartReadBG();
                        int fusion_file_size = {};
                        LoadFileBG("snd2/sp/SP_005.sound.json", dc2::memory::RemainingBytes(*load_stack), &fusion_file_size);
                        unsigned int blocks = QuadwordsFor(fusion_file_size);
                        load_stack->Alloc(blocks);
                        SpectolFusionTargetChara = nullptr;
                        SpectolFusion_LeftOrRight = 0;

                        if (this->key_arg_no == ITEM_MENU_PANEL_EQUIPMENT &&
                            (view_mode == MENU_ITEM_VIEW_MAX || view_mode == MENU_ITEM_VIEW_MONICA)) {
                            SpectolFusionTargetChara = MenuActionChara[0];
                        } else if (this->view_mode == MENU_ITEM_VIEW_WEAPON) {
                            SpectolFusionTargetChara = MenuActionChara[0];

                            if (this->view_weapon != SpectolInfo[0]) {
                                diffent_weapon_dispflag = true;
                            }
                        }

                        int weapon_kind = SpectolInfo[0]->item_type;

                        if (this->key_arg_no == ITEM_MENU_PANEL_EQUIPMENT) {
                            if (weapon_kind == ITEM_DATA_MAX_GUN || weapon_kind == ITEM_DATA_MONICA_MAGIC) {
                                SpectolFusion_LeftOrRight = 1;
                            }
                        }
                    }

                    if (extend_result == 3) {
                        if (this->view_mode == MENU_ITEM_VIEW_WEAPON) {
                            CActionChara *chara = nullptr;

                            if (0 < this->view_weapon->IsBuildUp(nullptr, nullptr, nullptr)) {
                                chara = MenuActionChara[0];
                            }

                            SetBuildUpInfoChara(chara, ActiveMenuWeaponCharaRange);
                        }

                        if (this->view_mode != MENU_ITEM_VIEW_WEAPON || diffent_weapon_dispflag == true) {
                            this->key_arg_no = ITEM_MENU_PANEL_WEAPON;
                            this->view_mode = MENU_ITEM_VIEW_WEAPON;
                            this->view_weapon = SpectolInfo[0];
                            CMenuItemInfoPt->view_chara = this->view_weapon->item_no;
                            this->ModelReadStart(this->view_mode, 1, 1);
                            SetSpectolInfo(nullptr, nullptr);
                        }
                    }

                    if (this->step == 0) {
                        MenuFormUpdataAttachInfo(MenuSpectolSatusCheckForm,
                                                 &SepectolFusionBeforeAfterCheck, 0, 0,
                                                 save_spectol_fusion_param);
                    }

                    if (this->step == 2) {

                        MENUFORMPARTS_TYPE *index_part = {};
                        int                 i = {};
                        int                 blink_on = {};
                        MENUFORMPARTS_TYPE *volume_part = {};
                        blink_on = true;

                        if (fusion_blinkcnt > PAL_TIMING(MENU_FUSION_BLINK_LAST_ON, 30)) {
                            blink_on = false;
                        }

                        i = 0;

                        do {
                            index_part = BuildUpFormInfoIndex[i];
                            volume_part = BuildUpFormInfoStatusVol[i];

                            if (index_part != nullptr && volume_part != nullptr) {
                                index_part->rgba[0] = MENU_FUSION_COLOR_NORMAL;
                                index_part->rgba[1] = MENU_FUSION_COLOR_NORMAL;
                                index_part->rgba[2] = MENU_FUSION_COLOR_NORMAL;
                                volume_part->rgba[0] = MENU_FUSION_COLOR_NORMAL;
                                volume_part->rgba[1] = MENU_FUSION_COLOR_NORMAL;
                                volume_part->rgba[2] = MENU_FUSION_COLOR_NORMAL;

                                if (0 < save_spectol_fusion_param[i] && blink_on != 0) {
                                    index_part->rgba[0] = MENU_FUSION_COLOR_RAISED_R;
                                    index_part->rgba[1] = MENU_FUSION_COLOR_RAISED_G;
                                    index_part->rgba[2] = MENU_FUSION_COLOR_RAISED_B;
                                    volume_part->rgba[0] = MENU_FUSION_COLOR_RAISED_R;
                                    volume_part->rgba[1] = MENU_FUSION_COLOR_RAISED_G;
                                    volume_part->rgba[2] = MENU_FUSION_COLOR_RAISED_B;
                                }
                            }

                            i += 1;
                        } while (i < 10);
                    }

                    break;
                case MENU_ASK_MODE_TRUSH:
                    if (extend_result == 2 && this->view_mode == MENU_ITEM_VIEW_WEAPON) {
                        if (this->view_weapon == this->ask_para.item && this->ask_para.item->item_no <= 0) {
                            this->ReturnActiveCharaViewMode(0);
                        }
                    }

                    break;
            }

            if (state == MENU_ASK_MODE_FUSION) {
                if (extend_result != 0 && MenuSpectolSatusCheckForm != nullptr) {
                    MenuSpectolSatusCheckForm->SetAction("\x8A\x4F\x82\xD6");
                }
            }

            if (state == MENU_ASK_MODE_SPECTOL && extend_result != 0) {
                if (MenuSpectolSatusCheckForm != nullptr) {
                    MenuSpectolSatusCheckForm->SetAction("\x8A\x4F\x82\xD6");
                }

                if (MenuSpectolSatusCheckBGFadeForm != nullptr) {
                    MenuSpectolSatusCheckBGFadeForm->draw_flag = false;
                }

                MenuDCMsg[4]->put_centering = 0;
            }

            if (this->mode == MENU_ASK_MODE_NONE) {
                CMenuPosDataForm *form = MenuCommonInfo->cursor_form;

                if (form != nullptr) {
                    form->draw_flag = true;
                }

                if (state == MENU_ASK_MODE_SPECTOL) {
                    if (extend_result == 4 && this->view_mode == MENU_ITEM_VIEW_WEAPON &&
                        this->view_weapon == Save_AskParamInfo) {
                        this->ReturnActiveCharaViewMode(0);
                    }
                }

                if (state == MENU_ASK_MODE_FUSION) {
                    int i = 0;

                    do {
                        MENUFORMPARTS_TYPE *index = BuildUpFormInfoIndex[i];
                        MENUFORMPARTS_TYPE *volume = BuildUpFormInfoStatusVol[i];

                        if (index != nullptr && volume != nullptr) {
                            index->rgba[0] = MENU_FUSION_COLOR_NORMAL;
                            index->rgba[1] = MENU_FUSION_COLOR_NORMAL;
                            index->rgba[2] = MENU_FUSION_COLOR_NORMAL;
                            volume->rgba[0] = MENU_FUSION_COLOR_NORMAL;
                            volume->rgba[1] = MENU_FUSION_COLOR_NORMAL;
                            volume->rgba[2] = MENU_FUSION_COLOR_NORMAL;
                        }

                        i += 1;
                    } while (i < 10);
                }
            }

            break;
        }
    }

    return 1;
}

void local_item_infoview_set(MENUFORMPARTS_TYPE *part, CGameDataUsed *item) {
    if (part != nullptr) {
        part->etc_info[0] = 0;
        part->etc_info[1] = item->item_no;
        part->draw_flag = true;
    }
}

static void UpdateBaitArtwork(CMenuPosDataForm *form, CGameDataUsed *equip) {
    CGameDataUsed *esa = MenuUserDataManPtr->GetActiveEsa();
    const bool is_rod = equip->IsFishingRod() && esa;
    int esa_num = 0;

    if (is_rod) {
        MENUFORMPARTS_TYPE *esa_part = form->GetPartInfo("esa0");

        if (esa_part != nullptr) {
            esa_part->etc_info[1] = esa->item_no;
        }

        esa_num = esa->GetNum();
    }

    // Shows the bait board, the bait and the lure parts only while a fishing rod is equipped.
    form->SetPartDrawFlag("\x83\x47\x83\x54\x94\xC2", is_rod != 0);
    form->SetPartDrawFlag("esa0", is_rod);
    form->SetPartDrawFlag("\x83\x47\x83\x54", is_rod);
    form->SetPartDrawFlag("\x83\x8B\x83\x41\x81\x5B", is_rod);
    form->SetNumber("esanum", esa_num);

    if (is_rod && MenuUserDataManPtr->GetFishingRodNo() == ITEM_ID_FISHING_ROD) {
        form->SetPartDrawFlag("\x83\x8B\x83\x41\x81\x5B", false);
    }
}

void MenuItemCharaViewCheck(CHARA_DATA *chara, int chara_no, int flag) {
    CMenuPosDataForm *form = CMenuItemInfoPt->view_form[chara_no];

    if (form->draw_flag != 0 && form->rgba[3] > 0) {
        int                 blink = static_cast<int>(64.0f * sinf(WeaponWarningCounter));
        float               hp_rate = GetCommonGageRate(&chara->hp);
        MENUFORMPARTS_TYPE *hp_bar = CMenuItemInfoPt->hp_bar[chara_no];

        if (hp_bar != nullptr) {
            hp_bar->w = static_cast<int>(168.0f * hp_rate);

            if (168.0f < hp_bar->w) {
                hp_bar->w = 168.0f;
            }

            hp_bar->rgba[0] = 0x80;
            hp_bar->rgba[1] = 0x80;
            hp_bar->rgba[2] = 0x80;

            if (hp_rate < 0.2f) {
                hp_bar->rgba[0] = blink + 0x80;
                hp_bar->rgba[1] = hp_bar->rgba[2] = 0x80 - blink;
            }
        }

        dc2::text::SetMenuValue(*form, "hp0", GetDispVolumeForFloat(chara->hp.now), dc2::text::MenuValueStyle::Gauge);
        dc2::text::SetMenuValue(*form, "hp1", static_cast<int>(chara->hp.max), dc2::text::MenuValueStyle::Gauge);

        if (menu_debug_flag) {
            for (int i = 0; i < 3; ++i) {
                if (auto *part = form->GetPartInfo(local_over_flow_baseposname[i]))
                    part->etc_info[1] = chara->active_item[i].item_no;
                char name[16];
                std::snprintf(name, sizeof(name), "item%dnum", i);
                if (auto *part = form->GetPartInfo(name)) part->etc_info[1] = chara->active_item[i].GetNum();
            }
            local_item_infoview_set(form->GetPartInfo("wep0"), &chara->equip[0]);
            local_item_infoview_set(form->GetPartInfo("wep1"), &chara->equip[1]);
        }
        form->SetNumber("DEF", MenuUserDataManPtr->GetDefenceVol(chara_no));
        if (chara_no == USER_CHARA_MAX) UpdateBaitArtwork(form, chara->equip);
    }
}

/**
 *
 * Updates the ridepod status form's health, capacity, defence and part warning colours.
 *
 * @mangled MenuPosFormValueSetCharaRobo__FP9ROBO_DATAi
 * @address 0x24CB20
 * @size 0x498
 */
static void MenuPosFormValueSetCharaRobo(ROBO_DATA *robo, int flag) {
    float               sway = {};
    MENUFORMPARTS_TYPE *hp_part = {};
    float               rate = {};
    MENUFORMPARTS_TYPE *batu = {};
    int                 green = {};
    CGameDataUsed      *parts = {};
    MENUFORMPARTS_TYPE *whp_bar = {};
    int                 capacity = {};

    if (robo == nullptr) {
        return;
    }

    CMenuPosDataForm *form = CMenuItemInfoPt->view_form[3];

    if (form == nullptr) {
        return;
    }

    int red = 0x80;
    green = red;
    int blink = static_cast<int>(64.0f * sinf(WeaponWarningCounter));
    parts = robo->parts;
    COMMON_GAGE *hp = &robo->hp;
    hp_part = form->GetPartInfo("hp_bar");

    if (hp_part != nullptr) {
        hp_part->w = static_cast<int>(140.0f * GetCommonGageRate(hp));
    }

    MENUFORMPARTS_TYPE *hp_end = form->GetPartInfo("needle");

    if (hp_end != nullptr && hp_part != nullptr) {
        hp_end->x = hp_part->x + hp_part->w - 4.0f;
        hp_end->y = hp_part->y - 10.0f;
    }

    dc2::text::SetMenuValue(*form, "hp0", GetDispVolumeForFloat(hp->now), dc2::text::MenuValueStyle::Gauge);
    dc2::text::SetMenuValue(*form, "hp1", static_cast<int>(hp->max), dc2::text::MenuValueStyle::Gauge);
    capacity = 0;
    dc2::text::SetMenuValue(*form, "capuse", CheckNowRoboUseCapacity(&capacity), dc2::text::MenuValueStyle::Gauge);
    dc2::text::SetMenuValue(*form, "capmax", capacity, dc2::text::MenuValueStyle::Gauge);
    int part_defence = MenuUserParam.robo->parts[1].data.robopart.defence;
    int defence = MenuUserParam.robo->GetDefenceVol();
    form->SetNumber("shkitm", GetShiledKitLimmit(MenuUserDataManPtr->CheckRobotCore()) * 4);
    form->SetNumber("shkitn", defence - part_defence);
    form->SetNumber("DEF", part_defence);
    local_item_infoview_set(form->GetPartInfo("wep0"), parts);
    int whp[2];
    rate = parts->GetWHp(whp);

    if (rate < 0.2f) {
        green = red = 0x80 - blink;

        if (rate == 0.0f) {
            red = blink + 0x80;
        }
    }

    for (const char *name : {"wepfrm", "whp00", "slu1", "whp01", "wep0", "batu0"}) {
        auto *part = form->GetPartInfo(const_cast<char *>(name));
        if (!part) continue;
        part->rgba[0] = red;
        part->rgba[1] = green;
        part->rgba[2] = green;
    }

    dc2::text::SetMenuValue(*form, "whp00", whp[0], dc2::text::MenuValueStyle::Gauge);
    dc2::text::SetMenuValue(*form, "whp01", whp[1], dc2::text::MenuValueStyle::Gauge);
    whp_bar = form->GetPartInfo("whp_bar");

    if (whp_bar != nullptr) {
        whp_bar->w = static_cast<int>(108.0f * rate);
    }

    batu = form->GetPartInfo("batu0");

    if (batu != nullptr) {
        batu->draw_flag = false;

        if (rate == 0.0f) {
            batu->draw_flag = true;
        }
    }

    local_item_infoview_set(form->GetPartInfo("wep2"), &parts[2]);

    if (CMenuItemInfoPt->voice_part != nullptr) {
        /**
         *
         * Pulse phase of the character voice indicator.
         *
         */
        static float counter = 0.0f;
        counter += 1.0f;

        if (!(counter <= 44.0f)) {
            counter = 0.0f;
        }

        CMenuItemInfoPt->voice_part->draw_flag = robo->voice_unit != 0;
        CMenuItemInfoPt->voice_part->x = 150.0f;
        CMenuItemInfoPt->voice_part->y = -252.0f;

        if (robo->voice_flag != 0) {
            sway = 8.0f * sinf(0.06981317f * counter);
            CMenuItemInfoPt->voice_part->x += sway;
            CMenuItemInfoPt->voice_part->y -= sway;
        }
    }

    dc2::text::SetMenuValue(*form, "corep", GetDispVolumeForFloat(robo->abs.now), dc2::text::MenuValueStyle::Gauge);
}

void MenuPosFormValueSetMonster(MOS_CHANGE_PARAM *monster, CHARA_DATA *chara) {
    CMenuPosDataForm *form = CMenuItemInfoPt->view_form[4];

    if (form == nullptr || monster == nullptr || chara == nullptr) {
        return;
    }

    MENUFORMPARTS_TYPE *part = {};
    MOS_CHANGE_PARAM   *mos = &monster[get_gajji_id_from_monster_progress_table(CMenuItemInfoPt->mos_id, nullptr)];
    part = form->GetPartInfo("hp_bar");

    if (part != nullptr) {
        part->w = static_cast<int>(168.0f * GetCommonGageRate(&chara->hp));
    }

    dc2::text::SetMenuValue(*form, "hp0", GetDispVolumeForFloat(chara->hp.now), dc2::text::MenuValueStyle::Gauge);
    dc2::text::SetMenuValue(*form, "hp1", static_cast<int>(chara->hp.max), dc2::text::MenuValueStyle::Gauge);
    form->SetNumber("at", mos->GetAttackVol(-1));
    form->SetNumber("def", mos->GetDefenceVol(-1));
    part = form->GetPartInfo("whp_bar");

    if (part != nullptr) {
        part->w = static_cast<int>(140.0f * GetCommonGageRate(&mos->hp));
    }

    dc2::text::SetMenuValue(*form, "whp0", GetDispVolumeForFloat(mos->hp.now), dc2::text::MenuValueStyle::Gauge);
    dc2::text::SetMenuValue(*form, "whp1", static_cast<int>(mos->hp.max), dc2::text::MenuValueStyle::Gauge);
    part = form->GetPartInfo("abs");

    if (part != nullptr) {
        part->w = static_cast<int>(140.0f * mos->abs.GetRate());
    }
}

int CheckBuildUp(CGameDataUsed *weapon, int *result0, int *result1, int *result2) {
    if (weapon != nullptr) {
        return weapon->IsBuildUp(result0, result1, result2);
    }

    return 0;
}

int BuildUpWeaponTrans(CGameDataUsed *item, int item_no) {
    if (!item || !balance::AcquisitionAllowed(item->item_no, item_no)) return false;
    const auto &registered = dc2::catalog::RegisteredItems();
    if (registered.contains(item->item_no) || registered.contains(item_no)) {
        const auto *source = GetWeaponInfoData(item->item_no);
        if (!source || item->used_type != USED_ITEM_TYPE_WEAPON ||
            std::find(source->buildup_weapon, source->buildup_weapon + 3, item_no) == source->buildup_weapon + 3)
            return false;
    }
    CDataWeapon *data = GameItemDataManage.GetWeaponData(item_no);

    if (data == nullptr) {
        return false;
    }

    int old_item_no = item->item_no;
    item->item_no = item_no;
    item->item_type = GameItemDataManage.GetDataType(item_no);
    WEAPON_USED *weapon = &item->data.weapon;

    if (strcmp(item->GetName(ITEM_NAME_TYPE_PLAIN), GetItemMessage(old_item_no)) == 0) {
        item->SetName(GetItemMessage(item_no));
    }

    weapon->level = 0;
    float rate = 0.0f;

    if (weapon->abs.max != 0.0f) {
        rate = weapon->abs.now / weapon->abs.max;
    }

    weapon->abs.max = data->levelup_exp;
    weapon->abs.now = data->levelup_exp * rate;
    weapon->status[WEAPON_STAT_ATTACK] += 0.1f * data->status[WEAPON_STAT_ATTACK];

    for (int i = 0; i < 8; i++) {
        weapon->attribute[i] += 0.1f * data->attribute[i];
    }

    weapon->special = CheckWeaponAttribute(weapon->special, data->special);
    item->CheckParamLimmit();
    // An equipped weapon can change branches in place without an equipment swap.
    if (auto *battle = GetBattleCharaInfo(); battle && battle->chara_type == BATTLE_CHARA_HUMAN &&
        (battle->chr_no == USER_CHARA_MAX || battle->chr_no == USER_CHARA_MONICA) && battle->equip &&
        (item == &battle->equip[CHARA_EQUIP_MELEE] || item == &battle->equip[CHARA_EQUIP_SUB])) {
        battle->RefreshParamater();
    }
    dc2::events::Publish({.kind = dc2::events::Kind::BuildUp, .item = old_item_no, .target = item_no});
    GetSaveData()->SetBitFlag(0x31, 1);
    return true;
}

/**
 *
 * Draws the three texture sections of a weapon name board.
 *
 */
void BuildUpWeaponNameBoardDraw(mgCDrawPrim *prim, float x, float y, int width) {
    mgRect<int> left_rect(0xAC, 0x76, 8, 0x20);
    mgRect<int> middle_rect(0xB4, 0x76, 4, 0x20);
    mgRect<int> right_rect(0xB8, 0x76, 8, 0x20);
    PrimQuad(prim, x, y, left_rect);
    mgRect<int> put_rect(x + 8.0f, y, width - 16, 0x20);
    PrimQuad(prim, put_rect, middle_rect);
    PrimQuad(prim, x + width - 8.0f, y, right_rect);
}

namespace {

void PlanText(std::string text, int x, int y, int width, int size = 12, bool gold = false, int alpha = 128, bool centered = false) {
    CFont font;
    font.SetFuchi(FUCHI_SHADOW_BLACK);
    font.SetColor(gold ? 128 : 120, gold ? 108 : 120, gold ? 68 : 120, alpha);
    const int height = size + 4;
    int measured = 0;
    int measured_height = 0;
    font.SetDrawSize(size, height);
    font.SetClearance(size, height);
    font.CalcDrawWH(text.data(), &measured, &measured_height);
    if (measured > width) {
        size = std::max(1, size * width / measured);
        font.SetDrawSize(size, height);
        font.SetClearance(size, height);
    }
    if (centered) {
        font.CalcDrawWH(text.data(), &measured, &measured_height);
        x += std::max(0, width - measured) / 2;
    }
    font.DrawDirect(text.data(), x, y);
}

void PlanButton(plan_layout::Rect bounds, const std::string &text, bool enabled = true) {
    if (!enabled) {
        return;
    }
    DrawMenuFillBox(bounds.x, bounds.y, bounds.w, bounds.h, 128, 95, 72, 40);
    DrawMenuFillBox(bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2, 128, 44, 32, 21);
    PlanText(text, bounds.x + 7, bounds.y + 3, bounds.w - 14, 12, true);
}

std::string PlanWeaponName(int item) {
    const char *name = GetItemMessage(item);
    return name && *name ? name : std::format("Weapon {}", item);
}

struct PlannerPanel {
    dc2::ui::MenuTranslation origin;

    void Fill(int x, int y, int w, int h, int alpha, int r, int g, int b) const {
        DrawMenuFillBox(x + origin.x, y + origin.y, w, h, alpha, r, g, b);
    }
    void Text(std::string text, int x, int y, int w, int size = 12, bool gold = false) const {
        PlanText(std::move(text), x + origin.x, y + origin.y, w, size, gold);
    }
    void Button(plan_layout::Rect box, const std::string& text, bool enabled = true) const {
        box.x += origin.x;
        box.y += origin.y;
        PlanButton(box, text, enabled);
    }
};

void DrawPlanTreeLine(const PlannerPanel& panel, int x0, int y0, int x1, int y1, bool highlighted) {
    const auto view = plan_layout::tree_view;
    const int left = std::max(std::min(x0, x1), view.x);
    const int top = std::max(std::min(y0, y1), view.y);
    const int right = std::min(std::max(x0, x1) + 2, view.x + view.w);
    const int bottom = std::min(std::max(y0, y1) + 2, view.y + view.h);
    if (left < right && top < bottom) {
        panel.Fill(left, top, right - left, bottom - top, 128, highlighted ? 126 : 79,
                        highlighted ? 103 : 68, highlighted ? 57 : 53);
    }
}

void DrawWeaponPlanTree(const PlannerPanel& panel, int source, const Route &route) {
    const auto &tree = weapon_plan.tree;
    const auto find_node = [&](int id) { return std::ranges::find(tree.nodes, id, &TreeNode::item_id); };
    panel.Text("Goal  " + PlanWeaponName(route.goal), 47, 99, 415, 12, true);

    // Draw the selected path last so it stays visible where branches merge.
    for (bool highlighted : {false, true}) {
        for (const auto &edge : tree.edges) {
            const auto next = std::ranges::find(route.steps, edge.target);
            const bool on_route = next != route.steps.end() &&
                                  edge.source == (next == route.steps.begin() ? source : *(next - 1));
            if (highlighted != on_route) {
                continue;
            }
            const auto a = find_node(edge.source);
            const auto b = find_node(edge.target);
            if (a == tree.nodes.end() || b == tree.nodes.end()) {
                continue;
            }
            const auto from = weapon_plan.NodeRect(*a);
            const auto to = weapon_plan.NodeRect(*b);
            const int start_x = from.x + from.w;
            const int start_y = from.y + from.h / 2;
            const int end_y = to.y + to.h / 2;
            const int bend_x = start_x + 11;
            DrawPlanTreeLine(panel, start_x, start_y, bend_x, start_y, on_route);
            DrawPlanTreeLine(panel, bend_x, start_y, bend_x, end_y, on_route);
            DrawPlanTreeLine(panel, bend_x, end_y, to.x, end_y, on_route);
        }
    }
    for (const auto &node : tree.nodes) {
        if (!weapon_plan.NodeVisible(node)) {
            continue;
        }
        const auto box = weapon_plan.NodeRect(node);
        const bool on_route = node.item_id == source || std::ranges::find(route.steps, node.item_id) != route.steps.end();
        const int rim = node.item_id == route.goal ? 2 : 1;
        panel.Fill(box.x, box.y, box.w, box.h, 128, on_route ? 126 : 78,
                        on_route ? 103 : 64, on_route ? 57 : 49);
        panel.Fill(box.x + rim, box.y + rim, box.w - 2 * rim, box.h - 2 * rim, 128,
                        on_route ? 57 : 40, on_route ? 42 : 31, on_route ? 25 : 24);
        panel.Text(PlanWeaponName(node.item_id), box.x + 5, box.y + 6, box.w - 10, 11, on_route);
    }
    panel.Text("Up / Down  Goal     Left / Right  Pan", 47, 343, 405, 11);
    panel.Button(plan_layout::tree_left_button, "<", weapon_plan.column > 0);
    panel.Button(plan_layout::tree_right_button, ">", weapon_plan.column < weapon_plan.LastColumn());
}

struct PlanSupply {
    int item, needed, owned;
};

std::vector<PlanSupply> PlanSupplies(const dc2::weapon_build_up::Requirements &req) {
    std::vector<PlanSupply> rows;
    if (!req.current) return rows;
    for (int id = 175; id <= 183; ++id) {
        const auto *crystal = GameItemDataManage.GetAttachData(id);
        if (!crystal) continue;
        for (int stat = 0; stat < 9; ++stat) {
            const int gain = stat ? crystal->attribute[stat - 1] : crystal->status[WEAPON_STAT_ATTACK];
            const int count = dc2::weapon_build_up::CrystalsNeeded(req.required[stat], (*req.current)[stat], gain);
            if (count) rows.push_back({id, count, GetUserItemHaveNum(id)});
        }
    }
    return rows;
}

void DrawTracking(const PlannerPanel &panel, const CGameDataUsed &weapon) {
    const auto &p = weapon_plan;
    const auto &route = p.routes[p.target];
    panel.Text(p.compare ? "Compare Routes" : "Next Upgrade", 47, 55, 280, 17, true);
    panel.Text(p.write_failed ? "Pin save failed" : p.Pinned() ? "Pinned" : "", 337, 58, 126, 12, true);
    panel.Text(PlanWeaponName(p.source) + "  >  " + PlanWeaponName(route.goal), 47, 80, 416);
    panel.Button(plan_layout::route_left, "<", p.choice > 0);
    panel.Button(plan_layout::route_right, ">", p.choice + 1 < int(p.choices.size()));
    panel.Text(std::format("Route {} of {}     Next   {}", p.choice + 1, p.choices.size(),
                           PlanWeaponName(route.steps.front())), 83, 106, 346, 12, true);
    if (p.compare) {
        panel.Fill(255, 133, 1, 198, 128, 90, 65, 37);
        for (int side = 0; side < 2; ++side) {
            const int index = side == 0 ? p.choice : (p.choice + 1) % int(p.choices.size());
            const auto &steps = p.choices[index].steps;
            const int x = 47 + side * 216;
            panel.Text(std::format("Route {}    {} upgrades", index + 1, steps.size()), x, 135, 198, 12, !side);
            const int spacing = std::min(20, 149 / int(steps.size()));
            for (int i = 0; i < int(steps.size()); ++i)
                panel.Text(std::format("{}.  {}", i+1, PlanWeaponName(steps[i])), x, 157 + i*spacing, 198, 11, !side);
            int cost = 0;
            int foes = 0;
            if (auto req = dc2::weapon_build_up::GetRequirements(steps.front(), &weapon)) {
                for (auto part : PlanSupplies(*req)) cost += part.needed;
                foes = std::ranges::count(req->defeated, false);
            }
            panel.Text(std::format("Next   {} crystals   {} foes", cost, foes), x, 313, 198, 11, true);
        }
        panel.Text("Left / Right   Change route     Gold   Selected route", 47, 340, 413, 11);
    } else if (auto req = dc2::weapon_build_up::GetRequirements(route.steps.front(), &weapon)) {
        panel.Text("Crystal", 47, 133, 165, 11, true);
        panel.Text("Need", 176, 133, 40, 11, true);
        panel.Text("Own", 221, 133, 36, 11, true);
        panel.Text("Short", 261, 133, 42, 11, true);
        panel.Text("Possible drop", 313, 133, 150, 11, true);
        int y = 150;
        int points = 0;
        int price = 0;
        for (auto part : PlanSupplies(*req)) {
            const int missing = std::max(0, part.needed - part.owned);
            points += part.needed;
            // Shop 5 stocks these at the same base prices in all 16 chapter lists.
            price += missing * (part.item == 183 ? 200 : 150);
            panel.Text(PlanWeaponName(part.item), 47, y, 124, 11);
            panel.Text(std::to_string(part.needed), 176, y, 40, 11);
            panel.Text(std::to_string(part.owned), 221, y, 36, 11);
            panel.Text(std::to_string(missing), 261, y, 42, 11, missing > 0);
            for (const auto &enemy : base_monster_define) {
                if (!enemy.name[0]) break;
                if (std::ranges::find(enemy.drop_item, part.item) != std::end(enemy.drop_item)) {
                    panel.Text(enemy.name, 313, y, 150, 11);
                    break;
                }
            }
            y += 15;
        }
        if (y == 150) panel.Text("Stat requirements met", 47, y, 400, 12, true);
        y = std::max(y, 170);
        for (int i = 0; i < 3; ++i) {
            if (req->monsters[i] < 0 || req->defeated[i]) continue;
            const char *name = GetMonsterName(req->monsters[i]);
            panel.Text(std::string("Defeat   ") + (name ? name : std::to_string(req->monsters[i])), 47, y, 414, 11, true);
            y += 16;
        }
        panel.Text(std::format("SP   {}/{} needed      Star Items   ~{} Gilda for missing crystals",
                               weapon.data.weapon.fusion_point, points, price), 47, 341, 416, 11, true);
    }
    panel.Button(plan_layout::track_button, std::string(p.Pinned() ? "Unpin  " : "Pin route  ") + options::ButtonName(LanguageCode > 0 ? "cross" : "circle", ConfigGet()));
    panel.Button(plan_layout::toggle_view_button, std::string(p.compare ? "Needs  " : "Compare  ") +
                 options::ButtonName("triangle", ConfigGet()), p.choices.size() > 1);
    panel.Button(plan_layout::close_button, "Details  " + options::ButtonName(LanguageCode > 0 ? "circle" : "cross", ConfigGet()));
}

void DrawWeaponPlan(const CGameDataUsed &weapon) {
    if (weapon_plan.routes.empty()) {
        return;
    }
    gfx::UiAnchorScope anchor(gfx::UiAnchor{});
    ResetMenuScissor();
    const PlannerPanel panel{dc2::ui::MenuOffset("weapon_planner", "panel")};
    const auto box = plan_layout::panel;
    panel.Fill(box.x, box.y, box.w, box.h, 128, 104, 80, 46);
    panel.Fill(box.x + 2, box.y + 2, box.w - 4, box.h - 4, 128, 29, 22, 17);
    if (weapon_plan.tracking) {
        DrawTracking(panel, weapon);
        return;
    }
    panel.Text("Build Up Planner", 47, 55, 285, 17, true);
    if (weapon_plan.Pinned()) panel.Text("Pinned", 349, 58, 112, 12, true);
    if (!weapon_plan.show_tree)
        panel.Button(plan_layout::track_button, std::string(weapon_plan.choices.size() > 1 ? "Compare  " : "Needs  ") +
                     options::ButtonName(LanguageCode > 0 ? "cross" : "circle", ConfigGet()));
    panel.Text("From  " + PlanWeaponName(weapon.item_no), 47, 80, 414);
    panel.Button(plan_layout::toggle_view_button,
               std::string(weapon_plan.show_tree ? "Details  " : "Tree  ") + options::ButtonName("triangle", ConfigGet()));
    panel.Button(plan_layout::close_button, "Back  " + options::ButtonName(LanguageCode > 0 ? "circle" : "cross", ConfigGet()));
    const auto &route = weapon_plan.routes[weapon_plan.target];
    if (weapon_plan.show_tree) {
        DrawWeaponPlanTree(panel, weapon.item_no, route);
        return;
    }
    panel.Fill(224, 110, 1, 230, 128, 77, 58, 35);
    panel.Text(std::format("Goal  {}/{}", weapon_plan.target + 1, weapon_plan.routes.size()), 47, 100, 168, 11, true);

    const auto &target_box = plan_layout::targets;
    for (int row = 0; row < plan_layout::visible_targets; ++row) {
        const int index = weapon_plan.first_visible + row;
        if (index >= static_cast<int>(weapon_plan.routes.size())) {
            break;
        }
        const int y = target_box.y + row * plan_layout::target_row_height;
        if (index == weapon_plan.target) {
            panel.Fill(target_box.x, y, target_box.w, plan_layout::target_row_height, 128, 61, 44, 24);
        }
        panel.Text(PlanWeaponName(weapon_plan.routes[index].goal), target_box.x + 5, y + 3,
                 target_box.w - 10, 12, index == weapon_plan.target);
    }

    const int stage = weapon_plan.stage;
    const int next = route.steps[stage];
    const auto monica = balance::MonicaFor(next);
    const auto tuning = monica.wear_percent != 100 ? monica : balance::MeleeFor(next);
    const auto gun = balance::GunFor(next);
    if (gun.interval > 0 || gun.recovery >= 0) {
        const auto cadence = gun.interval > 0 ? std::format("{:.1f} shots/s", 30.0f / gun.interval)
                                              : std::format("{} ms recovery", (gun.recovery * 1000 + 15) / 30);
        const auto attack = gun.excess_divisor > 1 ? std::format("ATK 1/{} over {}", gun.excess_divisor, gun.soft_cap)
                                                   : std::format("ATK {:+}%", gun.attack_percent - 100);
        panel.Text(std::format("{}  Wear {:+}%  {}", attack, gun.wear_percent - 100, cadence),
                   233, 343, 231, 11, true);
    }
    if (tuning.wear_percent != 100) {
        const auto *target = GetWeaponInfoData(next);
        const auto cap = target && target->status_max[WEAPON_STAT_ATTACK] > tuning.soft_cap
            ? std::format("   1/{} over {}", tuning.excess_divisor, tuning.soft_cap) : std::string{};
        panel.Text(std::format("ATK {:+}%   Wear {:+}%{}", tuning.attack_percent - 100, tuning.wear_percent - 100, cap),
                   233, 343, 231, 11, true);
    }
    const int previous = stage == 0 ? weapon.item_no : route.steps[stage - 1];
    panel.Text("From  " + PlanWeaponName(previous), 233, 102, 230, 12);
    panel.Text("To      " + PlanWeaponName(next), 233, 124, 230, 13, true);
    panel.Button(plan_layout::previous_stage_button, "<", stage > 0);
    panel.Button(plan_layout::next_stage_button, ">", stage + 1 < static_cast<int>(route.steps.size()));
    panel.Text(std::format("Step {} of {}", stage + 1, route.steps.size()), 267, 153, 165);
    const auto requirements = dc2::weapon_build_up::GetRequirements(next, stage == 0 ? &weapon : nullptr);
    if (requirements) {
        panel.Text(requirements->current ? "Current / Required" : "Required Stats", 233, 175, 230, 11, true);
        constexpr const char *labels[] = {"Attack", "Flame", "Chill", "Lightning", "Cyclone",
                                          "Smash", "Exorcism", "Beast", "Scale"};
        int row = 0;
        for (std::size_t i = 0; i < requirements->required.size(); ++i) {
            const int required = requirements->required[i];
            if (required <= 0) {
                continue;
            }
            const int x = 233 + (row % 2) * 117;
            const int y = 193 + (row / 2) * 21;
            if (requirements->current) {
                const int current = (*requirements->current)[i];
                panel.Text(std::format("{} {}/{}", labels[i], current, required), x, y, 110, 11, current < required);
            } else {
                panel.Text(std::format("{} {}", labels[i], required), x, y, 110, 11);
            }
            ++row;
        }
        for (std::size_t i = 0; i < requirements->monsters.size(); ++i) {
            const int enemy = requirements->monsters[i];
            if (enemy >= 0) {
                const char *name = GetMonsterName(enemy);
                const std::string description = name && *name ? name : std::format("Enemy {}", enemy);
                panel.Text((requirements->defeated[i] ? "Defeated  " : "Defeat  ") + description,
                         233, 293 + static_cast<int>(i) * 19, 231, 11, !requirements->defeated[i]);
            }
        }
    }
    panel.Text("Up / Down  Goal     Left / Right  Step", 47, 343, 173, 11);
}

} // namespace

namespace qol {
namespace {
struct Journal {
    std::filesystem::path root;
    std::map<int, int> marks;
    std::map<int, std::vector<int>> routes;
    int product = 0, count = 0;
    std::map<int, int> ingredients;
};

Journal &Logbook() {
    static Journal book;
    const auto root = PathsSaveRoot();
    if (book.root != root) {
        book = {};
        book.root = root;
        std::ifstream input(root / "qol-items.txt");
        int id, bits;
        while (input >> id >> bits && id > 0 && bits > 0 && bits <= 3)
            book.marks[id] = bits;
    }
    return book;
}
int Marks(int id) {
    if (id <= 0 || !balance::Get().qol_inventory) return 0;
    const auto &marks = Logbook().marks;
    const auto it = marks.find(id);
    return it == marks.end() ? 0 : it->second;
}
}

bool Locked(int item) { return Marks(item) & 2; }
bool Favorite(int item) { return Marks(item) & 1; }

bool ToggleMark(int item, bool lock) {
    if (item <= 0 || !balance::Get().qol_inventory) return false;
    auto &book = Logbook();
    auto next = book.marks;
    if (!(next[item] ^= lock ? 2 : 1)) next.erase(item);
    const auto file = book.root / "qol-items.txt";
    auto pending = file;
    pending += ".tmp";
    std::ofstream output(pending);
    for (const auto &[id, flags] : next) output << id << ' ' << flags << '\n';
    output.close();
    if (!output) return false;
    std::error_code error;
    std::filesystem::rename(pending, file, error);
    if (error) return false;
    book.marks.swap(next);
    return true;
}

void Line(std::string text, int row) {
    PlanText(std::move(text), 16, 109 + row * 16, 276, 11, row == 0);
}

void ResetRoutes() { Logbook().routes.clear(); }
bool Pinned(int product, int count) {
    auto &book = Logbook();
    return book.product == product && book.count == count;
}
void Label(std::string text, int x, int y, int width, bool highlight) {
    PlanText(std::move(text), x, y, width, 12, highlight);
}

void PinRecipe(int product, int count, const std::map<int,int> &materials) {
    auto &book = Logbook();
    if (product == book.product && count == book.count) {
        book.product = 0;
        book.ingredients.clear();
        return;
    }
    book.product = product;
    book.count = count;
    book.ingredients = materials;
}

void DrawGoals(CUserDataManager &user) {
    auto &book = Logbook();
    int row = 1;
    auto *actor = GetBattleCharaInfo();
    if (balance::Get().qol_planner && actor && actor->equip &&
        (actor->chr_no == USER_CHARA_MAX || actor->chr_no == USER_CHARA_MONICA)) {
        for (int slot : {CHARA_EQUIP_MELEE, CHARA_EQUIP_SUB}) {
            auto &weapon = actor->equip[slot];
            if (weapon.used_type != USED_ITEM_TYPE_WEAPON) continue;
            const int type = GameItemDataManage.GetDataType(weapon.item_no);
            auto [it, fresh] = book.routes.try_emplace(type);
            auto &path = it->second;
            if (fresh) {
                std::ifstream input(book.root / std::format("weapon-plan-{}.txt", type));
                int id;
                while (path.size() < 128 && input >> id && id > 0 && GetCommonItemData(id) != nullptr) path.push_back(id);
            }
            auto current = std::ranges::find(path, weapon.item_no);
            if (current == path.end() || ++current == path.end()) continue;
            if (auto req = dc2::weapon_build_up::GetRequirements(*current, &weapon); req && req->current) {
                int stats = 0, foes = 0;
                for (int i = 0; i < 9; ++i) stats += (*req->current)[i] < req->required[i];
                for (int i = 0; i < 3; ++i) foes += req->monsters[i] >= 0 && !req->defeated[i];
                Line(std::format("{}   Missing {} stats / {} foes", PlanWeaponName(*current), stats, foes), row++);
            }
        }
    }
    if (balance::Get().qol_shopping && book.product) {
        Line(std::format("Shopping    {} x{}", PlanWeaponName(book.product), book.count), row++);
        bool ready = true;
        for (auto [id, need] : book.ingredients) {
            const int missing = need - user.GetNumSameItem(id);
            if (missing <= 0) continue;
            ready = false;
            Line(std::format("  {}  x{}", PlanWeaponName(id), missing), row++);
        }
        if (ready) Line("  All materials collected", row);
    }
}
} // namespace qol

void MenuWeaponBuildUpDraw(int &tex_block) {
    /**
     *
     * Enemy requirement messages for each menu language.
     *
     */
    static char *strtbl[7] = {" ", "Defeat these enemies.", "Tu dois tuer les\nennemis ci-avant.", "T[UNI00f6]te obige Gegner.", "Devi uccidere questi nemici.", "Mata a estos enemigos.", "Defeat these enemies."};

    /**
     *
     * Horizontal repeat count of each build-up board tile column.
     *
     */
    static s8 backboard_x_repeat_drawnum[5] = {1, 7, 1, 7, 1};

    /**
     *
     * Horizontal texture coordinates of the build-up board tiles.
     *
     */
    static s16 backboard_table_x[5] = {150, 176, 204, 238, 266};

    /**
     *
     * Horizontal tile repeats of the monster build-up board.
     *
     */
    static s16 mos_repeat_table_x[5] = {1, 3, 1, 3, 1};

    /**
     *
     * Vertical repeat count of each build-up board tile row.
     *
     */
    static s8 backboard_y_repeat_drawnum[3] = {1, 5, 1};

    /**
     *
     * Vertical texture coordinates of the build-up board tiles.
     *
     */
    static u8 backboard_table_y[3] = {150, 178, 206};

    /**
     *
     * Widths of the build-up board tiles.
     *
     */
    static s8 backboard_table_w[5] = {26, 28, 34, 28, 26};

    if (BuildUpWeaponInfo.mode == 0) {
        return;
    }

    const auto *menu = CMenuItemInfoPt;
    const bool weapon_build_up = BuildUpWeaponInfo.monster_mode == 0 && menu != nullptr &&
                                 menu->mode == MENU_ASK_MODE_EXTEND &&
                                 menu->ask_para.ask_mode == MENU_ITEM_EXTEND_BUILD_UP;
    if (weapon_build_up && menu->step == MENU_BUILD_UP_PLAN && BuildUpWeaponInfo.weapon != nullptr) {
        DrawWeaponPlan(*BuildUpWeaponInfo.weapon);
        return;
    }

    CDC2Mes *mes = MenuDCMsg[6];
    int      top_y = 30;

    if (BuildUpWeaponInfo.monster_mode == 0) {
    } else if (BuildUpWeaponInfo.monster_mode == 1) {
        top_y = 80;
    }

    if (MenuDCMsg[6] == nullptr) {
        return;
    }

    MenuReloadTexture(tex_block, Tex_BuildUpBoard->block);
    mgRect<int>  unused_rect(0x96, 0x82, 0x16, 0x14);
    mgRect<int>  line_left_rect(0x9A, 0x7C, 4, 6);
    mgRect<int>  line_middle_rect(0x9E, 0x7C, 4, 6);
    mgRect<int>  line_right_rect(0xA2, 0x7C, 4, 6);
    mgRect<int>  bar_top_rect(0xA6, 0x76, 6, 4);
    mgRect<int>  bar_middle_rect(0xA6, 0x7A, 6, 4);
    mgRect<int>  bar_bottom_rect(0xA6, 0x7E, 6, 4);
    int          y = top_y;
    int          height = 0;
    mgCDrawPrim *prim = GetMenuPrim();
    SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
    prim->Begin(MG_PRIM_SPRITE);
    prim->Texture(Tex_BuildUpBoard);
    prim->Color(0x80, 0x80, 0x80, 0x80);
    int row = {};
    int col = {};

    for (row = 0; row < 3; row++) {
        for (int n = 0; n < backboard_y_repeat_drawnum[row]; n++) {
            int k = {};
            int x = 20;

            for (col = 0; col < 5; col++) {
                mgRect<int> tile(backboard_table_x[col], backboard_table_y[row],
                                 backboard_table_w[col], 28);

                for (k = 0; k < backboard_x_repeat_drawnum[col]; k++) {
                    PrimQuad(prim, x, y, tile);
                    x += tile.right;
                }
            }

            y += 28;
            height += 28;
        }
    }

    prim->End();
    int center_y = top_y + ((height - 28) >> 1);
    int name_x = 0x3A;
    int name_w = 0xAC;
    int list_x = 0x124;
    int list_y[3] = {0};
    int msg_x = 0x46;
    int list_msg_x = 0x130;

    if (LanguageCode > 0) {
        list_x = 0x11A;
        name_x = 0x32;
        name_w = 0xBE;
        msg_x = 0x3A;
        list_msg_x = 0x122;
    }

    int   num = BuildUpWeaponInfo.select_num;
    int   list_name_x = list_x - 20;
    int   step = (height - 40) / num;
    float center = 0.5f * (num - 1.0f);
    int   i = {};

    for (i = 0; i < BuildUpWeaponInfo.select_num; i++) {
        list_y[i] = center_y - step * (center - i);
    }

    int name_y = {};

    if (num % 2 == 1) {
        name_y = list_y[(num - 1) / 2];
    } else {
        name_y = list_y[0] + (list_y[num - 1] - list_y[0]) / 2.0f;
    }

    int bar_h = step * (num - 1);
    int bar_y = list_y[0] + 14;
    prim->Begin(MG_PRIM_SPRITE);
    prim->Texture(Tex_BuildUpBoard);
    prim->Color(0x80, 0x80, 0x80, 0x80);

    if (BuildUpWeaponInfo.monster_mode == 0 || BuildUpWeaponInfo.monster_mode == 1) {
        const bool change_class = BuildUpWeaponInfo.monster_mode == 1;
        constexpr float title_x = 48.0f;
        const float title_y = static_cast<float>(top_y + 38);
        const mgRect<int> cell(LanguageCode > 0 ? 0xC8 : 0xBE, change_class ? 0x40 : 0x24, 0x6C, 0x1A);
        constexpr std::string_view build[] = {"ビルドアップ", "Build Up", "Transformer", "Hochstufen", "Potenzia", "Mejorar"};
        constexpr std::string_view change[] = {"クラスチェンジ", "Change Class", "Changer catégorie", "Klasse ändern",
                                               "Cambia Classe", "Cambiar Clase"};
        constexpr dc2::text::LetteringStyle style = {
            .typeface = dc2::font::Typeface::Menu, .rim = 0.65f, .shadow_x = 0.65f, .shadow_y = 0.85f,
            .shadow_floor = 1.0f, .fill = 237.0f, .dark = {16.0f, 14.0f, 15.0f},
        };
        std::string_view heading;
        if (ConfigGet().font_sharp && LanguageCode >= LANG_JAPANESE && LanguageCode <= LANG_SPANISH) {
            heading = (change_class ? change : build)[LanguageCode];
        }
        if (dc2::text::HasLetteringGlyphs(style.typeface, heading)) {
            const auto draw = [&](int x, int y, int width, int height, bool fill = false) {
                PrimQuad_f_(prim, {title_x + x, title_y + y, static_cast<float>(width), static_cast<float>(height)},
                            fill ? mgRect_i_{cell.left + 54, cell.top + 22, 1, 1}
                                 : mgRect_i_{cell.left + x, cell.top + y, width, height});
            };
            draw(0, 0, 108, 3);
            draw(0, 22, 108, 4);
            draw(0, 3, 4, 19);
            draw(104, 3, 4, 19);
            draw(4, 3, 100, 19, true);
            constexpr float em = 19.0f;
            const float advance = dc2::text::LetteringAdvance(style.typeface, heading);
            dc2::text::DrawLettering(*prim, style, heading, title_x + 54.0f, title_y + 19.0f,
                                    std::min(em, 98.0f / advance), em, 1.0f, 1.0f,
                                    dc2::text::LetteringAlign::InkCentre);
        } else {
            PrimQuad(prim, title_x, title_y, cell);
        }
    }

    BuildUpWeaponNameBoardDraw(prim, name_x, name_y, name_w);

    for (i = 0; i < BuildUpWeaponInfo.select_num; i++) {
        BuildUpWeaponNameBoardDraw(prim, list_x, list_y[i], name_w);
    }

    prim->End();
    mes->SetMovePosGyou(0, 0x208, 0);
    mes->SetMovePosGyou(1, msg_x, name_y + 5);

    for (int k = 0; k < 3; k++) {
        BuildUpNameXY[k][0] = list_name_x;
        BuildUpNameXY[k][1] = list_y[k] + 5;
        MenuDCMsg[6]->SetMovePosGyou(k + 2, list_msg_x, BuildUpNameXY[k][1]);
    }

    prim->Begin(MG_PRIM_SPRITE);
    prim->Texture(Tex_BuildUpBoard);
    prim->Color(0x80, 0x80, 0x80, 0x80);

    for (i = 0; i < BuildUpWeaponInfo.select_num; i++) {
        int line_y = list_y[i] + 12;
        PrimQuad(prim, 258.0f, line_y, line_left_rect);
        PrimQuad(prim, mgRect<int>(0x106, line_y, list_x - 0x104, 6), line_middle_rect);
        PrimQuad(prim, list_x, line_y, line_right_rect);
    }

    if (0 < BuildUpWeaponInfo.select_num) {
        PrimQuad(prim, 256.0f, bar_y, bar_top_rect);
        PrimQuad(prim, mgRect<int>(0x100, bar_y + 4, 6, bar_h - 4), bar_middle_rect);
        PrimQuad(prim, 256.0f, bar_y + bar_h, bar_bottom_rect);
    }

    int line_y = name_y + 12;
    int line_x = name_x + name_w;
    PrimQuad(prim, line_x, line_y, line_left_rect);
    PrimQuad(prim, mgRect<int>(line_x + 4, line_y, 0x100 - line_x, 6), line_middle_rect);
    PrimQuad(prim, 256.0f, line_y, line_right_rect);
    prim->End();

    if (BuildUpWeaponInfo.monster_mode == 0) {
        CDataWeapon *data = {};
        int          mos_y = {};
        int          mos_name_x = {};
        int          mark_x = {};
        data = BuildUpWeaponInfo.weapon_data[BuildUpWeaponInfo.select_no];
        char *mos_names[3] = {nullptr};
        mos_name_x = 0x11E;
        mark_x = 0x10A;
        mos_y = mgScreenHeight - 180;
        int board_y = mos_y - 30;

        if (LanguageCode > 0) {
            mos_name_x = 0x114;
            mark_x = 0x102;
        }

        int text_x = mos_name_x + 6;

        if (data != nullptr && 0 <= data->buildup_monster[0]) {
            s8 mos_rows[3] = {1, 4, 1};

            if (LanguageCode == 2) {
                mos_rows[1] = 5;
            }

            SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
            prim->Begin(MG_PRIM_SPRITE);
            prim->Texture(Tex_BuildUpBoard);
            prim->Color(0x80, 0x80, 0x80, 0x80);

            for (row = 0; row < 3; row++) {
                for (int n = 0; n < mos_rows[row]; n++) {
                    int k = {};
                    int x = 232;

                    for (col = 0; col < 5; col++) {
                        mgRect<int> tile(backboard_table_x[col], backboard_table_y[row],
                                         backboard_table_w[col], 28);

                        for (k = 0; k < mos_repeat_table_x[col]; k++) {
                            PrimQuad(prim, x, board_y, tile);
                            x += tile.right;
                        }
                    }

                    board_y += 28;
                    height += 28;
                }
            }

            int mark_y = mos_y;

            for (int i = 0; i < 3; i++) {
                mos_names[i] = GetMonsterName(data->buildup_monster[i]);

                if (mos_names[i] != nullptr) {
                    BuildUpWeaponNameBoardDraw(prim, mos_name_x, mark_y, name_w);
                    int mark_u = 0x15A;

                    if (0 < KillMonsterCount(data->buildup_monster[i], 0)) {
                        mark_u = 0x16A;
                    }

                    PrimQuad(prim, mark_x, mark_y + 7, mgRect<int>(mark_u, 0xD0, 16, 16));
                }

                mark_y += 32;
            }

            prim->End();
        }

        MenuReloadTexture(tex_block, mes->texture_block);
        mes->DrawMsg();

        if (mos_names[0] != nullptr) {
            int       text_y = mos_y + 4;
            CMenuFont font;

            for (int i = 0; i < 3; i++) {
                if (mos_names[i] != nullptr) {
                    font.SetStr(mos_names[i]);
                    font.SetPos(text_x, text_y);
                    font.DrawDirect(font.str, font.pos_x, font.pos_y);
                }

                text_y += 32;
            }

            int note_x = 0x100;
            int note_y = mos_y + 100;

            if (LanguageCode == 1) {
                note_x += 0x12;
            } else if (CheckNowEurope()) {
                font.SetStr(strtbl[LanguageCode]);
                int h = {};
                int w = {};
                font.CalcDrawWH(font.str, &w, &h);
                note_x = 0x167 - w / 2;
            }

            font.SetStr(strtbl[LanguageCode]);
            font.SetPos(note_x, note_y);
            font.DrawDirect(font.str, font.pos_x, font.pos_y);
        }
    }

    if (BuildUpWeaponInfo.monster_mode == 1) {
        MenuReloadTexture(tex_block, mes->texture_block);
        mes->DrawMsg();
    }
    if (weapon_build_up && menu->step == MENU_BUILD_UP_SELECT) {
        gfx::UiAnchorScope anchor(gfx::UiAnchor{});
        PlanButton(plan_layout::open_button, "Plan Route  " + options::ButtonName("square", ConfigGet()));
    }
}

void MenuWeaponStatusInfoFormSet(CGameDataUsed *item, CDataWeapon *data) {
    int i = {};

    if (CMenuItemInfoPt->view_form[2] == nullptr) {
        return;
    }

    for (i = 0; i < 10; i++) {
        BuildUpFormInfoIndex[i]->rgba[0] = 0x80;
        BuildUpFormInfoIndex[i]->rgba[1] = 0x80;
        BuildUpFormInfoIndex[i]->rgba[2] = 0x80;
    }

    /**
     *
     * Counter of the weapon build-up status warning.
     *
     */
    static s8 count = 0;

    count++;
    bool blink = false;

    if (count > PAL_TIMING(25, 30)) {
        blink = true;
    }

    if (count > PAL_TIMING(50, 60)) {
        count = 0;
    }

    if (data != nullptr) {
        WEAPON_USED *weapon = &item->data.weapon;

        const auto required = dc2::weapon_build_up::StatRequirements(
            *data, BuildUpWeaponInfo.weapon_no[BuildUpWeaponInfo.select_no]);
        if (weapon->status[WEAPON_STAT_ATTACK] < required[0]) {
            if (blink) {
                BuildUpFormInfoIndex[0]->rgba[0] = 0xC0;
                BuildUpFormInfoIndex[0]->rgba[1] = 0x40;
                BuildUpFormInfoIndex[0]->rgba[2] = 0x40;
            }
        }

        for (i = 0; i < 8; i++) {
            if (weapon->attribute[i] < required[i + 1]) {
                if (blink) {
                    BuildUpFormInfoIndex[i + 2]->rgba[0] = 0xC0;
                    BuildUpFormInfoIndex[i + 2]->rgba[1] = 0x40;
                    BuildUpFormInfoIndex[i + 2]->rgba[2] = 0x40;
                }
            }
        }
    }
}

int inventory_browser::PanelCount(int panel) {
    switch (panel) {
        case ITEM_MENU_PANEL_BAG: return MenuItemBoardTotalNum;
        case ITEM_MENU_PANEL_ACTIVE_ITEMS: return 3;
        case ITEM_MENU_PANEL_EQUIPMENT: return 2;
        case ITEM_MENU_PANEL_RIDEPOD_PARTS: return RidepodRowCount;
        case ITEM_MENU_PANEL_WEAPON_STATS: return 10;
        case ITEM_MENU_PANEL_FISHING_ROD_STATS: return 5;
        default: return 1;
    }
}

void CMenuItemInfo::CheckLoadItemNo() {
    if (view_mode == MENU_ITEM_VIEW_MAX) {
        SetMenuLoadItemNo(USER_CHARA_MAX);
    } else if (view_mode == MENU_ITEM_VIEW_MONICA) {
        SetMenuLoadItemNo(USER_CHARA_MONICA);
    } else if (view_mode == MENU_ITEM_VIEW_ROBO) {
        load_item_no = USER_CHARA_ROBO;

        if (MenuLoadInfo.request_phase < 0) {
            MenuLoadInfo.load_phase = 0;
        } else {
            MenuLoadInfo.load_phase = MenuLoadInfo.request_phase;
        }

        SetMenuLoadItemNo(load_item_no);
    }
}

int CMenuItemInfo::ModelReadStart(int mode, int check_item, int restart_read) {
    int result = 0;
    MenuCharaLoadStack.stReset();
    mgCMemory *load_stack = &MenuCharaLoadStack;
    load_stack->Align64();

    if (check_item) {
        CheckLoadItemNo();
    }

    MenuWeaponEnvSetListNo = -1;
    MonicaRotationFlag = false;
    MenuWeaponEnvSetChara = nullptr;
    MenuRepairMan->Clear();
    SetBuildUpInfoChara(nullptr, 0.0f);

    if (GetActiveCharaNo() == USER_CHARA_ROBO && mode != MENU_ITEM_VIEW_ROBO) {
        equip_flag[0] = 1;
    }

    int i = {};

    switch (mode) {
        case MENU_ITEM_VIEW_MAX:
        case MENU_ITEM_VIEW_MONICA: {
            int chara_no = sub_view;

            if (mode == MENU_ITEM_VIEW_MAX) {
                chara_no = 0;
            }

            if (mode == MENU_ITEM_VIEW_MONICA) {
                chara_no = 1;
            }

            if (MenuActionChara[0] != nullptr && MenuLoadInfo.request_phase == 4) {
                MonicaRotationFlag = true;
                MenuActionChara[0]->GetRotation(MonicaRotationData);
            }

            MenuItemCharaDataLoad(load_stack, chara_no, MenuCharaBuild2, restart_read);
            break;
        }
        case MENU_ITEM_VIEW_WEAPON:
        case MENU_ITEM_VIEW_FISHING_ROD: {
            mgCMemory stack;
            int       rest = MenuItemMemory.stGetRest();
            stack.stSetBorrowedBuffer(MenuItemMemory, std::span(MenuItemMemory.stGetTop(), static_cast<std::size_t>(rest)));
            MenuMemoryAdjust(&stack, &MenuCharaLoadStack, MenuActionCharaBuffer, 0);
            // The weapon and the load stack overlap the character partitions this view leaves unused.
            if (!MenuActionCharaBuffer[0].stShareBuffer(stack, std::span(stack.stGetTop(), std::size_t{0x5A00}))) {
                std::abort();
            }
            stack.Alloc(0x5000);
            rest = stack.stGetRest();
            if (!load_stack->stShareBuffer(stack, std::span(stack.stGetTop(), static_cast<std::size_t>(rest)))) {
                std::abort();
            }
            result = MenuItemChrLoad(load_stack, view_chara, 1, MenuCharaBuild2[0], restart_read);

            if (result > 0) {
                for (i = 1; i < 6; i++) {
                    InitMenuBGReadInfo2(MenuCharaBuild2[i]);
                }
            }

            for (int j = 0; j < 6; j++) {
                MenuActionChara[j]->Initialize(nullptr);
            }

            break;
        }
        case MENU_ITEM_VIEW_ROBO:
            if (MenuLoadInfo.load_all == true) {
                for (int j = 0; j < 7; j++) {
                    if (MenuActionChara[j] != nullptr) {
                        MenuActionChara[j]->Initialize(nullptr);
                    }
                }
            }

            MenuItemRoboDataLoad(load_stack, MenuCharaBuild2, restart_read);
            break;
        case MENU_ITEM_VIEW_MONSTER:
            MenuCharaBuild2[1]->reading = 0;
            MenuCharaBuild2[2]->reading = 0;
            MenuCharaBuild2[3]->reading = 0;
            MenuCharaBuild2[4]->reading = 0;
            MenuMonsterLoadBG(load_stack, MenuCharaBuild2, mos_id, restart_read);
            break;
    }

    int model_tex_block = tex_block[5];
    chara_poly_form[0]->draw_flag = false;
    chara_poly_form[0]->SetActionCharaPtr(nullptr, -1, model_tex_block);
    chara_poly_form[0]->counter = -17;
    chara_poly_form[1]->draw_flag = false;
    chara_poly_form[1]->SetActionCharaPtr(nullptr, -1, model_tex_block);
    chara_poly_form[1]->counter = -17;
    CMenuPosDataForm *fill = fill_form;
    fill->rgba[0] = 0x80;
    fill->rgba[1] = 0x80;
    fill->rgba[2] = 0x80;
    fill->rgba[3] = 0x80;

    for (i = 0; i < 4; i++) {
        fill->SetRGBACalcParam(i, 0, 0x80);
    }

    if (this->mode != MENU_ASK_MODE_OPEN) {
        ExeScript("ITEMCHRFADEIN");
    }

    if (mode == MENU_ITEM_VIEW_WEAPON || mode == MENU_ITEM_VIEW_FISHING_ROD) {
        chara_poly_form[1]->draw_flag = true;
    }

    return result;
}

void CMenuItemInfo::WeaponBuildCheck(CActionChara *chara, int chara_no, int tex_block) {
    mgCFrame *frame = chara->CObjectFrame::frame;
    ActiveMenuWeaponCharaRange = 4.2f;
    MenuWeaponBasePos[0] = -16.0f;
    MenuWeaponBasePos[1] = 7.5f;
    MenuWeaponBasePos[2] = -10.0f;
    MenuWeaponBasePos[3] = 1.0f;

    if (view_weapon != nullptr && view_weapon->used_type == USED_ITEM_TYPE_ROBO_PART) {
        MenuWeaponBasePos[2] = -10.0f;
        ActiveMenuWeaponCharaRange = 6.2f;
        MenuWeaponBasePos[3] = 1.0f;
        MenuWeaponBasePos[0] = -16.7f;
        MenuWeaponBasePos[1] = 7.1f;
    }

    if (view_weapon->IsFishingRod()) {
        MenuWeaponBasePos[0] = -16.0f;
        MenuWeaponBasePos[1] = 3.0f;
        MenuWeaponBasePos[2] = -10.0f;
        MenuWeaponBasePos[3] = 1.0f;
    }

    float scale = MenuAdjustPolygonScale(frame, ActiveMenuWeaponCharaRange);
    chara->SetPosition(MenuWeaponBasePos);
    chara->SetScale(scale, scale, scale);
    if (!chara->Copy(*SpectolFrame, MenuActionCharaBuffer)) {
        return;
    }
    chara_poly_form[1]->SetActionCharaPtr(SpectolFrame, tex_block, -1);
    mgCFrame     *spectol_frame = SpectolFrame->CObjectFrame::frame;
    mgCFrameAttr *attr = spectol_frame != nullptr ? spectol_frame->attr : nullptr;
    if (attr != nullptr) {
        attr->alpha_blend = MG_ALPHA_MACRO_BLEND;
        attr->obj_alpha = 1.0f;
        spectol_frame->SetAttrParam(*attr, 1, MG_FRAME_ATTR_OBJ_ALPHA | MG_FRAME_ATTR_ALPHA_BLEND);
    }
    ActiveMenuWeaponCharaRange *= 1.2f;
    CActionChara *build_chara = nullptr;

    if (0 < view_weapon->IsBuildUp(nullptr, nullptr, nullptr)) {
        build_chara = chara;
    }

    SetBuildUpInfoChara((CCharacter2 *) build_chara, ActiveMenuWeaponCharaRange);
}

int CMenuItemInfo::ModelReadEndCheck() {
    /**
     *
     * Preview-form animation counter for each view page.
     *
     */
    static s8 cnttbl[6] = {-10, -10, -10, -7, -7, -7};

    /**
     *
     * Ridepod preview position for each core height offset.
     *
     */
    static float robo_stand_pos[11][3] = {
        {-44.0f, -20.0f, -180.0f},
        {-44.0f, -20.0f, -180.0f},
        {-44.0f, -22.0f, -180.0f},
        {-44.0f, -29.0f, -180.0f},
        {-44.0f, -24.0f, -180.0f},
        {-44.0f, -21.0f, -180.0f},
        {-44.0f, -21.0f, -180.0f},
        {-44.0f, -21.0f, -180.0f},
        {-44.0f, -26.0f, -180.0f},
        {-44.0f, -26.0f, -180.0f},
        {-44.0f, -20.0f, -180.0f}
    };

    int loaded = MenuLoadFileCheck(MenuCharaBuild2);
    int result = 0;

    if (loaded && ReadBGSync() == 0) {
        int chara_tex_block = MenuArg.chara_tex_block;
        int load_tex_block = tex_block[1];

        switch (view_mode) {
            case MENU_ITEM_VIEW_MAX:
            case MENU_ITEM_VIEW_MONICA:
                MenuItemCharaDataLoadEndCheck(MenuCharaBuild2, &MenuCharaLoadStack, MenuActionChara, view_mode,
                                              load_tex_block, chara_tex_block);
                break;
            case MENU_ITEM_VIEW_WEAPON:
            case MENU_ITEM_VIEW_FISHING_ROD:
                MenuItemChrLoadEndCheck(MenuCharaBuild2[0], MenuActionChara[0], MenuActionCharaBuffer, load_tex_block);

                for (int i = 0; i < 6; i++) {
                    if (MenuCharaBuild2[i]->chara != nullptr) {
                        MenuCharaBuild2[i]->chara->ResetParent();
                    }
                }

                break;
            case MENU_ITEM_VIEW_ROBO:
                MenuItemRoboDataLoadEndCheck(MenuCharaBuild2, &MenuCharaLoadStack, MenuActionChara, load_tex_block,
                                             chara_tex_block);
                break;
            case MENU_ITEM_VIEW_MONSTER:
                MenuMonsterLoadBGCheck(MenuCharaBuild2, MenuActionChara, load_tex_block, chara_tex_block);

                if (MenuCharaBuild2[0]->reading == 0) {
                    MenuCharaBuild2[1]->reading = 0;
                    MenuCharaBuild2[2]->reading = 0;
                    MenuCharaBuild2[3]->reading = 0;
                    MenuCharaBuild2[4]->reading = 0;
                    MenuCharaBuild2[5]->reading = 0;
                }

                break;
        }

        MenuCommonInfo->key_enable = true;
        int           ready = MenuLoadFileCheck(MenuCharaBuild2);
        CActionChara *chara = MenuCharaBuild2[0]->chara;

        if (ready) {
            chara_poly_form[0]->counter = cnttbl[view_mode];
        } else {
            chara_poly_form[0]->counter = 13;
            chara->SetScale(1.0f, 1.0f, 1.0f);

            switch (view_mode) {
                case MENU_ITEM_VIEW_MAX:
                case MENU_ITEM_VIEW_MONICA:
                    chara->UpdatePosition();

                    if (chara->dynamic_anime_num > 0) {
                        for (int i = 0; i < chara->dynamic_anime_num; i++) {
                            chara->dynamic_anime[i].ResetPosition();
                        }
                    }

                    chara->SetRotation(0.0f, 0.0f, 0.0f);

                    if (MonicaRotationFlag) {
                        chara->SetRotation(MonicaRotationData);
                    }

                    break;
                case MENU_ITEM_VIEW_WEAPON:
                case MENU_ITEM_VIEW_FISHING_ROD:
                    WeaponBuildCheck(chara, view_chara, load_tex_block);
                    break;
                case MENU_ITEM_VIEW_ROBO: {
                    chara->SetPosition(-44.0f, -20.0f, -180.0f);
                    CDataRoboPart *leg_info = GetRoboPartInfoData(GetUserDataMan()->robo_data.parts[ROBO_PART_LEG].item_no);
                    int            offset_no = 0;

                    if (leg_info != nullptr) {
                        offset_no = leg_info->GetOffsetNo();
                    }

                    chara->SetPosition(robo_stand_pos[offset_no][0], robo_stand_pos[offset_no][1],
                                       robo_stand_pos[offset_no][2]);
                    MenuRoboPartsLightOff(MenuActionChara[2]->CObjectFrame::frame);
                    break;
                }
                case MENU_ITEM_VIEW_MONSTER:
                    chara->SetPosition(-34.0f, -18.0f, -120.0f);
                    break;
            }

            chara->Step();
            result = 1;
            chara_poly_form[0]->draw_flag = true;
            chara_poly_form[0]->SetActionCharaPtr(chara, load_tex_block, tex_block[5]);
            MenuWeaponEnvSetChara = nullptr;
            MenuWeaponEnvSetListNo = -1;

            if (view_mode == MENU_ITEM_VIEW_MONICA) {
                MenuWeaponEnvSetChara = MenuActionChara[0];
                MenuWeaponEnvSetListNo = MenuLoadItemNo[0];
            }

            if (view_mode == MENU_ITEM_VIEW_WEAPON) {
                MenuWeaponEnvSetChara = MenuActionChara[0];

                if (view_weapon != nullptr) {
                    MenuWeaponEnvSetListNo = view_weapon->item_no;
                }
            }

            MenuTimeStepEnvFunc(MenuMainScene, MenuWeaponEnvSetChara, MenuWeaponEnvSetListNo);
        }

        MenuCharaLoadStack.stReset();
        ExeScript("ITEMCHRFADEIN");
    }

    if (mode != MENU_ASK_MODE_CLOSE) {
        if (chara_poly_form[0]->draw_flag == true && chara_poly_form[0]->counter >= 14) {
            ExeScript("ITEMCHRFADEOUT");
        }
    }

    return result;
}

void CMenuItemInfo::SearchEffectDisplayPosition(int *position, CGameDataUsed *item) {
    if (!item) {
        effect_pos = false;
        return;
    }
    const int place = GetSameAdrressUserData(item, 0);
    if (place >= 0) {
        if (menu_debug_flag) picker::Position(position, place, picker::Anchor::Effect);
        else if (!inventory_browser::RowPosition(position, place, true)) effect_pos = false;
        return;
    }
    const bool robot = view_mode == MENU_ITEM_VIEW_ROBO;
    if (robot || view_mode == MENU_ITEM_VIEW_MAX || view_mode == MENU_ITEM_VIEW_MONICA) {
        for (int i = 0; i < (robot ? RidepodRowCount : 2); ++i) {
            if (EquipmentPlace(robot ? USER_CHARA_ROBO : sub_view, MENU_MOVE_LIST_EQUIP,
                               robot ? RidepodRows[i] : i) != item) continue;
            const auto icon = inventory_browser::SlotIcon(robot ? ITEM_MENU_PANEL_RIDEPOD_PARTS : ITEM_MENU_PANEL_EQUIPMENT, i);
            position[0] = icon.x + icon.w / 2;
            position[1] = icon.y + icon.h / 2;
            return;
        }
    }
    effect_pos = false;
}

void CMenuItemInfo::SetItemEffect() {
    /**
     *
     * Colour, pulse count and duration of the cure and power-up palette effects.
     *
     */
    static int effparamtbl[2][5] = {
        {96,  180, 255, 1, 45},
        {250, 220, 64,  1, 45}
    };

    CCharacter2 *field_chara = MenuMainScene->GetCharacter(0);
    int          item_no = MenuUsedItemNo;
    int          target_type = MenuUsedTarget.type;
    int          chara_effect = false;
    int          weapon_effect = false;
    int          repair_effect = false;
    int          level_effect = false;
    u8           always = item_no == ITEM_ID_DOUBLE_PUDDING || item_no == ITEM_ID_RESURRECTION_POWDER || item_no == ITEM_ID_BOILED_FISH || item_no == ITEM_ID_MELLOW_BANANA;

    if (((view_mode == MENU_ITEM_VIEW_MAX || view_mode == MENU_ITEM_VIEW_MONICA) && target_type == ITEM_USE_TARGET_CHARA &&
         MenuUsedTarget.target.data == MenuUserParam.chara[sub_view]) ||
        always) {
        chara_effect = true;
    }

    if ((view_mode == MENU_ITEM_VIEW_MONSTER && target_type == ITEM_USE_TARGET_MONSTER) || always) {
        chara_effect = true;
    }

    if (view_mode == MENU_ITEM_VIEW_WEAPON && target_type == ITEM_USE_TARGET_ITEM && static_cast<CGameDataUsed *>(MenuUsedTarget.target.data) == view_weapon) {
        weapon_effect = true;
    }

    if (target_type == ITEM_USE_TARGET_ITEM) {
        CGameDataUsed *target = static_cast<CGameDataUsed *>(MenuUsedTarget.target.data);

        if (target != nullptr && (target->used_type == USED_ITEM_TYPE_WEAPON || target->used_type == USED_ITEM_TYPE_ROBO_PART)) {
            repair_effect = true;
        }
    }

    if (target_type == ITEM_USE_TARGET_ITEM && static_cast<CGameDataUsed *>(MenuUsedTarget.target.data) != nullptr && item_no == ITEM_ID_LEVEL_UP_POWDER) {
        level_effect = true;
    }

    if (GetMenuLoopType() == MENU_LOOP_TOWN) {
        chara_effect = false;
    }

    u32 use_type = MenuUsedItemType;

    if ((use_type & ITEM_USE_FLAG_RESTORE_HP) || (use_type & ITEM_USE_FLAG_CURE_STOP) || (use_type & ITEM_USE_FLAG_CURE_POISON) || (use_type & ITEM_USE_FLAG_CURE_CURSE) ||
        (use_type & ITEM_USE_FLAG_CURE_SLOW) || (use_type & ITEM_USE_FLAG_CURE_STONE) || (use_type & ITEM_USE_FLAG_ADD_POWER) || (use_type & ITEM_USE_FLAG_CURE_DRY)) {
        if (chara_effect == true) {
            float position[4];
            MenuActionChara[0]->GetPosition(position);
            field_chara->SetPosition(position);
            FxScriptManPauseFlag = true;
            MenuActionChara[0]->effect_man = FxScriptMan;
            // Plays the ordinary recovery effect.
            FxScriptMan->CreateEffSpt("\x92\xCA\x8F\xED\x89\xF1\x95\x9C", 0, 0);
            FxScriptMan->SetScriptTargetId(0, -1, -1);
            int param_no = 0;

            if (MenuUsedItemType & ITEM_USE_FLAG_ADD_POWER) {
                param_no = 1;
            }

            int *param = effparamtbl[param_no];
            MenuActionChara[0]->pallet[0].SetAnim(param[0], param[1], param[2], param[3], param[4], 0);
            FxScriptMan->SetValue(0, param_no, 0, -1);
        }
    }

    if (MenuUsedItemType & ITEM_USE_FLAG_REPAIR) {
        repair_running = false;
        effect_pos = false;

        if (weapon_effect) {
            mode = MENU_ASK_MODE_EXTEND;
            step = 0;
            ask_para.ask_mode = MENU_ITEM_EXTEND_REPAIR;
            repair_running = true;
        }

        if (repair_effect) {
            mode = MENU_ASK_MODE_EXTEND;
            step = 0;
            ask_para.ask_mode = MENU_ITEM_EXTEND_REPAIR;
            effect_pos = true;
            MenuRepairTargetWeaponPos[0] = -100;
            MenuRepairTargetWeaponPos[1] = -100;
            SearchEffectDisplayPosition(MenuRepairTargetWeaponPos, static_cast<CGameDataUsed *>(MenuUsedTarget.target.data));
        }

        if (repair_running && MenuCommonInfo->cursor_form != nullptr) {
            MenuCommonInfo->cursor_form->draw_flag = false;
        }
    }

    if (level_effect) {
        MenuRepairTargetWeaponPos[0] = -100;
        MenuRepairTargetWeaponPos[1] = -100;
        SearchEffectDisplayPosition(MenuRepairTargetWeaponPos, static_cast<CGameDataUsed *>(MenuUsedTarget.target.data));
        int who = static_cast<CGameDataUsed *>(MenuUsedTarget.target.data)->IsWhoEquip();
        MenuLevelUpMan.Generate(who, MenuRepairTargetWeaponPos[0], MenuRepairTargetWeaponPos[1]);

        if (weapon_effect) {
            MenuLevelUpMan.spark_tex = mgTexManager.GetTexture("menueff0", -1);
            MenuLevelUpMan.Generate(who, MenuActionChara[0]);
        }
    }
}

int CMenuItemInfo::LRCheck(int key) {
    if (mode != MENU_ASK_MODE_NONE) {
        return 0;
    }

    if (viewing_weapon) {
        return 0;
    }

    int dir = 0;

    if ((key & MENU_SELECT_KEY_L1) || (key & MENU_SELECT_KEY_L2)) {
        dir--;
    } else if ((key & MENU_SELECT_KEY_R1) || (key & MENU_SELECT_KEY_R2)) {
        dir++;
    }

    if (dir == 0) {
        return 0;
    }

    switch (key) {
        case MENU_SELECT_KEY_L1:
        case MENU_SELECT_KEY_R1:
        case MENU_SELECT_KEY_L2:
        case MENU_SELECT_KEY_R2: {
            int        page_view[8];
            int        page_chara[8];
            int        page_arg_no[8];
            mgCMemory *item_memory = &MenuItemMemory;
            mgCMemory *load_stack = &MenuCharaLoadStack;
            int        page_num = 0;
            int        active = GetActiveCharaNo();
            int        party = MenuUserDataManPtr->GetNowPartyMember();

            if (party & (1 << USER_CHARA_MAX)) {
                page_view[page_num] = MENU_ITEM_VIEW_MAX;
                page_arg_no[page_num] = ITEM_MENU_PANEL_CHARA;
                page_num++;
                page_chara[0] = USER_CHARA_MAX;
            }

            if (party & (1 << USER_CHARA_MONICA)) {
                if (active != USER_CHARA_MONSTER) {
                    page_view[page_num] = MENU_ITEM_VIEW_MONICA;
                    page_arg_no[page_num] = ITEM_MENU_PANEL_CHARA;
                    page_chara[page_num] = USER_CHARA_MONICA;
                    page_num++;
                }
            }

            if (party & (1 << USER_CHARA_ROBO)) {
                page_view[page_num] = MENU_ITEM_VIEW_ROBO;
                page_chara[page_num] = USER_CHARA_ROBO;
                page_arg_no[page_num] = ITEM_MENU_PANEL_RIDEPOD;
                page_num++;
            }

            if (party & (1 << USER_CHARA_MONSTER)) {
                if (active == USER_CHARA_MONSTER) {
                    page_view[page_num] = MENU_ITEM_VIEW_MONSTER;
                    page_chara[page_num] = USER_CHARA_MONSTER;
                    page_arg_no[page_num] = ITEM_MENU_PANEL_MONSTER;
                    page_num++;
                }
            }

            int page = -1;

            for (int i = 0; i < page_num; i++) {
                if (view_mode == page_view[i]) {
                    page = i;
                }
            }

            page += dir;

            if (page < 0) {
                page = page_num - 1;
            }

            if (page_num <= page) {
                page = 0;
            }

            int next_view = page_view[page];
            int next_chara = page_chara[page];
            int next_arg_no = page_arg_no[page];

            if (view_mode != next_view) {
                int held_type = ConvertUsedItemType(GetItemDataType(MenuCommonInfo->have_item.item_no));

                if ((view_mode == MENU_ITEM_VIEW_MAX || view_mode == MENU_ITEM_VIEW_MONICA) &&
                    (held_type == USED_ITEM_TYPE_WEAPON || held_type == USED_ITEM_TYPE_COSTUME)) {
                } else if (view_mode != MENU_ITEM_VIEW_ROBO || held_type != USED_ITEM_TYPE_ROBO_PART) {
                    MenuMemoryAdjust(item_memory, load_stack, MenuActionCharaBuffer, next_chara);
                    MenuLoadInfo.load_all = true;
                    MenuLoadInfo.request_phase = -1;
                    MenuLoadInfo.load_phase = 0;
                    view_mode = next_view;

                    if (view_mode == MENU_ITEM_VIEW_MAX || view_mode == MENU_ITEM_VIEW_MONICA) {
                        sub_view = next_chara;
                    }

                    int load_chara = view_mode;

                    if (load_chara != MENU_ITEM_VIEW_MONSTER) {
                        if (load_chara == MENU_ITEM_VIEW_ROBO) {
                            load_chara = USER_CHARA_ROBO;
                        }

                        CheckLoadInfo(load_chara);
                    }

                    if (view_mode == MENU_ITEM_VIEW_ROBO) {
                        MenuLoadInfo.request_phase = -1;
                        MenuLoadInfo.load_phase = 0;
                        MenuActionChara[5]->Initialize(nullptr);
                    }

                    key_arg_no = next_arg_no;
                    ModelReadStart(view_mode, 1, 1);
                    MenuSePlay(SYSTEM_SE_DECIDE);
                }
            }

            break;
        }
    }

    return 0;
}

void MenuItemInfoCursorSet(int mode) {
    MENU_ITEM_CURSOR_INFO *info = &MenuItemCursorInfo;
    info->enable = false;
    info->arrow[0] = false;
    info->arrow[1] = false;
    info->arrow[2] = false;
    info->arrow[3] = false;
    info->arrow[4] = false;
    info->chara_mark = false;

    if (mode == MENU_ASK_MODE_ITEM_COMMAND) {
        info->enable = true;
        const int msg_item = (inventory_browser::CommandsActive(*CMenuItemInfoPt)
            ? CMenuItemInfoPt->ask_para.cmd_msg[inventory_browser::CommandIndex(*CMenuItemInfoPt)]
            : MenuDCMsg[5]->GetMsgItemNo(MenuDCMsg[5]->GetMsgCursor())) - ITEM_MENU_COMMAND_MSG_BASE;

        switch (msg_item) {
            case ITEM_MENU_COMMAND_USE_ON_MAX:
            case ITEM_MENU_COMMAND_USE_ON_MONICA:
            case ITEM_MENU_COMMAND_USE_ON_RIDEPOD:
            case ITEM_MENU_COMMAND_USE_ON_MONSTER:
                if (CMenuItemInfoPt->view_mode == SameviewmodeTable_8406[msg_item - ITEM_MENU_COMMAND_USE_ON_MAX]) {
                    info->chara_mark = true;

                    if (SameviewmodeTable_8406[msg_item - ITEM_MENU_COMMAND_USE_ON_MAX] == 0 && CMenuItemInfoPt->sub_view != msg_item - ITEM_MENU_COMMAND_USE_ON_MAX) {
                        info->chara_mark = false;
                    }
                }

                break;
            case ITEM_MENU_COMMAND_USE_ON_PRIMARY_WEAPON:
            case ITEM_MENU_COMMAND_USE_ON_SECONDARY_WEAPON:
                info->arrow[msg_item - 16] = true;
                break;
            case ITEM_MENU_COMMAND_REPAIR_RIDEPOD:
            case ITEM_MENU_COMMAND_RECHARGE_RIDEPOD:
                if (CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_ROBO) {
                    info->arrow[msg_item - 18] = true;
                }

                break;
        }
    }
}

void MenuCharaStatusDraw(int &tex_block) {
    /**
     *
     * Character-status masks controlling the displayed icons.
     *
     */
    static u32 status_table[7] = {CHARA_STATUS_POISON, CHARA_STATUS_SLOW, CHARA_STATUS_CURSE, CHARA_STATUS_STOP, CHARA_STATUS_POWER, CHARA_STATUS_STONE, CHARA_STATUS_DRY};

    /**
     *
     * Texture coordinates of the character-status icons.
     *
     */
    static s8 xytable[7][2] = {
        {0,  0 },
        {24, 24},
        {48, 0 },
        {0,  24},
        {24, 0 },
        {48, 24},
        {72, 0 }
    };

    /**
     *
     * Texture coordinates of the weapon special-ability icons.
     *
     */
    static s8 xytable_wep[12][2] = {
        {0,   48},
        {20,  48},
        {40,  48},
        {60,  48},
        {80,  48},
        {100, 48},
        {0,   68},
        {20,  68},
        {40,  68},
        {60,  68},
        {80,  68},
        {100, 68}
    };

    /**
     *
     * Weapon special-ability masks controlling the displayed icons.
     *
     */
    static u32 draw_tbl[12] = {MENU_WEAPON_ABILITY_RICH, MENU_WEAPON_ABILITY_POOR, MENU_WEAPON_ABILITY_POISON, MENU_WEAPON_ABILITY_STOP, MENU_WEAPON_ABILITY_STEAL, MENU_WEAPON_ABILITY_BREAK_EASY, MENU_WEAPON_ABILITY_BREAK_HARD, MENU_WEAPON_ABILITY_DRAIN, MENU_WEAPON_ABILITY_HEAL, MENU_WEAPON_ABILITY_DARK, MENU_WEAPON_ABILITY_CRITICAL, MENU_WEAPON_ABILITY_ABS2};


    if (MenuStatusTex == nullptr) {
        return;
    }

    if (MenuStatusMode == 0) {
        if (CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_MAX || CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_MONICA) {
            CMenuPosDataForm *form = {};
            int               status = MenuUserDataManPtr->GetCharaStatusAttirbute(CMenuItemInfoPt->sub_view);
            form = CMenuItemInfoPt->view_form[CMenuItemInfoPt->sub_view];

            if (status != 0 && form != nullptr) {
                MenuReloadTexture(tex_block, MenuStatusTex->block);
                const auto offset = menuworld::ItemFormOffset(*form);
                float x = 16.0f + form->x + offset.x;
                float y = form->y - 200.0f + offset.y;

                for (int i = 0; i < 7; i++) {
                    if (status & status_table[i]) {
                        mgRect<int> rect;
                        rect.Set(xytable[i][0], xytable[i][1], 24, 24);
                        PrimQuad(MenuStatusTex, x, y, rect, form->rgba[3], 0x80, 0x80, 0x80);
                        x += 24.0f;
                    }
                }
            }
        }

        if (CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_WEAPON) {
            u32 special = 0;

            if (CMenuItemInfoPt->view_weapon != nullptr &&
                CMenuItemInfoPt->view_weapon->used_type == USED_ITEM_TYPE_WEAPON) {
                special = CMenuItemInfoPt->view_weapon->data.weapon.special;
            }

            CMenuPosDataForm *form = CMenuItemInfoPt->view_form[2];

            if (special != 0 && form != nullptr) {
                MenuReloadTexture(tex_block, MenuStatusTex->block);
                const auto offset = menuworld::ItemFormOffset(*form);
                float x = 26.0f + form->x + offset.x;
                float y = form->y - 42.0f + offset.y;

                for (int i = 0; i < 12; i++) {
                    if (special & draw_tbl[i]) {
                        mgRect<int> rect;
                        rect.Set(xytable_wep[i][0], xytable_wep[i][1], 21, 21);
                        PrimQuad(MenuStatusTex, x, y, rect, form->rgba[3], 0x80, 0x80, 0x80);
                        x += 24.0f;
                    }
                }
            }
        }
    }
}

void MenuItemInfoCursorDraw(int &tex_block) {
    if (MenuItemCursorInfo.enable == false) {
        return;
    }

    mgCTexture *texture = Tex_BuildUpBoard;

    if (texture == nullptr) {
        return;
    }

    float wave = sinf(PAL_TIMING(0.12566371f, 0.10471976f) * MenuItemCursorInfo.counter);
    MenuReloadTexture(tex_block, texture->block);
    mgRect<int> up_rect;
    mgRect<int> down_rect;
    mgRect<int> left_rect;
    mgRect<int> put_rect;
    up_rect.Set(0x18C, 0xCA, 0x16, 0x1E);
    down_rect.Set(0x18C, 0xE5, 0x16, -0x1D);
    left_rect.Set(0x1A2, 0xC8, -0x16, 0x1E);
    put_rect.Set(0, 0, 0x1F, 0x29);
    mgCDrawPrim *prim = GetMenuPrim();
    SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
    prim->Bilinear(1);
    prim->Begin(MG_PRIM_SPRITE);
    prim->Texture(texture);
    prim->Color(0x80, 0x80, 0x80, 0x80);
    s16 view_mode = CMenuItemInfoPt->view_mode;

    const auto offset = dc2::ui::MenuOffset("equipment", "panel");
    if (view_mode == MENU_ITEM_VIEW_MAX || view_mode == MENU_ITEM_VIEW_MONICA) {
        int   i = {};
        float bob_x = 7.5f * wave;
        float bob_y = 10.0f * wave;
        int   x = 0x36 + offset.x;
        put_rect.top = static_cast<int>(91.0f - bob_y) + offset.y;

        for (i = 0; i < 3; i++) {
            if (MenuItemCursorInfo.arrow[i] != 0) {
                put_rect.left = static_cast<int>(x + bob_x);
                PrimQuad(prim, put_rect, down_rect);
            }

            x += 0x2A;
        }

        put_rect.top = static_cast<int>(294.0f - bob_y) + offset.y;

        if (MenuItemCursorInfo.arrow[3] != 0) {
            put_rect.left = static_cast<int>(46.0f + bob_x) + offset.x;
            PrimQuad(prim, put_rect, up_rect);
        }

        if (MenuItemCursorInfo.arrow[4] != 0) {
            put_rect.left = static_cast<int>(180.0f - bob_x) + offset.x;
            PrimQuad(prim, put_rect, left_rect);
        }
    }

    if (CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_ROBO) {
        float bob_x = 7.5f * wave;
        float bob_y = 10.0f * wave;
        put_rect.top = static_cast<int>(310.0f - bob_y) + offset.y;

        if (MenuItemCursorInfo.arrow[3] != 0) {
            put_rect.left = static_cast<int>(166.0f - bob_x) + offset.x;
            PrimQuad(prim, put_rect, left_rect);
        }

        put_rect.top -= 0x30;

        if (MenuItemCursorInfo.arrow[4] != 0) {
            put_rect.left = static_cast<int>(166.0f + bob_x - 120.0f) + offset.x;
            PrimQuad(prim, put_rect, up_rect);
        }
    }

    prim->End();
    prim->Begin(MG_PRIM_TRIANGLE_FAN);
    prim->Texture(texture);
    prim->Color(0x80, 0x80, 0x80, 0x80);

    if (MenuItemCursorInfo.chara_mark == true) {
        float bob_x = 10.0f * wave;
        float bob_y = 7.0f * wave;
        int   view = CMenuItemInfoPt->view_mode;

        if (view == MENU_ITEM_VIEW_MAX || view == MENU_ITEM_VIEW_MONICA) {
            put_rect.left = static_cast<int>(70.0f - bob_x);
            put_rect.top = static_cast<int>(190.0f + bob_y);
        } else if (view == MENU_ITEM_VIEW_WEAPON || view == MENU_ITEM_VIEW_FISHING_ROD) {
            put_rect.left = 0x14;
            put_rect.top = 0x78;
        } else if (view == MENU_ITEM_VIEW_ROBO) {
            put_rect.left = 0x5A;
            put_rect.top = 0x82;
        } else if (view == MENU_ITEM_VIEW_MONSTER) {
            put_rect.left = static_cast<int>(70.0f - bob_x);
            put_rect.top = static_cast<int>(230.0f + bob_y);
        }

        const auto model = menuworld::ItemModelOffset();
        const float shift = menuworld::ItemRegionShift(menuworld::ItemRegion::Preview)
                            - menuworld::ItemRegionShift(menuworld::ItemRegion::Equipment);
        put_rect.left += model.x + static_cast<int>(std::round(shift));
        put_rect.top += model.y;
        int put_x2 = put_rect.left + put_rect.bottom;
        int put_y2 = put_rect.top + put_rect.right;
        int tex_right = up_rect.left + up_rect.right;
        int tex_bottom = up_rect.top + up_rect.bottom;
        prim->TextureCrd(up_rect.left, tex_bottom);
        prim->Vertex(put_x2, put_rect.top, 0);
        prim->TextureCrd(up_rect.left, up_rect.top);
        prim->Vertex(put_rect.left, put_rect.top, 0);
        prim->TextureCrd(tex_right, up_rect.top);
        prim->Vertex(put_rect.left, put_y2, 0);
        prim->TextureCrd(tex_right, tex_bottom);
        prim->Vertex(put_x2, put_y2, 0);
    }

    prim->End();
}

namespace inventory_browser {
namespace {

enum class Category { All, Weapons, Consumables, Synthesis, Materials, KeyItems, Gear, Fishing, Other };
enum class Sort { Manual, Category, Name, Recent };

constexpr std::array category_labels{"All", "Weapons", "Consumables", "Synth", "Mats", "Keys", "Gear", "Fishing", "Other"};
constexpr std::array sort_labels{"Manual", "Category", "Name", "Recent"};

using dc2::ui::Rect;

constexpr int columns = 3;
constexpr int visible_rows = 6;
constexpr int page_size = columns * visible_rows;

int RowStart(int index) { return index / columns * columns; }
int LastTop(int count) { return std::max(0, RowStart(count - 1) + columns - page_size); }
int Reveal(int top, int selected, int count) {
    const int row = RowStart(selected);
    return std::clamp(top, std::max(0, row + columns - page_size), std::min(row, LastTop(count)));
}
constexpr int category_count = static_cast<int>(category_labels.size());
constexpr int tab_columns = 6;
constexpr int tab_rows = 1;
constexpr int visible_tabs = tab_columns * tab_rows;

struct Entry {
    int place;
    Category category;
    std::string name;
    std::string sort_name;
    std::uint64_t recent;
};

enum class Group { All, Tools, Guns, Swords, Brassards, Crystals, Gems, Coins, Spheres, Drops,
                   Recovery, Powders, Throwing, Amulets, Clothes, Ridepod, Rods, Bait, Lures, Fish, Count };
constexpr std::array group_names{"All", "Max Melee", "Guns", "Swords", "Brassards", "Crystals", "Gems", "Coins",
                                 "Spectrum", "Drops", "Recovery", "Powders", "Throwing", "Amulets", "Outfits",
                                 "Ridepod", "Rods", "Bait", "Lures", "Fish"};
static_assert(group_names.size() == static_cast<int>(Group::Count));

Group ItemGroup(const CGameDataUsed &item) {
    if (item.item_no == ITEM_ID_FISHING_ROD || item.item_no == ITEM_ID_LURE_ROD) return Group::Rods;
    if (item.item_no == ITEM_ID_SPECTOL) return Group::Spheres;
    if (item.used_type == USED_ITEM_TYPE_COSTUME) return Group::Clothes;
    if (item.used_type == USED_ITEM_TYPE_ROBO_PART) return Group::Ridepod;
    const auto *info = GetCommonItemData(item.item_no);
    if (!info) return Group::All;
    switch (info->type) {
        case ITEM_DATA_MAX_MELEE: return Group::Tools;
        case ITEM_DATA_MAX_GUN: return Group::Guns;
        case ITEM_DATA_MONICA_MELEE: return Group::Swords;
        case ITEM_DATA_MONICA_MAGIC: return Group::Brassards;
        case ITEM_DATA_CRYSTAL: return Group::Crystals;
        case ITEM_DATA_GEM: return Group::Gems;
        case ITEM_DATA_COIN: return Group::Coins;
        case ITEM_DATA_SPECTOL: return Group::Spheres;
        case ITEM_DATA_MONSTER_DROP: return Group::Drops;
        case ITEM_DATA_RECOVERY: return Group::Recovery;
        case ITEM_DATA_POWDER: return Group::Powders;
        case ITEM_DATA_THROWING: return Group::Throwing;
        case ITEM_DATA_AMULET: return Group::Amulets;
        case ITEM_DATA_FISH: return Group::Fish;
        case ITEM_DATA_LURE: return Group::Lures;
        default: return Group::All;
    }
}

struct Browser {
    Group group = Group::All;
    std::array<int, group_names.size()> counts{};
    bool valid = false;
    int command = 0;
    // Independent return points for Max and Monica. Never store a bag index here.
    menumouse::Target last_left[2];
    int ridepod_slot = 0;
    int held = 0;
    Category category = Category::All;
    int first_tab = 0;
    bool tabs_focused = false;
    Sort sort = Sort::Manual;
    int selected = 0;
    int top = 0;
    float wheel_rows = 0;
    std::vector<Entry> entries;
};

Browser browser;

struct Acquisitions {
    const CUserDataManager *owner = nullptr;
    std::unordered_map<int, std::uint64_t> items;
    std::uint64_t sequence = 0;
};

Acquisitions &RecentItems() {
    static Acquisitions recent;
    return recent;
}

Category ItemCategory(const CGameDataUsed &item) {
    if (item.item_no == ITEM_ID_FISHING_ROD || item.item_no == ITEM_ID_LURE_ROD) {
        return Category::Fishing;
    }
    if (item.used_type == USED_ITEM_TYPE_WEAPON) {
        return Category::Weapons;
    }
    if (item.used_type == USED_ITEM_TYPE_ATTACH) {
        return Category::Synthesis;
    }
    if (item.used_type == USED_ITEM_TYPE_COSTUME || item.used_type == USED_ITEM_TYPE_ROBO_PART) {
        return Category::Gear;
    }
    const auto *common = GetCommonItemData(item.item_no);
    switch (common != nullptr ? common->type : ITEM_DATA_NONE) {
        case ITEM_DATA_FISH:
        case ITEM_DATA_LURE: return Category::Fishing;
        case ITEM_DATA_CRYSTAL:
        case ITEM_DATA_SPECTOL:
        case ITEM_DATA_GEM:
        case ITEM_DATA_COIN:
        case ITEM_DATA_MONSTER_DROP: return Category::Synthesis;
        case ITEM_DATA_GEORAMA_MATERIAL: return Category::Materials;
        case ITEM_DATA_DUNGEON_KEY:
        case ITEM_DATA_KEY_ITEM:
        case ITEM_DATA_BADGE_BOX:
        case ITEM_DATA_AQUARIUM: return Category::KeyItems;
        case ITEM_DATA_RECOVERY:
        case ITEM_DATA_POWDER:
        case ITEM_DATA_THROWING:
        case ITEM_DATA_AMULET:
        case ITEM_DATA_BOILED: return Category::Consumables;
        default: return Category::Other;
    }
}

void Select(int index) {
    if (browser.entries.empty()) {
        return;
    }
    const int selected = std::clamp(index, 0, static_cast<int>(browser.entries.size()) - 1);
    if (selected != browser.selected) {
        browser.selected = selected;
        MenuSePlay(SYSTEM_SE_CURSOR);
    }
    browser.top = Reveal(browser.top, selected, int(browser.entries.size()));
}

std::string query;
bool typing = false;

void Build(int retain_place = -1) {
    const int previous = browser.selected;
    const int previous_top = browser.top;
    browser.wheel_rows = 0;
    browser.counts.fill(0);
    browser.held = MenuCommonInfo->have_item.item_no;
    browser.entries.clear();
    browser.selected = browser.top = 0;
    const auto &recent = RecentItems();
    const bool has_recent = recent.owner == GetUserDataMan();
    const int capacity = std::min(GetNowBagMax(CheckTrushMenu() ? ITEM_BOARD_ALL : ITEM_BOARD_MAIN),
                                  static_cast<int>(MENU_BAG_PLACE_MAX));
    int empty = -1;
    for (int i = 0; i < capacity; ++i) {
        auto &item = MenuUserParam.used_data[i];
        if (item.item_no <= 0) {
            if (empty < 0 && i < GetNowBagMax(ITEM_BOARD_MAIN)) empty = i;
            continue;
        }
        const auto category = ItemCategory(item);
        if (browser.category != Category::All) {
            const auto *info = GetCommonItemData(item.item_no);
            const bool bait = browser.category == Category::Fishing && info && (info->attribute & ITEM_ATTRIBUTE_BAIT);
            if (category != browser.category && !bait) continue;
            const auto group = bait && category != Category::Fishing ? Group::Bait : ItemGroup(item);
            ++browser.counts[static_cast<int>(group)];
            if (browser.group != Group::All && browser.group != group) continue;
        }
        const char *label = item.GetName(ITEM_NAME_TYPE_PLAIN);
        std::string folded = label != nullptr && *label != '\0' ? label : std::format("Item {}", item.item_no);
        const char *with_level = item.GetName(ITEM_NAME_TYPE_LEVEL);
        std::string name = with_level != nullptr && *with_level != '\0' ? with_level : folded;
        // Preserve encoded text bytes outside ASCII while sorting common Latin item names case-insensitively.
        for (char &c : folded) {
            if (c >= 'A' && c <= 'Z') {
                c += 'a' - 'A';
            }
        }
        if (balance::Get().qol_inventory && !query.empty() && folded.find(query) == std::string::npos) continue;
        const auto acquisition = recent.items.find(item.item_no);
        browser.entries.push_back({i, category, std::move(name), std::move(folded),
                                   has_recent && acquisition != recent.items.end() ? acquisition->second : 0});
    }
    if (browser.entries.empty() && browser.group != Group::All) {
        browser.group = Group::All;
        Build(retain_place);
        return;
    }
    std::ranges::stable_sort(browser.entries, [](const Entry &a, const Entry &b) {
        if (balance::Get().qol_inventory) {
            const bool first = qol::Favorite(MenuUserParam.used_data[a.place].item_no);
            if (first != qol::Favorite(MenuUserParam.used_data[b.place].item_no)) return first;
        }
        switch (browser.sort) {
            case Sort::Category: return a.category < b.category;
            case Sort::Name: return a.sort_name < b.sort_name;
            case Sort::Recent: return a.recent > b.recent;
            default: return false;
        }
    });
    if (empty >= 0 && MenuCommonInfo->have_item.item_no > 0) {
        const auto &source = MenuCommonInfo->have_swap;
        if (source.flag && source.type == MENU_SWAP_TYPE_ITEM_BOARD && source.no >= 0 &&
            source.no < capacity && MenuUserParam.used_data[source.no].item_no <= 0) empty = source.no;
        browser.entries.insert(browser.entries.begin(), {empty, Category::All, "Empty slot", "", 0});
    }
    const auto selected = std::ranges::find(browser.entries, retain_place, &Entry::place);
    if (selected != browser.entries.end()) {
        const int index = static_cast<int>(selected - browser.entries.begin());
        browser.selected = index;
        // Retain the viewport after inspecting or using an item on a later page.
        browser.top = Reveal(previous_top, index, int(browser.entries.size()));
    } else if (retain_place >= 0 && !browser.entries.empty()) {
        browser.selected = std::min(previous, static_cast<int>(browser.entries.size()) - 1);
        browser.top = Reveal(previous_top, browser.selected, int(browser.entries.size()));
    }
}

void SetCategory(int value) {
    const int count = static_cast<int>(category_labels.size());
    const auto category = static_cast<Category>((value + count) % count);
    if (category != browser.category) {
        browser.category = category;
        const int tab = static_cast<int>(category);
        browser.first_tab = std::clamp(browser.first_tab, tab - visible_tabs + 1, tab);
        browser.group = Group::All;
        Build();
        MenuSePlay(SYSTEM_SE_CURSOR);
    }
}

bool HasGroups() {
    return std::any_of(browser.counts.begin() + 1, browser.counts.end(), [](int n) { return n > 0; });
}

void CycleGroup() {
    if (!HasGroups()) return;
    int next = static_cast<int>(browser.group) + 1;
    while (next < static_cast<int>(browser.counts.size()) && !browser.counts[next]) ++next;
    browser.group = next == static_cast<int>(browser.counts.size()) ? Group::All : static_cast<Group>(next);
    Build();
    MenuSePlay(SYSTEM_SE_CURSOR);
}

void SetSort(int value) {
    const int count = static_cast<int>(sort_labels.size());
    const int place = browser.entries.empty() ? -1 : browser.entries[browser.selected].place;
    browser.sort = static_cast<Sort>((value + count) % count);
    Build(place);
    MenuSePlay(SYSTEM_SE_CURSOR);
}

} // namespace

void OpenList() {
    if (typing) InputSetTextEntry(false);
    typing = false;
    query.clear();
    for (auto &slot : browser.last_left) slot = {ITEM_MENU_PANEL_EQUIPMENT, 1};
    browser.ridepod_slot = 0;
    browser.valid = false;
    browser.category = Category::All;
    browser.first_tab = 0;
    browser.tabs_focused = false;
    browser.group = Group::All;
    browser.top = 0;
}

bool UseList(const CMenuItemInfo &menu) {
    return menu.item_board_form && menu.item_board_form->active && menu.item_board_form->draw_flag &&
           !menu_debug_flag;
}

namespace {
void EnsureList() {
    if (!browser.valid || browser.held != MenuCommonInfo->have_item.item_no) {
        Build(MenuItem_ItemBoardTopSelect);
        browser.valid = true;
    }
}

// Publish the storage index only for game routines that still consume it.
// Neither focus nor scrolling depends on its physical location in the bag.
void PublishSlot() {
    if (browser.entries.empty()) {
        MenuCommonInfo->cursor = -1;
        return;
    }
    MenuCommonInfo->cursor = MenuItem_ItemBoardTopSelect = browser.entries[browser.selected].place;
}

bool Step(CMenuItemInfo &menu, int directions, int button) {
    if (!UseList(menu) || menu.mode != MENU_ASK_MODE_NONE || menu.key_arg_no != ITEM_MENU_PANEL_BAG ||
        menu.item_board_form->action_state == MENUFORM_ACTION_STATE_RUN) return false;
    EnsureList();
    PublishSlot();
    if (balance::Get().qol_inventory && MenuCommonInfo->have_item.item_no <= 0 && !CheckTrushMenu()) {
        if (typing || GamePad__2.Down(PAD_L3)) {
            const bool entering = !typing;
            InputSetTextEntry(true);
            typing = true;
            bool done = !entering && (GamePad__2.Down(PAD_L3) || button == MENU_PUSH_BUTTON_CANCEL);
            if (button == MENU_PUSH_BUTTON_CANCEL) query.clear();
            for (char ch : InputTakeText()) {
                if (ch == '\r') done = true;
                else if (ch == '\b' && !query.empty()) query.pop_back();
                else if (ch == 127) query.clear();
                else if (ch >= 32 && ch < 127 && query.size() < 24)
                    query += char(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch);
            }
            if (done) {
                typing = false;
                InputSetTextEntry(false);
            }
            Build();
            PublishSlot();
            return true;
        }
        if (GamePad__2.Down(PAD_R3) && !browser.entries.empty()) {
            const int place = browser.entries[browser.selected].place;
            bool ok = qol::ToggleMark(MenuUserParam.used_data[place].item_no, GamePad__2.On(PAD_R2));
            MenuSePlay(ok ? SYSTEM_SE_DECIDE : SYSTEM_SE_CANCEL);
            Build(place);
            PublishSlot();
            return true;
        }
    }
    // The menu input layer already maps stick deflection and D-pad repeat to
    // these same directions. Handle one axis per step, including on diagonals.
    if (browser.tabs_focused) {
        const int current = static_cast<int>(browser.category);
        if (button == MENU_PUSH_BUTTON_DECIDE || button == MENU_PUSH_BUTTON_CANCEL) {
            browser.tabs_focused = false;
            MenuSePlay(SYSTEM_SE_CURSOR);
        } else if (directions & (MENU_SELECT_KEY_L1 | MENU_SELECT_KEY_R1)) {
            SetCategory(current + ((directions & MENU_SELECT_KEY_R1) ? 1 : -1));
        } else if (directions & MENU_SELECT_KEY_R2) {
            CycleGroup();
        } else if (directions & MENU_SELECT_KEY_DOWN) {
            browser.tabs_focused = false;
            MenuSePlay(SYSTEM_SE_CURSOR);
        } else if (directions & (MENU_SELECT_KEY_LEFT | MENU_SELECT_KEY_RIGHT)) {
            SetCategory(current + ((directions & MENU_SELECT_KEY_RIGHT) ? 1 : -1));
        } else if (button == MENU_PUSH_BUTTON_SELECT) {
            SetSort(static_cast<int>(browser.sort) + 1);
        }
        PublishSlot();
        return true;
    }
    if (!(directions & (MENU_SELECT_KEY_UP | MENU_SELECT_KEY_DOWN)) &&
        (directions & (MENU_SELECT_KEY_LEFT | MENU_SELECT_KEY_RIGHT))) {
        Navigate(menu, directions);
        return true;
    }
    if (button && !(directions & (MENU_SELECT_KEY_L1 | MENU_SELECT_KEY_R1 | MENU_SELECT_KEY_L2 | MENU_SELECT_KEY_R2))) {
        if (button == MENU_PUSH_BUTTON_SELECT) {
            SetSort(static_cast<int>(browser.sort) + 1);
            PublishSlot();
            return true;
        }
        if (browser.entries.empty() && button != MENU_PUSH_BUTTON_CANCEL) return true;
        if (button == MENU_PUSH_BUTTON_DECIDE && MenuCommonInfo->have_item.item_no <= 0 && !menu.status_check_ready) {
            auto &item = MenuUserParam.used_data[browser.entries[browser.selected].place];
            menu.SaveViewWeaponStatus();
            menu.MenuItemMoveItemCommand(&item, MENU_SWAP_TYPE_ITEM_BOARD, 5, MenuMesForm[5],
                                         menu.GetActiveCharaIDForItemCmd());
        } else {
            browser.valid = false;
            menu.PushKey(0, button);
        }
        return true;
    }
    if (directions & (MENU_SELECT_KEY_L1 | MENU_SELECT_KEY_R1)) {
        SetCategory(static_cast<int>(browser.category) + ((directions & MENU_SELECT_KEY_R1) ? 1 : -1));
    } else if (directions & (MENU_SELECT_KEY_L2 | MENU_SELECT_KEY_R2)) {
        const int delta = (directions & MENU_SELECT_KEY_R2) ? page_size : -page_size;
        const int last_top = LastTop(int(browser.entries.size()));
        browser.top = std::clamp(browser.top + delta, 0, last_top);
        Select(browser.selected + delta);
    } else if (directions & MENU_SELECT_KEY_UP) {
        if (browser.selected >= columns) Select(browser.selected - columns);
        else {
            browser.tabs_focused = true;
            MenuSePlay(SYSTEM_SE_CURSOR);
        }
    } else if (directions & MENU_SELECT_KEY_DOWN) {
        if (RowStart(browser.selected) + columns < int(browser.entries.size())) Select(browser.selected + columns);
    }
    PublishSlot();
    return true;
}

struct BrowserView {
    Rect panel, summary, sort, categories, entries, controls, back;

    Rect CategoryButton(int index) const {
        // Longer labels such as Consumables get extra room. Use the same
        // boundaries for rendering, pointer picking and controller focus.
        constexpr std::array weights{36,55,73,47,43,43,43,52,47};
        static_assert(weights.size() == category_count);
        int total = 0, before = 0;
        for (int i = browser.first_tab; i < browser.first_tab + visible_tabs; ++i) {
            total += weights[i];
            if (i < index) before += weights[i];
        }
        const int left = categories.w * before / total;
        const int right = categories.w * (before + weights[index]) / total;
        return {categories.x + left, categories.y, right-left, categories.h};
    }

    Rect ItemIconBox(int index) const {
        const auto row = ItemRow(index);
        return {row.x + 9, row.y + (row.h - 17) / 2, 17, 17};
    }

    Rect ItemRow(int index) const {
        auto row = Cell(entries, index % columns, index / columns, columns, visible_rows);
        --row.h;
        return row;
    }
};

BrowserView ListView(const CMenuItemInfo &menu) {
    // FormPoint already includes the bag translation. Apply only the slide and viewport
    // displacement to Yoga's page coordinates, once for both drawing and pointer input.
    const auto p = menumouse::FormPoint(menu.item_board_form);
    const auto bag = dc2::ui::MenuBounds("item", "bag");
    const float shift = menuworld::ItemRegionShift(menuworld::ItemRegion::Bag);
    const int x = std::lround(p.x + shift);
    const int y = std::lround(p.y);
    const auto placed = [&](const char *id) {
        auto r = dc2::ui::MenuBounds("item", id);
        r.x += x - bag.x;
        r.y += y - bag.y;
        return r;
    };
    BrowserView view{placed("inventory"), placed("summary"), placed("sort"), placed("categories"),
                     placed("entries"), placed("controls"), placed("back")};
    if (view.panel.w >= 200 && view.summary.w >= 72 && view.sort.w >= 48 &&
        view.categories.w >= tab_columns * 40 && view.categories.h >= tab_rows * 18 &&
        view.entries.w >= 180 && view.entries.h >= visible_rows * 30 &&
        view.controls.w >= 72 && view.back.w >= 36) {
        // Borrow only the widescreen gutter. Keep the outer edge fixed, including
        // when the player has swapped the bag and equipment in the Yoga layout.
        constexpr int extra_per_column = 18;
        const int extra = columns * std::min(extra_per_column, int(std::abs(shift)) / columns);
        const int left = shift > 0 ? extra : 0;
        for (auto *r : {&view.panel, &view.categories, &view.entries, &view.controls}) {
            r->x -= left;
            r->w += extra;
        }
        view.summary.x -= left;
        view.summary.w += extra;
        view.sort.x += extra - left;
        view.back.x += extra - left;
        return view;
    }

    // Legacy layouts keep their bag anchor and get the labeled tab layout.
    return {{x,y+18,270,304}, {x+8,y+26,140,23}, {x+154,y+27,108,19},
            {x+8,y+54,254,24}, {x+8,y+82,254,208}, {x+8,y+295,186,19}, {x+200,y+295,62,19}};
}

void Fill(Rect box, int r, int g, int b) {
    DrawMenuFillBox(box.x, box.y, box.w, box.h, 128, r, g, b);
}

// Brass rules, warm selection wash and inset ends shared by the inventory and pickers.
void Band(Rect r, bool selected, int alpha = 128) {
    const int center = r.y + r.h / 2;
    if (selected) {
        DrawMenuFillBox(r.x + 2, r.y + 1, r.w - 4, r.h - 2, alpha * 3 / 4, 103, 57, 21);
        for (int edge : {r.y, r.Bottom()-1})
            DrawMenuFillBox(r.x + 2, edge, r.w - 4, 1, alpha, 204, 148, 62);
        for (int j = -3; j <= 3; ++j)
            DrawMenuFillBox(r.x + 1 + std::abs(j), center + j, 7 - 2 * std::abs(j), 1, alpha, 250, 212, 105);
    } else {
        DrawMenuFillBox(r.x + 6, r.Bottom()-1, r.w - 12, 1, alpha / 4, 156, 106, 66);
    }
}

// Keep the row contents visible, including on the light invention cards.
void FocusRim(Rect row, int alpha = 128) {
    for (int i = 0; i < 3; ++i) {
        const int a = i == 1 ? alpha : alpha / 3;
        const int x = row.x + i, y = row.y + i;
        const int w = row.w - 2*i, h = row.h - 2*i;
        for (int edge : {y, y+h-1}) DrawMenuFillBox(x+2, edge, w-4, 1, a, 255, 191, 80);
        for (int edge : {x, x+w-1}) DrawMenuFillBox(edge, y+2, 1, h-4, a, 255, 191, 80);
    }
}

// The original Item sheets supply artwork only. Yoga owns placement and hit testing.
void Artwork(mgCTexture *sheet, Rect box, mgRect<int> source, int light = 128) {
    if (sheet && box.w > 0 && box.h > 0)
        PrimQuad(GetMenuPrim(), sheet, mgRect<int>(box.x, box.y, box.w, box.h), source, 128, light, light, light);
}

void QuickSlotGlow(mgCTexture *sheet, Rect box) {
    if (!sheet) return;
    // The ring is painted on black for additive blending.
    auto *prim = GetMenuPrim();
    SetSpriteEnv(prim, MENU_SPRITE_ENV_ADD);
    prim->Begin(MG_PRIM_SPRITE);
    prim->Texture(sheet);
    prim->Color(128, 128, 128, 128);
    PrimQuad(prim, mgRect<int>(box.x-5, box.y-6, box.w+10, box.h+4), {294,182,50,50});
    prim->End();
}

void BagFrame(Rect box) {
    auto *sheet = mgTexManager.GetTexture("item0", -1);
    if (!sheet || box.w < 40 || box.h < 40) {
        DrawMenuPanel(box.x, box.y, box.w, box.h, 1.4f, 128);
        return;
    }
    // Nine-slice the brass surround to preserve the corner finials.
    const int x[] = {box.x, box.x+18, box.Right()-18, box.Right()};
    const int y[] = {box.y, box.y+18, box.Bottom()-18, box.Bottom()};
    constexpr int u[] = {152, 170, 272, 290}, v[] = {152, 170, 214, 232};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            Artwork(sheet, {x[i], y[j], x[i+1]-x[i], y[j+1]-y[j]},
                    {u[i], v[j], u[i+1]-u[i], v[j+1]-v[j]}, i == 1 && j == 1 ? 87 : 128);
}

} // namespace

void ItemIcon(int id, Rect r) {
    u8 color[4] = {128,128,128,128};
    DrawOneItem(GetMenuPrim(), mgRect<float>(r.x, r.y, r.w, r.h), id, 0, nullptr, color, 0);
}

// A Spectol retains its source ID. The generic attachment ID points at
// an unrelated atlas cell. Keep both passes within the Yoga icon bounds.
void StoredIcon(CGameDataUsed &item, mgRect<float> rect, int alpha) {
    const int source = item.GetSpectolNo();
    u8 color[4] = {128,128,128,static_cast<u8>(alpha)};
    if (source <= 0) {
        DrawOneItem(GetMenuPrim(), rect, item.item_no, 0, nullptr, color, 0);
        return;
    }
    DrawSpectolIcon(source, rect.left, rect.top, rect.right, rect.bottom, alpha);
}

namespace {
void Wood(Rect r, bool bright) {
    Artwork(mgTexManager.GetTexture("mnmain", -1), r, {0,32,230,33}, bright ? 158 : 83);
}

void Pointer(int x, int y) {
    Artwork(mgTexManager.GetTexture("mnmain", -1), {x-19,y-7,21,14}, {62,1,37,21});
}

void BagTitle(Rect r) {
    constexpr dc2::text::LetteringStyle style = {
        .typeface = dc2::font::Typeface::Menu, .rim = 0.75f, .shadow_x = 0.7f, .shadow_y = 1.f,
        .shadow_floor = 1.f, .fill = 238.f, .dark = {15.f,12.f,11.f},
    };
    auto *prim = GetMenuPrim();
    SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
    prim->Begin(MG_PRIM_SPRITE);
    const float width = dc2::text::LetteringAdvance(style.typeface, "Inventory");
    dc2::text::DrawLettering(*prim, style, "Inventory", r.x + r.w/2.f, r.y+15.f,
                            std::min(16.f, (r.w-6)/width), 17.f, 1.f, 1.f, dc2::text::LetteringAlign::InkCentre);
    prim->End();
}

void Draw(const CMenuItemInfo &menu) {
    EnsureList();
    const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
    ResetMenuScissor();
    const BrowserView view = ListView(menu);
    const auto prompt = [](const char *action) { return options::ButtonName(action, ConfigGet()); };
    BagFrame({view.panel.x-6, view.panel.y-7, view.panel.w+12, view.panel.h+14});
    auto &held = MenuCommonInfo->have_item;
    const bool carrying = held.item_no > 0;
    const char *held_name = carrying ? held.GetName(ITEM_NAME_TYPE_PLAIN) : nullptr;
    if (held_name || CheckTrushMenu())
        PlanText(held_name ? std::format("Moving {}", held_name) : "Bag full",
                 view.summary.x, view.summary.y, view.summary.w, 15, true);
    else {
        auto title = view.summary;
        title.w = view.summary.w * 3 / 5;
        BagTitle(title);
    }
    const auto occupied = std::ranges::count_if(browser.entries, [](const Entry &e){
        return MenuUserParam.used_data[e.place].item_no > 0;
    });
    const int total = static_cast<int>(browser.entries.size());
    const auto summary = total > page_size
        ? std::format("{}-{} of {}", browser.top + 1, std::min(browser.top + page_size, total), total)
        : std::format("{} item{}", occupied, occupied == 1 ? "" : "s");
    if (!held_name && !CheckTrushMenu())
        PlanText(summary, view.summary.x + view.summary.w*3/5, view.summary.y+4, view.summary.w*2/5-2, 10, false, 128, true);
    Wood(view.sort, false);
    PlanText(prompt("select") + "  Sort  " + sort_labels[static_cast<int>(browser.sort)],
             view.sort.x+9, view.sort.y+2, view.sort.w-16, 11, true);
    const bool tabs = browser.tabs_focused && menu.key_arg_no == ITEM_MENU_PANEL_BAG;
    // Representative item icons, independent of the contents of the player's bag.
    constexpr int badges[] = {0, 1, 268, 182, 227, 297, 259, ITEM_ID_FISHING_ROD, ITEM_ID_GIFT_CAPSULE};
    static_assert(std::size(badges) == category_count);
    for (int i = browser.first_tab; i < std::min(category_count, browser.first_tab + visible_tabs); ++i) {
        const auto tab = Inset(view.CategoryButton(i), 1, 1);
        const bool current = i == static_cast<int>(browser.category);
        Wood(tab, current);
        const int size = view.categories.w >= 288 ? 11 : 0;
        const Rect icon{tab.x+3, tab.y+(tab.h-size)/2, size, size};
        std::string label = category_labels[i];
        if (current && HasGroups() && browser.group != Group::All)
            label = group_names[static_cast<int>(browser.group)];
        PlanText(label, icon.Right()+1, tab.y+(tab.h-14)/2, tab.w-size-7, 10, current, 128, true);
        if (size && i) ItemIcon(badges[i], icon);
        else if (size) Artwork(mgTexManager.GetTexture("item0", -1), icon, {397, 177, 17, 19});
        if (current) Fill({tab.x+2,tab.Bottom()-2,tab.w-4,2}, 250, 202, 92);
        if (current && tabs) {
            Fill({tab.x+2,tab.y,tab.w-4,2}, 250, 202, 92);
            Fill({tab.x,tab.y+2,2,tab.h-4}, 250, 202, 92);
            Fill({tab.Right()-2,tab.y+2,2,tab.h-4}, 250, 202, 92);
        }
    }
    if (browser.entries.empty()) {
        PlanText("No items in this category", view.entries.x + 4, view.entries.y + 4, view.entries.w - 8);
    }
    for (int i = 0; i < page_size; ++i) {
        const int index = browser.top + i;
        if (index >= static_cast<int>(browser.entries.size())) {
            break;
        }
        const auto &entry = browser.entries[index];
        auto &item = MenuUserParam.used_data[entry.place];
        const bool selected = !tabs && menu.key_arg_no == ITEM_MENU_PANEL_BAG && index == browser.selected;
        const Rect row = view.ItemRow(i);
        Band(row, selected);
        if (selected) FocusRim(row);
        if (item.item_no <= 0) {
            PlanText("Empty slot", row.x + 10, row.y + row.h/2 - 7, row.w - 12, 10, selected);
            continue;
        }
        const Rect icon = view.ItemIconBox(i);
        // Resolve the effect by storage slot, independent of scrolling and sorting.
        const mgRect<float> cell(icon.x, icon.y, icon.w, icon.h);
        if (entry.place == trans_spectol_pos && menu.step == 1 && MenuEffect[0] &&
            menu.mode == MENU_ASK_MODE_FUSION && MenuEffect[0]->type == MENU_EFFECT_TYPE_FUSION_SWIRL) {
            u8 tint[4];
            for (int j = 0; j < 4; ++j) tint[j] = static_cast<u8>(fusion_ambient[j]);
            DrawOneItem(GetMenuPrim(), cell, item.item_no, 0, nullptr, tint, 0);
        } else if (entry.place == trans_spectol_pos && menu.step == 1 && MenuEffect[0] &&
                   menu.mode == MENU_ASK_MODE_SPECTOL) {
            const int effect = MenuEffect[0]->type;
            if (effect != MENU_EFFECT_TYPE_SPECTOL_BREAK && (effect != MENU_EFFECT_TYPE_SPECTOL_GATHER || spegetflag))
                StoredIcon(item, cell, effect == MENU_EFFECT_TYPE_SPECTOL_FLASH ? trans_spectol_rgb : 128);
        } else {
            StoredIcon(item, cell);
        }
        const std::string prefix = std::string(qol::Favorite(item.item_no) ? "* " : "") +
            (qol::Locked(item.item_no) ? "[L] " : "") + (entry.place >= GetNowBagMax(ITEM_BOARD_MAIN) ? "Overflow " : "");
        PlanText(prefix + entry.name,
                 icon.Right()+2, row.y + (row.h-14)/2, row.Right()-icon.Right()-5, 10, selected);
        const int count = item.GetNum();
        if (count > 1) {
            PlanText(std::format("x{}", count), icon.x-3, row.Bottom()-13, icon.w+5, 9, true, 128, true);
        }
    }
    const auto controls = tabs
        ? prompt(LanguageCode > 0 ? "cross" : "circle") + "  Items     " +
          (HasGroups() ? prompt("r2") + "  Group" : prompt("l1") + " / " + prompt("r1") + "  Category")
        : prompt("l1") + " / " + prompt("r1") + "  Category     " + prompt("l2") + " / " + prompt("r2") + "  Page";
    const auto hint = typing ? std::format("Find: {}_   Enter to apply", query) :
        query.empty() ? std::string("L3 Find   R3 Favorite   R2 + R3 Lock") : std::format("Filter: {}   L3 Edit", query);
    PlanText(balance::Get().qol_inventory && !tabs ? hint : controls, view.controls.x, view.controls.y, view.controls.w, 10);
    auto back = Inset(view.back, 1, 2);
    Wood(back, false);
    PlanText("Back  " + prompt(LanguageCode > 0 ? "circle" : "cross"),
             back.x+4, back.y, back.w-8, 10, true);
}

} // namespace

void RecordAcquisition(const CUserDataManager &owner, int item) {
    auto &recent = RecentItems();
    if (recent.owner != &owner) {
        ResetAcquisitions(owner);
    }
    recent.items.insert_or_assign(item, ++recent.sequence);
}

void ResetAcquisitions(const CUserDataManager &owner) {
    auto &recent = RecentItems();
    recent.owner = &owner;
    recent.items.clear();
    recent.sequence = 0;
}

bool CommandsActive(const CBaseMenuClass &menu) {
    return &menu == CMenuItemInfoPt && menu.mode == MENU_ASK_MODE_ITEM_COMMAND && menu.step == 0 &&
           menu.ask_para.mes_no == 5 && menu.ask_para.cmd_num > 0 &&
           std::cmp_less_equal(menu.ask_para.cmd_num, std::size(menu.ask_para.cmd_msg)) &&
           !menu_debug_flag;
}

int CommandIndex(const CBaseMenuClass &menu) {
    return std::clamp(browser.command, 0, std::max(0, int(menu.ask_para.cmd_num) - 1));
}

void SetCommandIndex(const CBaseMenuClass &menu, int index) {
    const int count = menu.ask_para.cmd_num;
    if (count > 0) browser.command = ((index % count) + count) % count;
}

struct CommandLayout {
    Rect panel, title, actions, help;
    int count;
    Rect Row(int i) const { return Cell(actions, 0, i, 1, count); }
};

CommandLayout Commands(const CMenuItemInfo &menu) {
    const auto panel = ListView(menu).panel;
    const auto origin = dc2::ui::MenuBounds("item", "inventory");
    const auto placed = [&](const char *id, Rect fallback) {
        auto r = dc2::ui::MenuBounds("item", id);
        if (r.w <= 0 || r.h <= 0) return fallback;
        r.x += panel.x - origin.x;
        r.y += panel.y - origin.y;
        return r;
    };
    const auto body = Inset(panel, 8, 8);
    const auto title = placed("commandTitle", {body.x, body.y, body.w, 33});
    const auto help = placed("commandHelp", {body.x, body.Bottom() - 19, body.w, 19});
    auto actions = placed("commands", {body.x, title.Bottom() + 7, body.w, body.h - 66});
    const int count = menu.ask_para.cmd_num;
    actions.h = std::min(actions.h, count * 31);
    // Refuel has just one command. Keep its footer beside the actions instead
    // of drawing a mostly empty bag. The pointer uses this same compact layout.
    if (menu.key_arg_no == ITEM_MENU_PANEL_RIDEPOD_PARTS) {
        const int spare = std::max(0, help.y - actions.Bottom() - 8);
        auto compact = panel;
        auto footer = help;
        compact.h -= spare;
        footer.y -= spare;
        return {compact, title, actions, footer, count};
    }
    return {panel, title, actions, help, count};
}

void DrawCommands(CMenuItemInfo &menu) {
    if (!CommandsActive(menu)) return;
    const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
    ResetMenuScissor();
    const auto list = Commands(menu);
    BagFrame({list.panel.x-6, list.panel.y-7, list.panel.w+12, list.panel.h+14});
    if (auto *item = menu.ask_para.item) {
        const auto header = list.title;
        StoredIcon(*item, mgRect<float>(header.x, header.y, 26, 32));
        const char *name = item->GetName(ITEM_NAME_TYPE_LEVEL);
        PlanText(name ? name : "", header.x + 33, header.y + 6, header.w - 34, 15, true);
    }
    const auto prompt = [](const char *action) { return options::ButtonName(action, ConfigGet()); };
    PlanText(prompt(LanguageCode > 0 ? "cross" : "circle") + "  Select", list.help.x + 3,
             list.help.y + 2, list.help.w / 2 - 6, 11);
    const Rect back{list.help.x + list.help.w / 2, list.help.y, list.help.w / 2, list.help.h-1};
    Wood(back, false);
    PlanText("Back  " + prompt(LanguageCode > 0 ? "circle" : "cross"), back.x+9, back.y+1, back.w-16, 11, true);
    // Use the game's encoded labels and glyph painter only. The PC list owns all
    // positioning, selection, keyboard repeat and hit testing.
    auto &labels = *MenuDCMsg[5];
    labels.draw_off_x = labels.draw_off_y = 0;
    labels.alpha = 128;
    labels.page_top = 0;
    labels.reveal_num = labels.tbl_num;
    for (int i = 0; i < list.count; ++i) {
        const Rect row = list.Row(i);
        const bool selected = i == CommandIndex(menu);
        Wood(Inset(row, 2, 1), selected);
        if (selected) Pointer(row.x+14, row.y+row.h/2);
        labels.line_color[i] = menu.ask_para.cmd_color[i] == 0x80202020 ? 0x80585858 :
                               menu.ask_para.cmd_mark[i] == 1 ? 0x80DC4848 : 0;
        labels.line_pos_on[i] = true;
        labels.line_pos[i][0] = row.x + 19;
        labels.line_pos[i][1] = row.y + (row.h - labels.font_h) / 2;
    }
    labels.DrawFont();
}

bool CommandMouse(CMenuItemInfo &menu, float x, float y, bool moved, int pressed, float wheel, int &pad) {
    if (!CommandsActive(menu)) return false;
    const auto list = Commands(menu);
    if ((pressed & 2) || ((pressed & 1) && list.help.Contains(x, y) && x >= list.help.x + list.help.w / 2)) {
        pad = LanguageCode > 0 ? PAD_CIRCLE : PAD_CROSS;
    } else if (wheel && list.panel.Contains(x, y)) {
        SetCommandIndex(menu, CommandIndex(menu) - static_cast<int>(wheel));
    } else if (moved || (pressed & 1)) {
        for (int i = 0; i < list.count; ++i) {
            if (!list.Row(i).Contains(x, y)) continue;
            SetCommandIndex(menu, i);
            if (pressed & 1) pad = LanguageCode > 0 ? PAD_CROSS : PAD_CIRCLE;
            break;
        }
    }
    return true;
}

bool EquipmentFocus(const CMenuItemInfo &menu);
bool PointerOrigin(const CMenuItemInfo &menu, float &x, float &y) {
    if (CommandsActive(menu)) {
        const auto row = Commands(menu).Row(CommandIndex(menu));
        x = row.x + row.w * 0.5f;
        y = row.y + row.h * 0.5f;
        return true;
    }
    if (menu.mode == MENU_ASK_MODE_NONE && EquipmentFocus(menu)) {
        const auto box = Slot(menu.key_arg_no, MenuCommonInfo->cursor);
        x = box.x + box.w / 2;
        y = box.y + box.h / 2;
        return true;
    }
    if (menu.mode != MENU_ASK_MODE_NONE || menu.key_arg_no != ITEM_MENU_PANEL_BAG || !UseList(menu)) return false;
    EnsureList();
    const auto view = ListView(menu);
    const auto row = browser.tabs_focused ? view.CategoryButton(static_cast<int>(browser.category))
                                          : view.ItemRow(browser.selected - browser.top);
    x = row.x + row.w * 0.5f;
    y = row.y + row.h * 0.5f;
    return true;
}

static void RememberEquipment(const CMenuItemInfo &menu) {
    const int panel = menu.key_arg_no;
    const int index = MenuCommonInfo->cursor;
    if (menu.view_mode == MENU_ITEM_VIEW_ROBO && panel == ITEM_MENU_PANEL_RIDEPOD_PARTS) {
        browser.ridepod_slot = std::clamp(index, 0, PanelCount(panel) - 1);
    } else if ((menu.view_mode == MENU_ITEM_VIEW_MAX || menu.view_mode == MENU_ITEM_VIEW_MONICA) &&
               (panel == ITEM_MENU_PANEL_ACTIVE_ITEMS || panel == ITEM_MENU_PANEL_EQUIPMENT || panel == ITEM_MENU_PANEL_CHARA)) {
        browser.last_left[menu.view_mode] = {panel, std::clamp(index, 0, PanelCount(panel) - 1)};
    }
}

bool Mouse(CMenuItemInfo &menu, float x, float y, int pressed, float wheel, int &pad) {
    if (!UseList(menu) || menu.item_board_form->action_state == MENUFORM_ACTION_STATE_RUN) return false;
    const BrowserView view = ListView(menu);
    if (!view.panel.Contains(x, y)) return false;
    EnsureList();
    if (pressed || wheel) {
        RememberEquipment(menu);
        browser.tabs_focused = false;
    }
    if (wheel && menu.key_arg_no != ITEM_MENU_PANEL_BAG) {
        menu.key_arg_no = ITEM_MENU_PANEL_BAG;
        PublishSlot();
    }
    const bool clicked = (pressed & 1) != 0;
    if ((pressed & 2) != 0 || (clicked && view.back.Contains(x, y))) {
        pad = LanguageCode > 0 ? PAD_CIRCLE : PAD_CROSS;
    } else if (clicked && view.sort.Contains(x, y)) {
        menu.key_arg_no = ITEM_MENU_PANEL_BAG;
        SetSort(static_cast<int>(browser.sort) + 1);
        PublishSlot();
        return true;
    } else if (wheel != 0 && view.categories.Contains(x, y)) {
        SetCategory(static_cast<int>(browser.category) + (wheel < 0 ? 1 : -1));
        PublishSlot();
        return true;
    } else if (wheel != 0 && view.entries.Contains(x, y)) {
        // Scroll the view immediately, keeping the row under the pointer selected.
        const int last_top = LastTop(int(browser.entries.size()));
        browser.wheel_rows -= std::clamp(wheel, -1000.0f, 1000.0f) * 3;
        const int delta = static_cast<int>(browser.wheel_rows);
        browser.wheel_rows -= delta;
        browser.top = std::clamp(browser.top + delta * columns, 0, last_top);
        for (int i = 0; i < page_size; ++i) {
            auto cell = view.ItemRow(i);
            ++cell.h;
            if (cell.Contains(x, y)) {
                Select(browser.top + i);
                break;
            }
        }
        PublishSlot();
        return true;
    } else if (clicked) {
        for (int i = browser.first_tab; i < std::min(category_count, browser.first_tab + visible_tabs); ++i) {
            if (view.CategoryButton(i).Contains(x, y)) {
                menu.key_arg_no = ITEM_MENU_PANEL_BAG;
                if (i == static_cast<int>(browser.category)) CycleGroup();
                else SetCategory(i);
                PublishSlot();
                return true;
            }
        }
    }
    return false;
}

void FocusPlace(int place) {
    if (CMenuItemInfoPt) RememberEquipment(*CMenuItemInfoPt);
    browser.tabs_focused = false;
    EnsureList();
    auto it = std::ranges::find(browser.entries, place, &Entry::place);
    if (it == browser.entries.end()) return;
    Select(static_cast<int>(it - browser.entries.begin()));
    PublishSlot();
}

menumouse::Target HitRow(CMenuItemInfo &menu, float x, float y) {
    if (!UseList(menu)) return {};
    const auto view = ListView(menu);
    EnsureList();
    for (int i = 0; i < page_size && browser.top + i < static_cast<int>(browser.entries.size()); ++i) {
        if (view.ItemRow(i).Contains(x, y)) return {ITEM_MENU_PANEL_BAG, browser.entries[browser.top + i].place};
    }
    return {};
}

// Effects and item flights address storage slots even when the list is sorted or filtered.
bool RowPosition(int *pos, int place, bool center) {
    const auto &menu = *CMenuItemInfoPt;
    if (!menu.item_board_form || place < 0 || place >= MENU_BAG_PLACE_MAX) return false;
    const auto view = ListView(menu);
    const auto it = std::ranges::find(browser.entries, place, &Entry::place);
    const int line = int(it - browser.entries.begin()) - browser.top;
    const bool visible = it != browser.entries.end() && line >= 0 && line < page_size;
    const auto icon = visible ? view.ItemIconBox(line) : view.summary;
    pos[0] = icon.x + (center ? icon.w/2 : 0);
    pos[1] = icon.y + (center ? icon.h/2 : 0);
    return visible;
}

bool Ridepod(const CMenuItemInfo &menu) {
    return !menu_debug_flag && menu.view_mode == MENU_ITEM_VIEW_ROBO && MenuUserParam.robo &&
           menu.view_form[3] && menu.view_form[3]->draw_flag;
}

bool Human(const CMenuItemInfo &menu) {
    return (menu.view_mode == MENU_ITEM_VIEW_MAX || menu.view_mode == MENU_ITEM_VIEW_MONICA) &&
           menu.sub_view >= 0 && menu.sub_view < 2 && menu.view_form[menu.sub_view] &&
           menu.view_form[menu.sub_view]->draw_flag && !menu_debug_flag;
}

Rect EquipmentArea(int panel) {
    const bool quick = panel == ITEM_MENU_PANEL_ACTIVE_ITEMS;
    const bool robot = panel == ITEM_MENU_PANEL_RIDEPOD_PARTS;
    auto area = dc2::ui::MenuBounds("equipment", robot ? "ridepod" : quick ? "quick" : "weapons");
    if (!area.w || !area.h) {
        const auto offset = dc2::ui::MenuOffset("equipment", "panel");
        area = robot ? Rect{12,152,128,132} : quick ? Rect{16,347,105,38} : Rect{19,393,207,61};
        area.x += offset.x;
        area.y += offset.y;
    }
    // The widescreen margin can fit both original weapon portraits and
    // three compact sockets. Keep custom Yoga layouts and 4:3 stacked.
    const int shift = std::lround(menuworld::ItemRegionShift(menuworld::ItemRegion::Equipment));
    if (quick && shift <= -78) {
        const auto weapons = dc2::ui::MenuBounds("equipment", "weapons");
        const auto panelBounds = dc2::ui::MenuBounds("equipment", "panel");
        if (weapons.w && weapons.Right() == panelBounds.Right() && area.Bottom() == weapons.y-8 &&
            area.x == panelBounds.x + 16 && area.w == 105 && area.h == 38)
            area = {weapons.Right()+3, weapons.y+21, 81, 33};
    }
    if (quick && menuworld::ItemLensOnRight()) {
        const auto panelBounds = dc2::ui::MenuBounds("equipment", "panel");
        area.x = panelBounds.Right() - (area.x - panelBounds.x) - area.w;
    }
    // Keep the pair inside the page when the panels swap sides.
    if (panel == ITEM_MENU_PANEL_EQUIPMENT && mgScreenWidth > area.w + 18)
        area.x = std::min(area.x, int(mgScreenWidth) - 18 - area.w);
    area.x += shift;
    return area;
}

// PAL item.cfg form_view00/01. The two frames overlap, but their input
// regions must remain disjoint. Map the shared artwork as a single unit.
Rect WeaponRect(Rect area, int x, int y, int w, int h) {
    const auto X = [&](int v) { return area.x + (v * area.w + 103) / 207; };
    const auto Y = [&](int v) { return area.y + (v * area.h + 30) / 61; };
    return {X(x), Y(y), X(x+w)-X(x), Y(y+h)-Y(y)};
}

Rect Slot(int panel, int i) {
    const auto area = EquipmentArea(panel);
    const bool quick = panel == ITEM_MENU_PANEL_ACTIVE_ITEMS;
    if (panel == ITEM_MENU_PANEL_RIDEPOD_PARTS) return Inset(Cell(area, 0, i, 1, RidepodRowCount), 2, 1);
    // Leave the lower left cutout free for Max's bait. The top and bottom
    // strips that extend across the midpoint belong to their own gauge.
    if (!quick) return i ? WeaponRect(area, 104, 18, 103, 43) : WeaponRect(area, 0, 0, 104, 52);
    return Inset(Cell(area, i, 0, 3, 1), 2, 0);
}

Rect SlotIcon(int panel, int i) {
    const auto box = Slot(panel, i);
    if (panel == ITEM_MENU_PANEL_RIDEPOD_PARTS) return {box.x+7, box.y+3, 21, box.h-6};
    if (panel == ITEM_MENU_PANEL_ACTIVE_ITEMS) {
        const int inset = box.h < 40 ? 1 : 3;
        return {box.x+inset, box.y+inset, box.w-2*inset, box.h*2/3};
    }
    return WeaponRect(EquipmentArea(panel), i ? 173 : 7, 10, 28, 35);
}

static bool BagOnRight(const CMenuItemInfo &menu) {
    if (!menu.item_board_form) return true;
    const auto bag = ListView(menu).panel;
    const auto edge = Slot(ITEM_MENU_PANEL_EQUIPMENT, 0);
    return bag.x + bag.w / 2 >= edge.Right();
}

menumouse::Target EquipmentTarget(const CMenuItemInfo &menu) {
    if (menu.view_mode == MENU_ITEM_VIEW_ROBO)
        return {ITEM_MENU_PANEL_RIDEPOD_PARTS, browser.ridepod_slot};
    if (menu.view_mode == MENU_ITEM_VIEW_MONSTER) return {ITEM_MENU_PANEL_MONSTER, 0};

    if (menu.view_mode == MENU_ITEM_VIEW_MAX || menu.view_mode == MENU_ITEM_VIEW_MONICA)
        return browser.last_left[menu.view_mode];

    // Only the separate weapon/rod detail sheets use the displayed row.
    bool lower = false;
    if (UseList(menu)) {
        EnsureList();
        const auto view = ListView(menu);
        const auto row = view.ItemRow(browser.selected - browser.top);
        lower = row.y + row.h / 2 >= view.entries.y + view.entries.h / 2;
    }
    if (menu.view_mode == MENU_ITEM_VIEW_WEAPON)
        return lower ? menumouse::Target{ITEM_MENU_PANEL_WEAPON_STATS, 1} : menumouse::Target{ITEM_MENU_PANEL_WEAPON, 0};
    return {lower ? ITEM_MENU_PANEL_FISHING_ROD_STATS : ITEM_MENU_PANEL_FISHING_ROD, 0};
}

// Only the list publishes a storage index. Every other panel owns a local
// focus index, including the two-column stat sheet and the single-column rod.
void Navigate(CMenuItemInfo &menu, int directions) {
    auto &keys = *MenuCommonInfo;
    const int dy = int(bool(directions & MENU_SELECT_KEY_DOWN)) - int(bool(directions & MENU_SELECT_KEY_UP));
    const int dx = dy ? 0 : int(bool(directions & MENU_SELECT_KEY_RIGHT)) - int(bool(directions & MENU_SELECT_KEY_LEFT));
    if (!dx && !dy) return;
    const int panel = menu.key_arg_no;
    const int index = keys.cursor;
    const bool right = BagOnRight(menu);
    const bool towardBag = dx == (right ? 1 : -1);
    const auto focus = [&](int target, int row = 0) {
        if (menu.viewing_weapon && target != panel) return;
        if (target == ITEM_MENU_PANEL_BAG) RememberEquipment(menu);
        keys.top_line = 0;
        menu.key_arg_no = target;
        if (target == ITEM_MENU_PANEL_BAG) {
            EnsureList();
            PublishSlot();
        } else {
            keys.cursor = std::clamp(row, 0, PanelCount(target)-1);
        }
    };
    switch (panel) {
        case ITEM_MENU_PANEL_BAG:
            EnsureList();
            if (dx && browser.selected + dx >= 0 && browser.selected + dx < int(browser.entries.size()) &&
                RowStart(browser.selected) == RowStart(browser.selected + dx)) {
                Select(browser.selected + dx);
                PublishSlot();
            } else if (dx && !towardBag) {
                const auto next = EquipmentTarget(menu);
                if (next) focus(next.panel, next.cursor);
            }
            break;
        case ITEM_MENU_PANEL_ACTIVE_ITEMS:
        case ITEM_MENU_PANEL_EQUIPMENT: {
            const bool quick = panel == ITEM_MENU_PANEL_ACTIVE_ITEMS;
            if (dx && index + dx >= 0 && index + dx < PanelCount(panel)) focus(panel, index + dx);
            else if (towardBag) focus(ITEM_MENU_PANEL_BAG);
            // Continue past the outer quick slot into the weapons, in the same direction.
            else if (quick && dx) focus(ITEM_MENU_PANEL_EQUIPMENT, dx < 0 ? PanelCount(ITEM_MENU_PANEL_EQUIPMENT) - 1 : 0);
            else if (quick && dy < 0) focus(ITEM_MENU_PANEL_CHARA);
            else if (quick && dy > 0) focus(ITEM_MENU_PANEL_EQUIPMENT, index == 1 ? int(right) : index / 2);
            else if (!quick && dy < 0) focus(ITEM_MENU_PANEL_ACTIVE_ITEMS, index * 2);
            else if (!quick && dy > 0 && menu.sub_view == USER_CHARA_MAX && MenuUserDataManPtr->GetActiveEsa())
                focus(ITEM_MENU_PANEL_FISHING_BAIT);
            break;
        }
        case ITEM_MENU_PANEL_CHARA:
            if (dy) focus(dy < 0 ? ITEM_MENU_PANEL_EQUIPMENT : ITEM_MENU_PANEL_ACTIVE_ITEMS, 1);
            else if (towardBag) focus(ITEM_MENU_PANEL_BAG);
            break;
        case ITEM_MENU_PANEL_RIDEPOD_PARTS:
            if (towardBag) focus(ITEM_MENU_PANEL_BAG);
            else if (dy < 0 && index == 0) focus(ITEM_MENU_PANEL_RIDEPOD);
            else if (dy) focus(panel, index + dy);
            break;
        case ITEM_MENU_PANEL_RIDEPOD:
            if (dy > 0) focus(ITEM_MENU_PANEL_RIDEPOD_PARTS);
            else if (towardBag) focus(ITEM_MENU_PANEL_BAG);
            break;
        case ITEM_MENU_PANEL_FISHING_BAIT:
            if (dy < 0 || dx) focus(ITEM_MENU_PANEL_EQUIPMENT);
            break;
        case ITEM_MENU_PANEL_WEAPON_STATS:
        case ITEM_MENU_PANEL_FISHING_ROD_STATS: {
            const bool weapon = panel == ITEM_MENU_PANEL_WEAPON_STATS;
            const int columns = weapon ? 2 : 1;
            if (dy < 0 && index < columns) focus(weapon ? ITEM_MENU_PANEL_WEAPON : ITEM_MENU_PANEL_FISHING_ROD);
            else if (dy && index + dy * columns < PanelCount(panel)) focus(panel, index + dy * columns);
            else if (dx && index % columns + dx >= 0 && index % columns + dx < columns) focus(panel, index + dx);
            else if (towardBag) focus(ITEM_MENU_PANEL_BAG);
            break;
        }
        case ITEM_MENU_PANEL_WEAPON:
        case ITEM_MENU_PANEL_FISHING_ROD:
            if (dy > 0) focus(panel == ITEM_MENU_PANEL_WEAPON ? ITEM_MENU_PANEL_WEAPON_STATS : ITEM_MENU_PANEL_FISHING_ROD_STATS);
            else if (towardBag) focus(ITEM_MENU_PANEL_BAG);
            break;
        case ITEM_MENU_PANEL_MONSTER:
            if (towardBag) focus(ITEM_MENU_PANEL_BAG);
            break;
    }
    if (panel != menu.key_arg_no || index != keys.cursor) MenuSePlay(SYSTEM_SE_CURSOR);
}

menumouse::Target HitEquipment(CMenuItemInfo &menu, float x, float y) {
    if (Ridepod(menu)) {
        for (int i = 0; i < RidepodRowCount; ++i)
            if (Slot(ITEM_MENU_PANEL_RIDEPOD_PARTS, i).Contains(x,y)) return {ITEM_MENU_PANEL_RIDEPOD_PARTS, i};
    }
    if (!Human(menu)) return {};
    const auto area = EquipmentArea(ITEM_MENU_PANEL_EQUIPMENT);
    for (int i = 0; i < 3; ++i)
        if (Slot(ITEM_MENU_PANEL_ACTIVE_ITEMS, i).Contains(x,y)) return {ITEM_MENU_PANEL_ACTIVE_ITEMS, i};
    const auto hit = [&](int left, int top, int width, int height) {
        return WeaponRect(area, left, top, width, height).Contains(x,y);
    };
    if (hit(0,0,150,18) || hit(0,18,104,24) || hit(0,42,35,10))
        return {ITEM_MENU_PANEL_EQUIPMENT, 0};
    if (hit(104,18,103,24) || hit(75,42,132,19) || hit(172,9,35,9))
        return {ITEM_MENU_PANEL_EQUIPMENT, 1};
    return {};
}

bool EquipmentFocus(const CMenuItemInfo &menu) {
    if (Ridepod(menu)) return menu.key_arg_no == ITEM_MENU_PANEL_RIDEPOD_PARTS;
    return Human(menu) && (menu.key_arg_no == ITEM_MENU_PANEL_ACTIVE_ITEMS || menu.key_arg_no == ITEM_MENU_PANEL_EQUIPMENT);
}

void DrawEquipment(const CMenuItemInfo &menu) {
    if ((!Human(menu) && !Ridepod(menu)) || menu.sub_menu != MENU_ITEM_SUB_MENU_NONE || menu.mode == MENU_ASK_MODE_CLOSE) return;
    const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
    ResetMenuScissor();
    if (Ridepod(menu)) {
        const auto first = Slot(ITEM_MENU_PANEL_RIDEPOD_PARTS, 0);
        const auto last = Slot(ITEM_MENU_PANEL_RIDEPOD_PARTS, RidepodRowCount - 1);
        BagFrame({first.x-9, first.y-12, first.w+18, last.Bottom()-first.y+24});
        for (int i = 0; i < RidepodRowCount; ++i) {
            const auto box = Slot(ITEM_MENU_PANEL_RIDEPOD_PARTS, i);
            auto &item = MenuUserParam.robo->parts[RidepodRows[i]];
            const char *name = item.item_no > 0 ? item.GetName(ITEM_NAME_TYPE_PLAIN) : nullptr;
            const bool focus = EquipmentFocus(menu) && MenuCommonInfo->cursor == i;
            Wood(box, focus);
            if (name) ItemIcon(item.item_no, SlotIcon(ITEM_MENU_PANEL_RIDEPOD_PARTS, i));
            PlanText(name ? name : "Empty", box.x+32, box.y+(box.h-16)/2, box.w-38, 12, focus);
            if (focus) Pointer(box.x+9, box.y+box.h/2);
        }
        return;
    }
    auto &chara = *MenuUserParam.chara[menu.sub_view];
    auto *sheet = mgTexManager.GetTexture("item0", -1);
    const auto first = Slot(ITEM_MENU_PANEL_ACTIVE_ITEMS, 0);
    const auto last = Slot(ITEM_MENU_PANEL_ACTIVE_ITEMS, 2);
    // The three linked sockets occupy the first 126 texels, with a decorative tail.
    const int span = last.Right() - first.x + 4;
    if (first.h < 40)
        PlanText("Quick Slots", first.x-1, first.y-17, span, 10, true, 128, true);
    Artwork(sheet, {first.x-2, first.y, span*148/126, first.h}, {0,104,148,46});
    for (int panel : {ITEM_MENU_PANEL_ACTIVE_ITEMS, ITEM_MENU_PANEL_EQUIPMENT}) {
        const bool quick = panel == ITEM_MENU_PANEL_ACTIVE_ITEMS;
        for (int i = 0; i < (quick ? 3 : 2); ++i) {
            auto &item = quick ? chara.active_item[i] : chara.equip[i];
            const auto box = Slot(panel, i);
            const bool focus = menu.key_arg_no == panel && MenuCommonInfo->cursor == i;
            if (quick) {
                if (item.item_no > 0) {
                    ItemIcon(item.item_no, SlotIcon(panel, i));
                    PlanText(std::to_string(item.GetNum()), box.Right()-17, box.Bottom()-17, 18, 11,
                             !menu_chara_activeItem_limmit_check[menu.sub_view][i]);
                }
                if (focus) QuickSlotGlow(sheet, box);
                continue;
            }
            const auto area = EquipmentArea(panel);
            const auto at = [&](int x, int y, int w, int h) { return WeaponRect(area, x, y, w, h); };
            Artwork(sheet, at(i ? 57 : 0, i ? 9 : 0, 150, 52), {0, i ? 204 : 152, 150, 52});
            if (item.item_no > 0) {
                ItemIcon(item.item_no, SlotIcon(panel, i));
                int hp[2]{};
                const float rate = item.GetWHp(hp);
                const int x = i ? 75 : 37;
                const int y = i ? 48 : 7;
                if (rate < 0.2f) {
                    const int pulse = static_cast<int>(48.f * sinf(WeaponWarningCounter));
                    Fill(at(x,y,95,3), 172 + pulse, 40, 22);
                    if (rate <= 0.f) PlanText("!", box.x + box.w/2, box.y+2, 12, 13, true);
                }
                Fill(at(x,y,int(95 * std::clamp(rate,0.f,1.f)),3), 226, 77, 40);
                const float absRate = GetCommonGageRate(&item.data.weapon.abs);
                Fill(at(i ? 78 : 39,y+4,int(95 * std::clamp(absRate,0.f,1.f)),i ? 3 : 4), 66,169,225);
                // num3 and num_slu have 12x12 cells and a -2 horizontal clearance.
                const int baseline = i ? 29 : 20;
                const auto digits = [&](int value, int start, bool alignRight) {
                    const auto text = std::to_string(std::max(0, value));
                    if (alignRight) start -= 10 * int(text.size());
                    for (char digit : text) {
                        Artwork(sheet, at(start, baseline, 12, 12), {(digit-'0')*12,92,12,12});
                        start += 10;
                    }
                };
                digits(hp[0], i ? 132 : 67, true);
                Artwork(sheet, at(i ? 130 : 66, baseline, 12, 12), {120,92,12,12});
                digits(hp[1], i ? 138 : 73, false);
            }
            if (focus) Pointer(box.x+1, box.y+box.h/2);
        }
    }
}

struct Prompt {
    const char *title = nullptr;
    bool quantity = false;
    int panel = -1;
};

Prompt Question(const CMenuItemInfo &menu) {
    const auto panel = menu.ask_para.mes_no;
    if (menu.mode == MENU_ASK_MODE_ITEM_COMMAND && menu.step == 3) return {"Leave the dungeon?", false, 7};
    if (menu.mode == MENU_ASK_MODE_TRUSH && (menu.step == 0 || menu.step == 3))
        return {"Discard item?", menu.step == 3, panel};
    if (menu.mode == MENU_ASK_MODE_SPECTOL && (menu.step == 0 || menu.step == 10))
        return {lowLevelSpectrum ? "Spectrumise below +5?" : "Spectrumise item?", menu.step == 10, panel};
    if (menu.mode == MENU_ASK_MODE_FUSION && menu.step == 0) return {"Synthesise onto weapon?", false, panel};
    if (menu.mode == MENU_ASK_MODE_HOW_MUCH) return {"How many?", true, panel};
    if (menu.mode == MENU_ASK_MODE_EXTEND && menu.ask_para.ask_mode == MENU_ITEM_EXTEND_BUILD_UP &&
        menu.step == MENU_BUILD_UP_CONFIRM) return {"Build up weapon?", false, 7};
    if (menu.mode == MENU_ASK_MODE_ROD_POINTS && menu.step == MENU_ROD_POINTS_STEP_CONFIRM_SAVE)
        return {"Save rod changes?", false, 7};
    if (menu.mode == MENU_ASK_MODE_ROD_POINTS && menu.step == MENU_ROD_POINTS_STEP_CONFIRM_DISCARD)
        return {"Discard rod changes?", false, 7};
    return {};
}

bool accept = false;
int Answer(CBaseMenuClass &menu, int panel) {
    if (&menu == CMenuItemInfoPt && Question(*CMenuItemInfoPt).title) return accept ? 0 : 1;
    return MenuDCMsg[panel]->YesNoCursor();
}

struct QuestionLayout {
    Rect panel, title, item, amount, yes, no;
};

QuestionLayout Dialog(const CMenuItemInfo &menu) {
    auto bounds = ListView(menu).panel;
    const auto base = dc2::ui::MenuBounds("item", "inventory");
    auto box = [&](const char *name, Rect fallback) {
        auto r = dc2::ui::MenuBounds("item", name);
        if (r.w <= 0 || r.h <= 0) r = fallback;
        else { r.x -= base.x; r.y -= base.y; }
        r.x += bounds.x;
        r.y += bounds.y;
        return r;
    };
    return {box("question",{9,70,252,151}), box("questionTitle",{18,79,234,26}),
            box("questionItem",{18,113,234,24}), box("quantity",{18,145,234,27}),
            box("accept",{18,180,113,32}), box("decline",{139,180,113,32})};
}

void DrawQuestion(CMenuItemInfo &menu) {
    const auto q = Question(menu);
    if (!q.title) return;
    const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
    ResetMenuScissor();
    auto d = Dialog(menu);
    BagFrame({d.panel.x-5, d.panel.y-6, d.panel.w+10, d.panel.h+12});
    const auto label = [](Rect r, std::string text, int size, bool gold) {
        PlanText(std::move(text), r.x+4, r.y+(r.h-size-4)/2, r.w-8, size, gold, 128, true);
    };
    const auto choice = [&](Rect r, const char *text, bool focused) {
        Wood(r, focused);
        label(r, text, 12, focused);
        if (focused) Pointer(r.x+9, r.y+r.h/2);
    };
    label(d.title, q.title, 15, true);
    auto *item = menu.mode == MENU_ASK_MODE_FUSION ? menu.ask_para.item2 : menu.ask_para.item;
    if (menu.mode == MENU_ASK_MODE_EXTEND || menu.mode == MENU_ASK_MODE_ROD_POINTS) item = menu.view_weapon;
    const char *name = item ? item->GetName(ITEM_NAME_TYPE_LEVEL) : nullptr;
    if (item && item->item_no > 0 && name) {
        StoredIcon(*item, mgRect<float>(d.item.x+6, d.item.y, 19, d.item.h));
        PlanText(name, d.item.x+31, d.item.y+3, d.item.w-36, 13);
    }
    if (menu.mode == MENU_ASK_MODE_EXTEND && menu.ask_para.ask_mode == MENU_ITEM_EXTEND_BUILD_UP) {
        const auto &info = BuildUpWeaponInfo;
        if (info.select_no >= 0 && info.select_no < info.select_num && info.select_no < 3)
            label(d.amount, "To  " + PlanWeaponName(info.weapon_no[info.select_no]), 13, true);
    } else if (q.quantity) {
        const auto middle = Cell(d.amount,1,0,3,1);
        for (int col : {0, 2}) {
            const auto r = Cell(d.amount,col,0,3,1);
            Wood(r, false);
            label(r, col == 0 ? "-" : "+", 16, true);
        }
        Artwork(mgTexManager.GetTexture("mnmain", -1), Inset(middle,3,0), {156,1,98,29});
        label(middle, std::to_string(MenuHowHaveMuchNum), 15, true);
    } else if (menu.mode == MENU_ASK_MODE_SPECTOL && lowLevelSpectrum) {
        PlanText("Weapon will be consumed", d.amount.x, d.amount.y, d.amount.w, 12);
    } else if (menu.mode == MENU_ASK_MODE_TRUSH || menu.mode == MENU_ASK_MODE_SPECTOL) {
        PlanText(std::format("Quantity  {}", menu.mode == MENU_ASK_MODE_TRUSH ? MenuTrushNum : SpectolBreakNum),
                 d.amount.x, d.amount.y, d.amount.w, 12);
    }
    choice(d.yes, q.quantity ? "Continue" : "Yes", q.quantity || accept);
    choice(d.no, q.quantity ? "Cancel" : "No", !q.quantity && !accept);
}

bool QuestionMouse(CMenuItemInfo &menu, float x, float y, int pressed, float wheel, int &pad) {
    const auto q = Question(menu);
    if (!q.title) return false;
    const auto d = Dialog(menu);
    if ((pressed & 2) || ((pressed & 1) && d.no.Contains(x,y))) {
        pad = LanguageCode > 0 ? PAD_CIRCLE : PAD_CROSS;
    } else if ((pressed & 1) && d.yes.Contains(x,y)) {
        accept = true;
        pad = LanguageCode > 0 ? PAD_CROSS : PAD_CIRCLE;
    } else if (q.quantity && d.amount.Contains(x,y)) {
        if (wheel) pad = wheel > 0 ? PAD_UP : PAD_DOWN;
        else if (pressed & 1) {
            if (Cell(d.amount,0,0,3,1).Contains(x,y)) pad = PAD_DOWN;
            if (Cell(d.amount,2,0,3,1).Contains(x,y)) pad = PAD_UP;
        }
    }
    return true;
}

} // namespace inventory_browser

void idea_book::DrawPage(const CMenuInvent &menu, bool canFill) {
    using namespace inventory_browser;
    const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
    ResetMenuScissor();
    const auto key = [](const char *name) { return options::ButtonName(name, ConfigGet()); };
    const auto confirm = key(LanguageCode > 0 ? "cross" : "circle");
    const auto back = key(LanguageCode > 0 ? "circle" : "cross");
    const int page = menu.key_arg_no;
    std::string hints;
    if (page == INVENT_MODE_CARD_LIST || page == INVENT_MODE_ITEM_LIST) {
        const bool cards = page == INVENT_MODE_CARD_LIST;
        if (cards && menu.card_list_form && menu.card_list_title_form && menu.card_list_title_form->draw_flag) {
            int x{}, y{};
            menu.card_list_title_form->GetPutPosXY("basecard", x, y);
            const int top = std::lround(menu.card_list_form->y + menu.card_cursor * menumouse::kCardPitch);
            const int bottom = std::min(top + int(menumouse::kCardPitch), y + int(menumouse::kCardPitch)*menumouse::kCardRows);
            const dc2::ui::Rect row{int(menu.card_list_form->x), std::max(y,top),
                                    int(menumouse::kCardWidth), bottom-std::max(y,top)};
            if (row.h > 8) {
                DrawMenuFillBox(row.x+2,row.y+1,row.w-4,row.h-2,30,255,164,38);
                FocusRim(row);
                Pointer(row.x+6,row.y+row.h/2);
            }
        }
        hints = cards ? confirm + (menu.card_cursor == 0 ? "  New Invention" : "  Make") +
                        "      " + key("l1") + " / " + key("r1") + "  Page"
                      : confirm + "  Item commands";
        auto direction = key(cards ? "right" : "left");
        if (direction == "right") direction = "Right";
        if (direction == "left") direction = "Left";
        hints += "      " + direction + (cards ? "  Bag" : "  Recipes");
    } else if (Notebook(page) && menu.neta_memo_form) {
        const auto &form = *menu.neta_memo_form;
        const int x = int(form.x), y = int(form.y);
        // Retain the original clipped notebook, idea glyphs and scrolling animation.
        BagFrame({x-1,y+1,225,73});
        Wood({x+9,y+16,205,41}, page == INVENT_MODE_MEMO_CORK);
        PlanText("Select Photo", x+16, y+26, ShowAlbum(menu) ? 105 : 186, 15, true);
        if (page == INVENT_MODE_MEMO_CORK) Pointer(x+12,y+36);
        if (page == INVENT_MODE_MEMO_LIST) {
            const int top = std::lround(menu.memo_scroll + menu.memo_cursor*26);
            if (top >= y+75 && top <= y+290) {
                const dc2::ui::Rect row{x+15,top,189,26};
                DrawMenuFillBox(row.x,row.y,row.w,row.h,20,240,143,34);
                FocusRim(row);
                Pointer(row.x+4,top+13);
            }
        }
        BagFrame({272,14,220,54});
        PlanText("Selected Ideas", 284, 23, 116, 14, true);
        PlanText(std::format("{} remaining", 3-menu.neta_select_num), 404, 25, 75, 11);
        for (int i = 0; i < 3; ++i) {
            const bool full = i < menu.neta_select_num;
            const dc2::ui::Rect slot{285+i*66,46,61,10};
            DrawMenuFillBox(slot.x,slot.y,slot.w,slot.h,128,101,74,43);
            DrawMenuFillBox(slot.x+1,slot.y+1,slot.w-2,slot.h-2,128,full ? 241 : 43,full ? 174 : 30,full ? 69 : 23);
        }
        hints = confirm + (page == INVENT_MODE_MEMO_CORK ? "  Close book" : "  Select idea");
        if (menu.neta_select_num == 3) hints += "      " + key("square") + "  Invent";
        if (canFill) hints += "      " + key("select") + (balance::Get().fill_ideas ? "  Fill Idea Book" : "  Complete scoops");
    } else if (!Board(page)) return;
    if (ShowAlbum(menu)) {
        const auto rect = AlbumButton(menu);
        const bool focus = page == INVENT_MODE_THINK_ALBUM_BUTTON;
        Wood(rect,focus);
        PlanText(key("l1") + "  Album",rect.x+5,rect.y+(rect.h-16)/2,rect.w-10,12,true,128,true);
        if (focus) FocusRim(rect);
    }
    if (!hints.empty()) {
        hints += "      " + back + (Notebook(page) && menu.neta_select_num ? "  Undo" : "  Back");
        const auto extent = mgPortVisibleUiExtent(gfx::kMainTarget);
        const int left = int(std::floor(extent.left));
        const int width = mgScreenWidth - 2*left;
        DrawMenuFillBox(left,455,width,25,106,30,17,11);
        DrawMenuFillBox(left,455,width,1,128,166,113,53);
        PlanText(hints,8,459,mgScreenWidth-16,12,false,128,true);
    }
}

void idea_book::Draw(State state, int missing) {
    const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
    ResetMenuScissor();
    const auto button = [](dc2::ui::Rect r, std::string label, bool focus) {
        inventory_browser::Wood(r, focus);
        PlanText(label, r.x+7, r.y+6, r.w-14, 12, focus, 128, true);
        if (focus) inventory_browser::Pointer(r.x+7, r.y+r.h/2);
    };
    const auto &rules = balance::Get();
    const std::string actionName = rules.fill_ideas ? "Fill Idea Book" : "Complete scoops";
    if (state == State::Ready) {
        if (!Skinned()) button(Action(), actionName, false);
        return;
    }
    DrawMenuFillBox(-mgScreenWidth,0,3*mgScreenWidth,mgScreenHeight,72,8,5,3);
    inventory_browser::BagFrame({112, 144, 288, 150});
    PlanText(actionName + "?", 124, 162, 264, 16, true, 128, true);
    if (state == State::NoSpace) {
        PlanText("No room. Nothing changed.", 124, 202, 264, 12, false, 128, true);
        button(cancel, "Back", true);
        return;
    }
    PlanText(!rules.fill_ideas ? "Credit all scoop photos?" :
             missing > 0 ? "Fill book and credit photos?" : "Book full. Credit photos?",
             124, 194, 264, 13, false, 128, true);
    PlanText(rules.complete_scoops ? "Claim scoops at Donny's." : "Leaves scoops unchanged.", 124, 215, 264, 11, false, 128, true);
    button(accept, "Fill", state == State::Fill);
    button(cancel, "Cancel", state == State::Cancel);
}

void CMenuItemInfo::KeyStepLocal(int select_key, int push_button, int flag) {
    if (!menu_debug_flag && (mode == MENU_ASK_MODE_NONE || mode == MENU_ASK_MODE_OPEN)) {
        if (!flag || !MenuCommonInfo->key_enable || MenuMoveItemPtr->move_on || MenuLoadFileCheck(MenuCharaBuild2)) return;
        if (key_arg_no == ITEM_MENU_PANEL_BAG) {
            inventory_browser::Step(*this, select_key, push_button);
            return;
        }
        if (LRCheck(select_key)) return;
        if (select_key & (MENU_SELECT_KEY_UP | MENU_SELECT_KEY_DOWN | MENU_SELECT_KEY_LEFT | MENU_SELECT_KEY_RIGHT))
            inventory_browser::Navigate(*this, select_key);
        else if (push_button) PushKey(0, push_button);
        return;
    }
    if (const auto q = inventory_browser::Question(*this); q.title) {
        if (!MenuCommonInfo->key_enable) return;
        if (!q.quantity && (select_key & (MENU_SELECT_KEY_LEFT | MENU_SELECT_KEY_RIGHT | MENU_SELECT_KEY_UP | MENU_SELECT_KEY_DOWN))) {
            inventory_browser::accept = (select_key & (MENU_SELECT_KEY_LEFT | MENU_SELECT_KEY_UP)) != 0;
            MenuSePlay(SYSTEM_SE_CURSOR);
        }
        if (push_button != MENU_PUSH_BUTTON_DECIDE && push_button != MENU_PUSH_BUTTON_CANCEL) push_button = 0;
        if (mode == MENU_ASK_MODE_ITEM_COMMAND && step == 3) {
            if (push_button) ItemCmdAfter(push_button == MENU_PUSH_BUTTON_DECIDE && inventory_browser::accept ? 1 : 2, &MenuItemCmdRet);
        } else if (mode == MENU_ASK_MODE_ROD_POINTS) {
            if (push_button) PushKey(0, push_button);
        } else PushKey(q.quantity ? select_key : 0, push_button);
        return;
    }
    if (inventory_browser::CommandsActive(*this)) {
        if (!MenuCommonInfo->key_enable || MenuLoadFileCheck(MenuCharaBuild2)) return;
        const int delta = int(bool(select_key & MENU_SELECT_KEY_DOWN)) - int(bool(select_key & MENU_SELECT_KEY_UP));
        if (delta) {
            inventory_browser::SetCommandIndex(*this, inventory_browser::CommandIndex(*this) + delta);
            MenuSePlay(SYSTEM_SE_CURSOR);
        }
        if (push_button) ExtendCommand(0, push_button);
        return;
    }
    if (GamePad__2.Down(PAD_R3) && menu_debug_flag == 1) {
        int rest = MenuCharaLoadStack.stGetRest();
        if (!MenuDebugStack.stShareBuffer(MenuCharaLoadStack, std::span(MenuCharaLoadStack.stGetTop(), static_cast<std::size_t>(rest)))) {
            std::abort();
        }
        MenuDebugItemModel = nullptr;
        MenuDebugCamera = nullptr;
        MenuDebugModelDrawFlag = 0;
    }

    if (menu_debug_flag != 0) {
        if (select_key & MENU_SELECT_KEY_L1) {
            select_key ^= MENU_SELECT_KEY_L1;
        }

        if (select_key & MENU_SELECT_KEY_L2) {
            select_key ^= MENU_SELECT_KEY_L2;
        }

        if (select_key & MENU_SELECT_KEY_R1) {
            select_key ^= MENU_SELECT_KEY_R1;
        }

        if (select_key & MENU_SELECT_KEY_R2) {
            select_key ^= MENU_SELECT_KEY_R2;
        }
    }

    if (MenuMoveItemPtr->move_on) {
        push_button = 0;
        select_key ^= MENU_SELECT_KEY_L1 | MENU_SELECT_KEY_R1 | MENU_SELECT_KEY_L2 | MENU_SELECT_KEY_R2;
    }

    if (!MenuLoadFileCheck(MenuCharaBuild2)) PushKey(select_key, push_button);
}

int CMenuItemInfo::KeyStep() {
    int result = 0;
    s8  loading = MenuLoadFileCheck(MenuCharaBuild2);
    int reading = ReadBGSync();
    MenuCommonInfo->CheckSelectKey();
    int lr_key = MenuCommonInfo->CheckLRKey();
    int push_button = MenuCommonInfo->CheckPushButton();
    MenuCommonInfo->CheckKeyInput();

    const int previous_step = step;
    const int previous_held = MenuCommonInfo->have_item.item_no;
    const auto previous_mode = mode;
    switch (mode) {
        case MENU_ASK_MODE_OPEN:
            switch (step) {
                case 0:
                    if (!opened && reading == 0) {
                        opened = true;
                    }

                    KeyStepLocal(lr_key, push_button, 0);

                    if (opened) {
                        MenuMoveItemPtr->AttachForm();
                        ExeScript("INITEND");
                        opened = true;
                        mode = MENU_ASK_MODE_NONE;
                        TrushMesWindowFlag = false;

                        if (CheckTrushMenu() == 1) {
                            TrushMesWindowFlag = true;
                            step = 1;
                            mode = MENU_ASK_MODE_OPEN;

                            if (MenuCommonInfo->cursor_form != nullptr) {
                                MenuCommonInfo->cursor_form->draw_flag = false;
                            }

                            int       over_num = GetUserDataMan()->GetItemBoardOverNum();
                            mgCMemory stack;
                            int       rest = MenuCharaLoadStack.stGetRest();
                            if (!stack.stShareBuffer(MenuCharaLoadStack, std::span(MenuCharaLoadStack.stGetTop(), static_cast<std::size_t>(rest)))) {
                                std::exit(EXIT_FAILURE);
                            }
                            int bag_max = GetNowBagMax(ITEM_BOARD_MAIN);

                            for (int i = 0; i < over_num; i++) {
                                s16 item_no = MenuUserDataManPtr->GetUsedDataPtr(bag_max + i)->item_no;

                                if (item_no > 0) {
                                    TrushMesCls[0] = dc2::memory::NewObject<CDC2Mes>(stack);
                                    if (TrushMesCls[0] == nullptr) {
                                        std::exit(EXIT_FAILURE);
                                    }
                                    CDC2Mes *message = TrushMesCls[0];
                                    message->SetBuff(GetMenuMainMessageBuffer());
                                    message->SetBuff_system(GetSystemMesBuffer());
                                    message->MsgPreset(0xA);
                                    message->SetAbsPos(5);
                                    GetUserItemHaveNum(item_no);
                                    GetCommonItemData(item_no);
                                    message->MakeMsg(0xA0);
                                    break;
                                }
                            }
                        }
                    }

                    break;
                case 1:
                    if (push_button) {
                        TrushMesWindowFlag = false;

                        for (auto &message : TrushMesCls) {
                            message = nullptr;
                        }

                        step = 0;
                        mode = MENU_ASK_MODE_NONE;

                        if (MenuCommonInfo->cursor_form != nullptr) {
                            MenuCommonInfo->cursor_form->draw_flag = true;
                        }
                    }

                    break;
            }

            break;
        case MENU_ASK_MODE_CLOSE:
            if ((CheckTrushMenu() && ItemOverFlowCheckFlag == false) || item_consumed == true) {
                if (reading == 0 && FadeCheckMenu()) {
                    ExitEnd();
                    result = 1;

                    if (item_consumed) {
                        MenuArg.result[0] = 1;
                        MenuArg.end_code = MENU_END_DNG_MOVE;
                        MenuArg.result[1] = 1;
                        result = 2;
                        MenuArg.result[2] = 0;
                    }
                }
            } else if (GetMenuMainFrameEndFlag() && reading == 0) {
                if (ItemOverFlowCheckFlag) {
                    MenuCommonInfo->next_mode = -1;
                }

                ExitEnd();
                result = 1;
            }

            break;
        default:
            KeyStepLocal(lr_key, push_button, 1);
            break;
    }
    if (mode != previous_mode || step != previous_step) inventory_browser::accept = false;
    if (mode != previous_mode || step != previous_step || previous_held != MenuCommonInfo->have_item.item_no ||
        !inventory_browser::UseList(*this)) {
        inventory_browser::browser.valid = false;
    }

    if (mode != MENU_ASK_MODE_OPEN || step != 0) {
        ModelReadEndCheck();
        loading = MenuLoadFileCheck(MenuCharaBuild2);
    }

    CActionChara *chara = MenuCharaBuild2[0]->chara;

    const bool native_preview = native60::Enabled();
    if (chara != nullptr && loading == 0 && (native_preview || MenuCommonInfo->frame_parity != 0)) {
        const native60::ScopedSimulationScale preview_speed(native_preview ? 0.5f : 1.0f);
        chara->Step();
        chara->StepEffect();

        if (GetNowLoopNo() == LOOP_DUNGEON && FxScriptMan != nullptr) {
            FxScriptMan->PauseFromLevel(3, 3);
            FxScriptMan->PauseFromLevel(1, 3);
            FxScriptMan->Step();
            FxScriptMan->PauseFromLevel(3, 0);
            FxScriptMan->PauseFromLevel(1, 0);
        }
    }

    int *mode_id = GetCommonMenuModeID();
    int  icon_mode = 2;

    if (mode == MENU_ASK_MODE_CLOSE) {
        icon_mode = 0;
    }

    if (CheckTrushMenu()) {
        icon_mode = 2;
    }

    if (item_consumed) {
        icon_mode = 2;
    }

    MenuPosData->StepMainMenuIconMove(mode_id, 2, icon_mode);
    MenuPosData->FormStep();
    CalcTex();
    CalcCursorPosition();
    MenuEffect[0]->Step();
    MenuEffect[1]->Step();
    MenuRepairMan->Step();
    MenuLevelUpMan.Step();
    StepBuildUpInfoEffect();
    WeaponWarningCounter += 0.09817477f;

    if (!(WeaponWarningCounter <= PI)) {
        WeaponWarningCounter -= PI;
    }

    MenuItemCursorInfo.counter++;

    if (MenuItemCursorInfo.counter >= PAL_TIMING(25, 30)) {
        MenuItemCursorInfo.counter = 0;
    }

    return result;
}

int MenuItemKey() {
    int ret = {};

    /**
     *
     * Previous item preview page remembered by the menu input handler.
     *
     */
    static int old_viewmode = 0;

    /**
     *
     * Previous preview character remembered by the menu input handler.
     *
     */
    static int old_chrid = 0;

    switch (CMenuItemInfoPt->sub_menu) {
        case MENU_ITEM_SUB_MENU_NONE: {
            int faded = {};

            ret = 0;
            faded = CMenuItemInfoPt->FadeCheckMenu();

            static bool aquarium_replay_opened = false;
            if (faded && !aquarium_replay_opened && CMenuItemInfoPt->next_sub_menu == MENU_ITEM_SUB_MENU_NONE &&
                replay_timing::Scenario().starts_with("aquarium-")) {
                aquarium_replay_opened = true;
                CMenuItemInfoPt->next_sub_menu = MENU_ITEM_SUB_MENU_AQUARIUM;
            }

            switch (CMenuItemInfoPt->next_sub_menu) {
                case MENU_ITEM_SUB_MENU_AQUARIUM:
                case MENU_ITEM_SUB_MENU_MONSTER_BOX:
                case MENU_ITEM_SUB_MENU_NAME_REGIST:
                case MENU_ITEM_SUB_MENU_QUEST_LIST:
                case MENU_ITEM_SUB_MENU_SCOOP_MEMO:
                case MENU_ITEM_SUB_MENU_MONSTER_BOOK: {
                    int i = {};

                    if (!faded) {
                        break;
                    }

                    CMenuItemInfoPt->DeleteTexBlock();
                    MenuItemMemory.stClearUsed();
                    MenuItemMemory.stSetLocked(false);

                    for (i = 0; i < 3; i++) {
                        CMenuItemInfoPt->chara_poly_form[i]->SetActionCharaPtr(nullptr, -1, -1);
                    }

                    old_viewmode = CMenuItemInfoPt->view_mode;
                    old_chrid = CMenuItemInfoPt->sub_view;

                    if (CMenuItemInfoPt->next_sub_menu == MENU_ITEM_SUB_MENU_MONSTER_BOX) {
                        MenuCommonInfo->SetWakuType(-1);
                        MenuMonsterBoxInit(&MenuItemMemory, CMenuItemInfoPt->tex_block, 0);
                    }

                    if (CMenuItemInfoPt->next_sub_menu == MENU_ITEM_SUB_MENU_AQUARIUM) {
                        SetMenuFrameRate(2);
                        MenuAquaInit(&MenuItemMemory, CMenuItemInfoPt->tex_block, 0);
                    }

                    if (CMenuItemInfoPt->next_sub_menu == MENU_ITEM_SUB_MENU_NAME_REGIST) {
                        NameRegistInit(&MenuItemMemory, CMenuItemInfoPt->tex_block, 0);
                    }

                    if (CMenuItemInfoPt->next_sub_menu == MENU_ITEM_SUB_MENU_QUEST_LIST) {
                        MenuNPCQuestViewInit(&MenuItemMemory, CMenuItemInfoPt->tex_block,
                                             0);
                    }

                    if (CMenuItemInfoPt->next_sub_menu == MENU_ITEM_SUB_MENU_SCOOP_MEMO) {
                        MenuNPCQuestViewInit(&MenuItemMemory, CMenuItemInfoPt->tex_block,
                                             1);
                    }

                    if (CMenuItemInfoPt->next_sub_menu == MENU_ITEM_SUB_MENU_MONSTER_BOOK) {
                        MonsterBookInit(&MenuItemMemory, CMenuItemInfoPt->tex_block, 0);
                    }

                    CMenuItemInfoPt->sub_menu = CMenuItemInfoPt->next_sub_menu;
                    break;
                }
                case MENU_ITEM_SUB_MENU_NONE:
                    if (faded) {
                        ret = CMenuItemInfoPt->KeyStep();
                    } else {
                        MenuPosData->FormStep();
                        CMenuItemInfoPt->CalcTex();
                        CMenuItemInfoPt->CalcCursorPosition();
                    }

                    break;
                default:
                    break;
            }

            return ret;
        }
        case MENU_ITEM_SUB_MENU_AQUARIUM:
        case MENU_ITEM_SUB_MENU_MONSTER_BOX:
        case MENU_ITEM_SUB_MENU_NAME_REGIST:
        case MENU_ITEM_SUB_MENU_QUEST_LIST:
        case MENU_ITEM_SUB_MENU_SCOOP_MEMO:
        case MENU_ITEM_SUB_MENU_MONSTER_BOOK:
            ret = 0;

            if (CMenuItemInfoPt->sub_menu == MENU_ITEM_SUB_MENU_AQUARIUM) {
                ret = MenuAquaKey();
            }

            if (CMenuItemInfoPt->sub_menu == MENU_ITEM_SUB_MENU_MONSTER_BOX) {
                ret = MenuMonsterBoxKey();
            }

            if (CMenuItemInfoPt->sub_menu == MENU_ITEM_SUB_MENU_NAME_REGIST) {
                ret = NameRegistKey();
            }

            if (CMenuItemInfoPt->sub_menu == MENU_ITEM_SUB_MENU_QUEST_LIST || CMenuItemInfoPt->sub_menu == MENU_ITEM_SUB_MENU_SCOOP_MEMO) {
                ret = MenuNPCQuestViewKey();
            }

            if (CMenuItemInfoPt->sub_menu == MENU_ITEM_SUB_MENU_MONSTER_BOOK) {
                ret = MonsterBookKey();
            }

            if (ret == 1) {
                SetMenuFrameRate(1);
                MenuItemMemory.stClearUsed();
                MenuItemMemory.stSetLocked(false);
                MenuItemMemory2.stClearUsed();
                MenuItemMemory2.stSetLocked(false);
                CMenuItemInfoPt->MenuModeMalloc(&MenuItemMainMemory);
                {
                    u_long128 *buffer = MenuItemBGDataMemory.stack;
                    LoadFileMenu("itemmn0.pac", dc2::memory::AvailableFrom(MenuItemBGDataMemory, buffer), MENU_FILE_LOAD_DIRECT);
                    CMenuItemInfoPt->EnterDataMenu(reinterpret_cast<u_int *>(buffer));
                }

                if (CMenuItemInfoPt->sub_menu == MENU_ITEM_SUB_MENU_MONSTER_BOX) {
                    MenuPosData->InitDrawList();
                    MenuPosData->FormReLink("main_form_dmy1", "poly_chr0");
                    MenuPosData->FormReLink("msg0", "msg5");
                }

                LoadFileMenu("mb2.pac", dc2::memory::AvailableFrom(MenuMainTextureReadBuf, MenuMainTextureReadBuf.stack), MENU_FILE_LOAD_DIRECT);
                MenuBaseTextureReEnter();
                {
                    const auto system = GetSystemMesBuffer();
                    MenuDCMsg[0]->SetMessData(system, GetMenuMainMessageBuffer());
                }
                MenuDCMsg[0]->msg_change = 1;
                MenuMoveItemPtr->AttachForm();
                AttachMessageForm();
                MenuMainFrameModeSet(MENU_MAIN_FRAME_SLIDE_LEFT, false);
                MenuLoadInfo.mode = MENU_LOAD_MODE_MENU;
                MenuLoadInfo.load_all = false;
                MenuLoadInfo.load_phase = 0;
                MenuLoadInfo.request_phase = -1;
                MenuLoadInfo.town_model = false;

                if (GetMenuLoopType() == MENU_LOOP_TOWN) {
                    MenuLoadInfo.town_model = true;
                }

                {
                    int chara = CMenuItemInfoPt->GetActiveCharaNo();
                    MenuLoadInfo.chara_no = chara;

                    if (MenuLoadInfo.chara_no == USER_CHARA_MAX || MenuLoadInfo.chara_no == USER_CHARA_MONICA) {
                        MenuLoadInfo.load_all = true;
                    }

                    CMenuItemInfoPt->view_mode = CMenuItemInfoPt->active_chara_view_mode;

                    if (CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_MAX) {
                        CMenuItemInfoPt->sub_view = 0;
                    }

                    if (CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_MONICA) {
                        CMenuItemInfoPt->sub_view = 1;
                    }

                    CheckEnableHaveItemNum();
                    MenuMemoryAdjust(&MenuItemMemory, &MenuCharaLoadStack, MenuActionCharaBuffer,
                                     chara);
                }
                CMenuItemInfoPt->ModelReadStart(CMenuItemInfoPt->view_mode, 1, 1);

                if (ReadBGSync()) {
                    do {
                        ReadBG();
                        MenuPosData->FormStep();
                        CMenuItemInfoPt->CalcTex();
                    } while (ReadBGSync());
                }

                CMenuItemInfoPt->ModelReadEndCheck();
                BuildUpWeaponInfo.monster_mode = 0;
                CMenuItemInfoPt->mode = MENU_ASK_MODE_NONE;
                CMenuItemInfoPt->next_sub_menu = MENU_ITEM_SUB_MENU_NONE;
                CMenuItemInfoPt->sub_menu = MENU_ITEM_SUB_MENU_NONE;
                CMenuItemInfoPt->FadeInMenu(0x28, 0.0f);
                CMenuItemInfoPt->reset_cursor_pos = true;
            }

            return 0;
        default:
            return 0;
    }
}

void MenuItemDraw();

namespace picker {
// MenuDrawItemInfo is the current screen's filtered pointer table. Do not reorder it.
void Bind(int &slot, int &top, int capacity, Page screen, bool focused, int reservedSlot) {
    if (screen != page) board = {};
    page = screen;
    board.sellPrice = -1;
    const bool bag = screen == Page::Shop || screen == Page::Make;
    auto &list = board;
    list.count = 0;
    list.focused = focused;
    int empty = -1;
    capacity = std::clamp(capacity, 0, int(list.slots.size()));
    for (int i = 0; i < capacity; ++i) {
        auto *item = MenuDrawItemInfo[i];
        if (screen == Page::Bag || i == reservedSlot || (item && item->item_no > 0)) list.slots[list.count++] = i;
        else if (bag && (empty < 0 || i == slot)) empty = i;
    }
    // A single empty target permits dropping and separating stacks.
    if (empty >= 0 && (list.count == 0 || (MenuCommonInfo && MenuCommonInfo->have_item.item_no > 0)))
        list.slots[list.count++] = empty;
    const int index = list.Index(slot);
    list.Reveal(index == list.count ? (slot == 0 ? 0 : list.selected) : index, top);
    slot = list.At(list.selected);
    top = list.top;
}

static void DrawRow(Rect row, CGameDataUsed *item, bool selected, int alpha, bool limited = false) {
    inventory_browser::Band(row, selected, alpha);
    if (!item || item->item_no <= 0) {
        PlanText("Empty slot", row.x + 5, row.y + 3, row.w - 10, 11, selected, alpha);
        return;
    }
    const auto icon = Icon(row);
    inventory_browser::StoredIcon(*item, mgRect<float>(icon.x, icon.y, icon.w, icon.h), alpha);
    auto *name = item->GetName(ITEM_NAME_TYPE_LEVEL);
    const int y = row.y + (row.h - 16) / 2;
    PlanText(name ? name : "", row.x + 32, y, row.w - 78, 13, selected, alpha);
    const int n = item->item_no == ITEM_ID_MEDAL_HOLDER ? GetUserDataMan()->yarikomi_medal : item->GetNum();
    if (n > 1 || item->item_no == ITEM_ID_MEDAL_HOLDER)
        PlanText(std::format("x{}", n), row.Right() - 44, y, 37, 11, limited, alpha);
}

static void Scrollbar(Rect r, int count, int top, int visible, int alpha) {
    if (count <= visible) return;
    const int height = std::max(8, r.h * visible / count);
    const int y = r.y + (r.h - height) * top / (count - visible);
    DrawMenuFillBox(r.Right()-5, r.y, 5, r.h, alpha, 27, 16, 12);
    DrawMenuFillBox(r.Right()-5, y, 5, height, alpha, 126, 71, 23);
    DrawMenuFillBox(r.Right()-4, y+1, 3, height-2, alpha, 215, 158, 71);
    DrawMenuFillBox(r.Right()-4, y+1, 1, height-2, alpha, 255, 220, 136);
}

void Draw(int x, int y, int alpha) {
    if (alpha <= 0) return;
    const auto area = Bounds(x,y);
    const bool price = page == Page::Shop && board.sellPrice >= 0;
    if (page == Page::Make) {
        DrawMenuPanel(area.x-8, area.y-31, area.w+16, area.h+39, 1.35f, alpha);
        PlanText("Bag Materials", area.x+5, area.y-24, area.w-10, 13, board.focused, alpha, true);
    } else if (page != Page::Fish)
        DrawMenuPanel(area.x - 8, area.y - 8, area.w + 16, area.h + 16 + (price ? 28 : 0), 1.35f, alpha);
    for (int i = 0; i < rows && board.top + i < board.count; ++i) {
        const int slot = board.At(board.top + i);
        auto *item = MenuDrawItemInfo[slot];
        const auto row = Row(area, i);
        DrawRow(row, item, board.focused && board.selected == board.top + i, alpha);
        if (page == Page::Make && board.focused && board.selected == board.top+i)
            inventory_browser::FocusRim(row,alpha);
        if (page == Page::Shop && bulk_sale::cart.Index(slot) >= 0) {
            DrawMenuFillBox(row.x + 1, row.y + 2, 4, row.h - 4, alpha, 255, 194, 79);
            PlanText("+", row.x + 1, row.y + 2, 10, 11, true, alpha);
        }
    }
    Scrollbar(area, board.count, board.top, rows, alpha);
    if (price) {
        const int y = area.Bottom() + 6;
        DrawMenuFillBox(area.x + 3, y - 3, area.w - 6, 1, alpha, 184, 122, 55);
        if (!board.focused) {
            PlanText(board.sellPrice ? std::format("Sell price   {} Gilda", board.sellPrice) : "Cannot sell",
                     area.x + 6, y + 4, area.w - 12, 12, true);
            return;
        }
        const auto &cart = bulk_sale::cart;
        const bool marked = cart.Index(board.At(board.selected)) >= 0;
        const int half = area.w / 2;
        bulk_sale::markButton = {area.x, y, half - 2, 22};
        bulk_sale::reviewButton = {area.x + half + 2, y, half - 2, 22};
        const auto button = [alpha](Rect r, const std::string &label) {
            inventory_browser::Band(r, true, alpha);
            PlanText(label, r.x + 4, r.y + 3, r.w - 8, 11, true, alpha, true);
        };
        button(bulk_sale::markButton, std::string(marked ? "Unmark  " : "Mark  ") + options::ButtonName("select", ConfigGet()));
        if (cart.lines.empty())
            PlanText(board.sellPrice ? std::format("{} Gilda", board.sellPrice) : "Cannot sell",
                     area.x + half, y + 3, half, 11, true, alpha, true);
        else
            button(bulk_sale::reviewButton, std::format("Review ({})  {}", cart.lines.size(), options::ButtonName("start", ConfigGet())));
    }
}
} // namespace picker

void bulk_sale::DrawReview() {
    if (!cart.reviewing || cart.lines.empty()) return;
    DrawMenuPanel(69, 47, 374, 350, 1.35f, 128);
    const auto total = cart.Total();
    const bool fits = total <= 999999LL - GetUserDataMan()->money;
    PlanText(std::format("Sell items    {} / {}", cart.selected + 1, cart.lines.size()), 87, 61, 165, 14, true);
    PlanText("Quantity", 266, 63, 87, 11, true, 128, true);
    PlanText("Gilda", 354, 63, 70, 11, true, 128, true);
    const auto button = [](Rect r, const std::string &label, bool focus) {
        inventory_browser::Band(r, focus, 128);
        PlanText(label, r.x + 3, r.y + 5, r.w - 6, 12, focus, 128, true);
    };
    const int top = cart.top;
    for (int i = 0; i < visible && top + i < int(cart.lines.size()); ++i) {
        const auto &line = cart.lines[top + i];
        auto &item = GetUserDataMan()->used_data[line.slot];
        const auto r = Row(i);
        const bool focus = cart.selected == top + i && !cart.confirming;
        inventory_browser::Band(r, focus, 128);
        inventory_browser::StoredIcon(item, mgRect<float>(r.x + 4, r.y + 2, 19, 23), 128);
        const char *name = item.GetName(ITEM_NAME_TYPE_LEVEL);
        PlanText(name ? name : "", r.x + 28, r.y + 5, 149, 12, focus);
        if (!cart.confirming && line.available > 1) {
            button(Minus(i), "-", line.quantity > 1);
            button(Plus(i), "+", line.quantity < line.available);
        }
        PlanText(std::to_string(line.quantity), 291, r.y + 5, 37, 12, focus, 128, true);
        PlanText(std::to_string(int64_t(line.price) * line.quantity), 355, r.y + 5, 69, 11, false, 128, true);
    }
    const auto label = !fits ? "Gilda limit exceeded" : cart.confirming ? "Confirm sale" : "Total";
    PlanText(std::format("{}    {} Gilda", label, total), 85, 321, 342, 13, true, 128, true);
    button(action, cart.confirming ? "Yes, sell" : "Sell marked items", fits && (!cart.confirming || cart.yes));
    button(back, cart.confirming ? "No" : "Back", cart.confirming && !cart.yes);
}

void CItemSelect::SetPtrList() {
    CGameDataUsed *entries = {};
    int            i = {};

    item_num = 0;
    entries = MenuUserParam.used_data;

    for (i = 0; i < MENU_BAG_PLACE_MAX; i++) {
        if (entries[i].item_no > 0 && !(0 < entries[i].GetSpectolNo()) &&
            entries[i].used_type != USED_ITEM_TYPE_BOILED) {
            item_list[item_num] = &entries[i];
            limit_disp[item_num] = 0;

            if ((reinterpret_cast<s8 *>(menu_limmit_displayflag))[i] == 1) {
                limit_disp[item_num] = 1;
            }

            item_num++;
        }
    }

    for (i = item_num; i < MENU_BAG_PLACE_MAX; i++) {
        item_list[i] = nullptr;
    }

    line_num = static_cast<float>(item_num);
}

CGameDataUsed *CItemSelect::GetExistThisPosData(int pos) {
    if (pos < 0 || pos >= item_num) {
        return nullptr;
    }

    return item_list[pos];
}

void CItemSelect::CheckUse(CGameDataUsed *item) {
    int  i = {};
    int *use_nos = {};
    int  offset = {};
    int  use_no = {};

    if (item != nullptr) {
        use_nos = &MenuArg.param[1];

        if (MenuArg.param[0] != 0 && MenuArg.param[0] == 1) {
            for (i = 0, offset = 0; i < 10; i++, offset += 4) {
                use_no = *reinterpret_cast<int *>(reinterpret_cast<u8 *>(use_nos) + offset);

                if (use_no <= 0) {
                    break;
                }

                if (use_no == item->item_no) {
                    item->DeleteNum(1);
                    break;
                }
            }
        }
    }
}

int CItemSelect::KeyStep() {
    /**
     *
     * Texture package entries of the item selector.
     *
     */
    static char *imgtbl[4] = {"img.json", "allitem.json", "edmenu.json", nullptr};

    int end = false;

    switch (mode) {
        case MENU_ASK_MODE_OPEN: {
            if (ReadBGSync() == 0) {
                mgCTextureManager *tex_manager = &mgTexManager;
                tex_manager->DeleteBlock(tex_block[1]);
                dc2::io::FileRead file = dc2::io::FindBackgroundRead(0);

                if (static_cast<bool>(file)) {
                    MenuMainImageDataEnter(tex_block[1]);

                    for (int i = 0; imgtbl[i] != nullptr; i++) {
                        tex_manager->EnterIMGFile(reinterpret_cast<u8 *>(AssetDirectoryRead(reinterpret_cast<u_int *>(file.Bytes().data()), imgtbl[i], nullptr)),
                                                  tex_block[1], nullptr, nullptr);
                    }

                    MenuItemIconTextureBlock = tex_block[1];
                    MenuPosData->AttachCommonTexInfo();
                    MenuItemIconTextureBlock = tex_block[1];
                    MenuPosData->MallocPallet(&MenuItemMainMemory);
                    MenuDCMsg[0]->SetBuff(GetMenuMainMessageBuffer());
                }

                texture = tex_manager->GetTexture("eventmn", -1);
                alpha_step = 0xC;
                MenuCommonInfo->key_enable = true;
                mode = MENU_ASK_MODE_NONE;
            }

            break;
        }
        case MENU_ASK_MODE_CLOSE:
            if (alpha <= 0) {
                end = true;
            }

            break;
        default: {
            int select_key = MenuCommonInfo->CheckSelectKey();
            int push_button = MenuCommonInfo->CheckPushButton();
            const int old_cursor = cursor;
            const int delta = picker::ListDelta(select_key, picker::popupRows);
            cursor = std::clamp<int>(cursor + delta, 0, std::max(0, int(item_num) - 1));
            MenuCheckLine(&top_line, cursor, picker::popupRows);

            if (old_cursor != cursor) {
                MenuSePlay(SYSTEM_SE_CURSOR);
            }

            CGameDataUsed *item = GetExistThisPosData(cursor);

            if (push_button & MENU_PUSH_BUTTON_DECIDE) {
                if (item == nullptr) {
                    MenuSePlay(SYSTEM_SE_CANCEL);
                } else {
                    mode = MENU_ASK_MODE_CLOSE;
                    alpha_step = -8;
                    MenuArg.result[2] = 0;
                    MenuArg.result[3] = 0;
                    MenuSePlay(SYSTEM_SE_DECIDE);

                    if (MenuItemSelectMode == 1) {
                        MenuArg.end_code = 0xF;
                        MenuArg.result[0] = item->item_no;
                        MenuArg.result[1] = 0;

                        if (item->used_type == USED_ITEM_TYPE_FISH) {
                            MenuArg.result[1] = 1;
                            BREEDFISH_USED *fish = &item->data.fish;

                            if (fish == nullptr || (fish->flags & 1)) {
                                MenuArg.result[1] = 0;
                                break;
                            }

                            MenuArg.result[2] = fish->size;
                            MenuArg.result[3] = fish->weight;
                            MenuArg.result[4] = 0;
                            CDataBreedFish *info = GetBreedFishInfoData(MenuArg.result[0]);

                            if (info != nullptr) {
                                MenuArg.result[4] = static_cast<int>(info->size);
                            }

                            GetUserDataMan()->fish_tournament.EntryFish(item->item_no, fish->size, fish->weight);
                            item->DeleteNum(1);
                        }
                    } else {
                        MenuArg.end_code = 7;
                        MenuArg.result[0] = item->item_no;
                        MenuArg.result[1] = GetSameAdrressUserData(item, 0);
                        CheckUse(item);
                    }
                }
            } else if (push_button & MENU_PUSH_BUTTON_CANCEL) {
                MenuSePlay(SYSTEM_SE_CANCEL);
                mode = MENU_ASK_MODE_CLOSE;
                alpha_step = -8;
                MenuArg.end_code = 7;
                MenuArg.result[1] = -1;
                MenuArg.result[0] = 0;
            }

            if (item != nullptr) {
                MenuDCMsg[0]->MakeMsg(item);
            } else if (LanguageCode == 0) {
                MenuDCMsg[0]->MakeMsg("\x81\x40");
            } else {
                MenuDCMsg[0]->MakeMsg(" ");
            }

            break;
        }
    }

    if (alpha_step < 0) {
        CalcMenuAdd(&alpha, alpha_step, 0);
    } else {
        CalcMenuAdd(&alpha, alpha_step, 0x80);
    }
    CalcMenuAdd(&bg_alpha, 8, 0x80);
    DrawMenuWakuStep();
    return end;
}

void CItemSelect::Draw() {
    if (texture == nullptr) {
        return;
    }

    mgCTextureManager *tex_manager = &mgTexManager;
    tex_manager->ReloadTexture(texture->block, (sceVif1Packet *) nullptr);
    mgCDrawPrim *prim = GetMenuPrim();
    mgRect<int>  frame_rect;
    frame_rect.Set(1, 0, 0x110, 0xFE);
    mgRect<float> *list = &list_rect;
    float list_x = list->left;
    float list_y = list->top;
    SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
    prim->Bilinear(1);
    prim->Begin(MG_PRIM_SPRITE);
    prim->Color(0x80, 0x80, 0x80, alpha);
    prim->Texture(texture);
    constexpr dc2::text::LetteringStyle style = {
        .typeface = dc2::font::Typeface::Menu, .rim = 0.7f, .shadow_x = 0.65f, .shadow_y = 0.75f,
        .shadow_floor = 1.0f, .fill = 238.0f, .dark = {15.0f, 12.0f, 11.0f},
    };
    constexpr std::string_view item_title[] = {"アイテムをつかう", "Use Item", "Objet à utiliser",
                                               "Gegenstand benutzen", "Usa Oggetti", "Utilizar Objeto"};
    constexpr std::string_view fish_title[] = {"魚をせんたく", "Select Fish", "Sélection poisson",
                                               "Fisch auswählen", "Seleziona Pesce", "Seleccionar Pez"};
    std::string_view title;
    if (ConfigGet().font_sharp && LanguageCode >= LANG_JAPANESE && LanguageCode <= LANG_SPANISH) {
        title = (MenuItemSelectMode == 1 ? fish_title : item_title)[LanguageCode];
    }
    if (dc2::text::HasLetteringGlyphs(style.typeface, title)) {
        // Preserve the plate edges and frame. Only the middle of the flat header contains painted letters.
        constexpr mgRect_i_ ink{44, 7, 179, 21};
        const int right = ink.left + ink.right;
        const int bottom = ink.top + ink.bottom;
        const auto draw = [&](int x, int y, int width, int height, bool fill = false) {
            PrimQuad_f_(prim, {list_x + x, list_y + y, static_cast<float>(width), static_cast<float>(height)},
                        fill ? mgRect_i_{frame_rect.left + 34, y, 1, height}
                             : mgRect_i_{frame_rect.left + x, y, width, height});
        };
        draw(0, 0, frame_rect.right, ink.top);
        draw(0, bottom, frame_rect.right, frame_rect.bottom - bottom);
        draw(0, ink.top, ink.left, ink.bottom);
        draw(right, ink.top, frame_rect.right - right, ink.bottom);
        draw(ink.left, ink.top, ink.right, ink.bottom, true);
        constexpr float em = 17.0f;
        const float advance = dc2::text::LetteringAdvance(style.typeface, title);
        dc2::text::DrawLettering(*prim, style, title, list_x + 134.0f, list_y + 23.0f,
                                std::min(em, 175.0f / advance), em, 1.0f, 1.0f,
                                dc2::text::LetteringAlign::InkCentre);
    } else {
        PrimQuad(prim, list_x, list_y, frame_rect);
    }
    prim->End();
    const auto area = picker::Bounds(int(list_x), int(list_y), true);
    DrawMenuFillBox(area.x, area.y - 1, area.w, area.h + 4, alpha, 48, 33, 24);
    for (int i = 0; i < picker::popupRows && i + top_line < item_num; ++i) {
        const int index = top_line + i;
        picker::DrawRow(picker::Row(area,i,picker::popupRows), item_list[index], index == cursor, alpha, limit_disp[index] != 0);
    }
    // Use the scroll channel on the original frame and the game's pointing hand.
    auto rail = area;
    rail.w += 9;
    picker::Scrollbar(rail, item_num, top_line, picker::popupRows, alpha);
    if (cursor >= top_line && cursor < item_num && cursor < top_line + picker::popupRows) {
        const auto row = picker::Row(area, cursor - top_line, picker::popupRows);
        float pos[] = {float(row.x - 39), float(row.y + row.h / 2 - 13)};
        MenuCursorDraw(tex_manager->GetTexture("mnmain", -1), pos, 0.f, alpha);
    }

    if (mode == MENU_ASK_MODE_NONE) {
        int mes_pos[2] = {static_cast<int>(16.0f + list->left), static_cast<int>(164.0f + list->top)};
        tex_manager->ReloadTexture(MenuArg.mes_tex_block, (sceVif1Packet *) nullptr);
        MenuDCMsg[0]->SetPutPos(mes_pos);
        MenuDCMsg[0]->StepMsg();
        MenuDCMsg[0]->DrawMsg();
    }
}

/**
 *
 * Creates the inventory choice with its screen rectangles and available items.
 *
 */
CItemSelect::CItemSelect() {
    alpha_step = 0;
    alpha = 0;
    bg_alpha = 0;
    item_num = 0;
    cursor_y = 0.0f;
    cursor_x = 0.0f;
    scroll = 0.0f;
    texture = nullptr;
    const auto picker = dc2::ui::MenuOffset("item_picker", "panel");
    list_rect.Set(120.0f + picker.x, static_cast<float>(mgScreenHeight - 0x10A + picker.y), 0.0f, 200.0f);
    const auto row = picker::Row(picker::Bounds(int(list_rect.left), int(list_rect.top), true), 0, picker::popupRows);
    item_rect.Set(row.x, row.y, row.w, row.h);
    top_line = 0;
    cursor = 0;
    line_num = 1.0f;
    CheckEnableHaveItemNum();
    SetPtrList();
}

void MenuItemSelectInit(mgCMemory *stack, int *tex_block, int mode);

int MenuItemSelectKey() {
    int result = {};

    result = 1;

    if (ItemSelectPtr != nullptr) {
        result = ItemSelectPtr->KeyStep();
    }

    return result;
}

void MenuItemSelectDraw();

MENU_ASKMODE_PARA MenuAskParam;

CMENU_USERPARAM MenuUserParam;

mgCMemory MainCharaReadStack;

CItemUseTarget MenuItemUseTarget;

mgCMemory MenuItemMainMemory;

mgCMemory MenuItemBGDataMemory;

mgCMemory MenuItemMemory;

mgCMemory MenuItemMemory2;

mgCMemory MenuCharaLoadStack;

CGameDataUsed SpectolInfoStay;

CGameDataUsed SepectolFusionBeforeAfterCheck;

CGameDataUsed SpectolTransBefore;

CGameDataUsed MenuMoveTempGameDataUsed;

CMenuItemInfo class_menu_item_info;

mgCMemory MenuDebugStack;

int CBaseMenuClass::MenuItemCommandSelectCore(int select_key, int push_button) {
    CItemUseTarget    target{};
    CUserDataManager *user = GetUserDataMan();
    MenuItemCmdRet.se_no = -1;
    int decided = false;
    if (ask_para.mes_no < 0 || std::cmp_greater_equal(ask_para.mes_no, std::size(MenuDCMsg))) {
        return 0;
    }
    CDC2Mes *mes = MenuDCMsg[ask_para.mes_no];
    if (mes == nullptr) {
        return 0;
    }
    int ret = 0;

    switch (step) {
        case 0: {
            /**
             *
             * Delay counter of the item command selection.
             *
             */
            static s8 cmd_counter = 0;
            cmd_counter++;

            if (cmd_counter >= PAL_TIMING(50, 60)) {
                cmd_counter = 0;
            }

            for (std::size_t i = 0; i < std::size(ask_para.cmd_mark); ++i) {
                if (ask_para.cmd_mark[i] == 1) {
                    if (i < std::size(mes->line_color)) {
                        mes->line_color[i] = 0x80DC4848;
                    }

                    if (cmd_counter > PAL_TIMING(25, 30) && i < std::size(mes->line_color)) {
                        mes->line_color[i] = 0x80686A6B;
                    }
                }
            }

            int select = -1;

            if (LanguageCode > 0) {
                if (push_button & MENU_PUSH_BUTTON_DECIDE) {
                    select = 0;
                } else if (push_button & MENU_PUSH_BUTTON_CANCEL) {
                    select = 1;
                }
            } else if (push_button & (MENU_PUSH_BUTTON_DECIDE | MENU_PUSH_BUTTON_TRIANGLE | MENU_PUSH_BUTTON_SQUARE)) {
                select = 0;
            } else if (push_button & MENU_PUSH_BUTTON_CANCEL) {
                select = 1;
            }

            const bool native = inventory_browser::CommandsActive(*this);
            if (!native) mes->CommandMsgCursor();

            switch (select) {
                case 0: {
                    if (ask_para.item == nullptr) {
                        break;
                    }

                    const int cursor = native ? inventory_browser::CommandIndex(*this) : mes->GetMsgCursor();
                    if (cursor < 0 || std::cmp_greater_equal(cursor, std::size(ask_para.cmd_msg)) || cursor >= ask_para.cmd_num) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        break;
                    }
                    int            cmd = ask_para.cmd_msg[cursor] - ITEM_MENU_COMMAND_MSG_BASE;
                    int            space = user->SearchSpaceUsedData();
                    CGameDataUsed *space_item = nullptr;

                    if (0 <= space && space < GetNowBagMax(ITEM_BOARD_MAIN)) {
                        space_item = BagPlace(space);
                    }

                    if ((cmd == ITEM_MENU_COMMAND_THROW_AWAY || cmd == ITEM_MENU_COMMAND_SPECTRUMIZE) &&
                        qol::Locked(ask_para.item->item_no)) cmd = -1;
                    MenuItemCmdRet.menu_cmd = cmd;

                    if (cmd == -1) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                    } else if (cmd == ITEM_MENU_COMMAND_NONE) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                    } else if (cmd == ITEM_MENU_COMMAND_THROW_AWAY) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                    } else if (cmd == ITEM_MENU_COMMAND_EQUIP) {
                        MenuItemCmdRet.result = -1;
                        int item_no = ask_para.item->item_no;
                        GetItemDataType(item_no);
                        int slot = -1;
                        MenuItemCmdRet.chara = IsItemtypeWhoisEquip(item_no, &slot);
                        if (MenuItemCmdRet.chara < 0 || MenuItemCmdRet.chara >= 2 ||
                            !EquipmentPlace(MenuItemCmdRet.chara, MENU_MOVE_LIST_EQUIP, slot)) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                            break;
                        }
                        CHARA_DATA *chara = MenuUserParam.chara[MenuItemCmdRet.chara];

                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                            int attribute = MenuUserDataManPtr->GetCharaStatusAttirbute(MenuItemCmdRet.chara);

                            // detail picks the script that names the status preventing the change: 1 curse, 2 stop, 3 stone.
                            if (attribute & CHARA_STATUS_STOP) {
                                MenuItemCmdRet.detail = 2;
                            }

                            if (attribute & CHARA_STATUS_STONE) {
                                MenuItemCmdRet.detail = 3;
                            }

                            if (attribute & CHARA_STATUS_CURSE) {
                                MenuItemCmdRet.detail = 1;
                            }

                            break;
                        }

                        if (ask_para.item->IsFishingRod() && !CheckFishCondition()) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                            break;
                        }

                        if (slot < 0) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                            break;
                        }

                        MenuItemCmdRet.item2 = &chara->equip[slot];
                        GameDataSwap(MenuItemCmdRet.item2, ask_para.item, 1);
                        MenuItemCmdRet.result = slot;
                        MenuItemCmdRet.se_no = SYSTEM_SE_EQUIP;
                    } else if (cmd == ITEM_MENU_COMMAND_EQUIP_RIDEPOD_PART) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                        } else {
                            ROBO_DATA *robo = MenuUserParam.robo;
                            int        item_no = ask_para.item->item_no;
                            GetItemDataType(item_no);
                            int slot = -1;
                            MenuItemCmdRet.chara = IsItemtypeWhoisEquip(item_no, &slot);

                            if (MenuItemCmdRet.chara != USER_CHARA_ROBO || !robo || slot >= 4) {
                                MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                                break;
                            }

                            if (slot < 0) {
                                MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                                break;
                            }

                            MenuItemCmdRet.item2 = &robo->parts[slot];
                            GameDataSwap(MenuItemCmdRet.item2, ask_para.item, 0);
                            MenuItemCmdRet.result = slot;
                            MenuItemCmdRet.se_no = SYSTEM_SE_EQUIP;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_STATUS || cmd == ITEM_MENU_COMMAND_INFO) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                    } else if (cmd == ITEM_MENU_COMMAND_REPAIR) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        CGameDataUsed *repair = user->SearchAllHaveItem(ask_para.item->GetEnableRepairItemNo());

                        if (MenuItemUse.UseItem(repair, ITEM_USE_TARGET_ITEM, ask_para.item) == 0) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.se_no = -1;
                            decided = true;
                            MenuItemCmdRet.result = 1;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_SET_ACTIVE_ITEM) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.result = -1;
                            MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                            break;
                        }

                        CHARA_DATA *chara = MenuUserParam.chara[CMenuItemInfoPt->sub_view];
                        int         item_no = ask_para.item->item_no;

                        if (GetItemInfoData(item_no) == nullptr || chara == nullptr) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                            MenuItemCmdRet.result = -1;
                            break;
                        }

                        int active_slot = user->SearchActiveItemTableSpace(CMenuItemInfoPt->sub_view, item_no);
                        MenuItemCmdRet.result = active_slot;

                        if (active_slot < 0) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DENIED;
                        } else {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                            MenuItemCmdRet.item = &chara->active_item[active_slot];

                            if (Ident(ask_para.item->item_no) == MenuItemCmdRet.item->item_no) {
                                MenuItemCmdRet.num = MenuItemCmdRet.item->GetActiveSetNum() - MenuItemCmdRet.item->GetNum();

                                if (ask_para.item->GetNum() > MenuItemCmdRet.num) {
                                    MenuItemCmdRet.detail = 10;
                                }
                            }
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_UNEQUIP || cmd == ITEM_MENU_COMMAND_REMOVE_ACTIVE_ITEM) {
                        MenuItemCmdRet.result = space;

                        if (!space_item) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.item = space_item;
                            int num = MenuItemCmdRet.item->GetNum();

                            if (num > 0) {
                                MenuItemCmdRet.num = num;
                            }

                            MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_SPECTRUMIZE) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                            break;
                        }

                        int num = ask_para.item->GetNum();

                        if (space_item == nullptr) {
                            space_item = ask_para.item;
                        }

                        MenuItemCmdRet.item = space_item;

                        if (space < 0 && num > 100) {
                            MenuItemCmdRet.item = nullptr;
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_OPEN_AQUARIUM || cmd == ITEM_MENU_COMMAND_OPEN_MONSTER_BOX || cmd == ITEM_MENU_COMMAND_VIEW_QUESTS || cmd == ITEM_MENU_COMMAND_OPEN_MONSTER_BOOK) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                    } else if (cmd == ITEM_MENU_COMMAND_GIFT_BOX_CONTENTS) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                            break;
                        }

                        if (ask_para.item->GetGiftBoxItemNum() > 0) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_PUT_IN_AQUARIUM) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.se_no = 6;
                            user->FishInAquarium(ask_para.item, 0);
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_BOIL_FISH) {
                        ask_para.item->Boiled();
                    } else if (cmd == ITEM_MENU_COMMAND_USE_ON_MAX || cmd == ITEM_MENU_COMMAND_USE_ON_MONICA) {
                        CHARA_DATA *target_chara = {};

                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                            target_chara = nullptr;

                            if (cmd == ITEM_MENU_COMMAND_USE_ON_MAX) {
                                target_chara = MenuUserParam.chara[0];
                            }

                            if (cmd == ITEM_MENU_COMMAND_USE_ON_MONICA) {
                                target_chara = MenuUserParam.chara[1];
                            }

                            target.SetPtr(ITEM_USE_TARGET_CHARA, target_chara);
                            MenuUseItemCheckFunc(ask_para.item, &target, 0);

                            if (MenuUsedNotErrorCode == 1) {
                                MenuItemCmdRet.result = 10;
                            }
                        } else {
                            target_chara = MenuUserParam.chara[cmd - ITEM_MENU_COMMAND_USE_ON_MAX];
                            MenuItemCmdRet.detail = ask_para.item->item_no;
                            MenuItemCmdRet.result = MenuItemUse.UseItem(ask_para.item, ITEM_USE_TARGET_CHARA, target_chara);

                            if (0 < MenuItemCmdRet.result &&
                                (MenuItemCmdRet.detail == ITEM_ID_MELLOW_BANANA || MenuItemCmdRet.detail == ITEM_ID_PLUM_RICE_BALL)) {
                                MenuItemCmdRet.result = 1;
                            }
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_USE_ON_RIDEPOD) {
                    } else if (cmd == ITEM_MENU_COMMAND_USE_ON_MONSTER) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.detail = ask_para.item->item_no;
                            MenuItemCmdRet.result = MenuItemUse.UseItem(ask_para.item, ITEM_USE_TARGET_MONSTER, MenuUserParam.monster);
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_USE_ON_PRIMARY_WEAPON || cmd == ITEM_MENU_COMMAND_USE_ON_SECONDARY_WEAPON) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.result = MenuItemUse.UseItem(ask_para.item, ITEM_USE_TARGET_ITEM, &Ident(MenuUserParam.chara[CMenuItemInfoPt->sub_view])->equip[cmd - ITEM_MENU_COMMAND_USE_ON_PRIMARY_WEAPON]);
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_REPAIR_RIDEPOD || cmd == ITEM_MENU_COMMAND_RECHARGE_RIDEPOD) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else if (ask_para.item != nullptr && cmd == ITEM_MENU_COMMAND_RECHARGE_RIDEPOD) {
                            CGameDataUsed *core = MenuUserDataManPtr->SearchItemOnItemBrd(ITEM_ID_RIDEPOD_FUEL, 1);

                            if (core != nullptr) {
                                MenuItemCmdRet.result = MenuItemUse.UseItem(core, ITEM_USE_TARGET_ROBO, ask_para.item);
                            }
                        } else {
                            s8 part_slot[4] = {0, 2, -1, -1};
                            MenuItemCmdRet.result =
                                MenuItemUse.UseItem(ask_para.item, ITEM_USE_TARGET_ITEM, &MenuUserParam.robo->parts[part_slot[cmd - ITEM_MENU_COMMAND_REPAIR_RIDEPOD]]);
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_VIEW_BUILD_UP) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_RENAME) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_SET_BAIT || cmd == ITEM_MENU_COMMAND_SET_LURE) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                            CGameDataUsed *esa = user->GetActiveEsa();
                            int            esa_no = esa->item_no;
                            MenuItemCmdRet.item2 = nullptr;
                            MenuItemCmdRet.item = nullptr;

                            if (esa_no > 0) {
                                MenuItemCmdRet.detail = user->SearchSpaceUsedData(esa_no);
                                MenuItemCmdRet.item = user->SearchSpaceUsedDataPtr(esa_no);

                                if (MenuItemCmdRet.item != nullptr) {
                                    MenuItemCmdRet.item->CopyDataItem(esa_no);
                                }
                            }

                            esa->CopyDataItem(ask_para.item->item_no);
                            ask_para.item->DeleteNum(1);
                            MenuItemCmdRet.result = GetSameAdrressUserData(ask_para.item, 0);
                            MenuItemCmdRet.item2 = esa;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_REMOVE_BAIT || cmd == ITEM_MENU_COMMAND_REMOVE_LURE || cmd == ITEM_MENU_COMMAND_TAKE_BAIT || cmd == ITEM_MENU_COMMAND_TAKE_LURE) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                            int rod_no = user->GetFishingRodNo();
                            MenuItemCmdRet.no_equipped_rod = 0;

                            if (user->NowFishingStyle() == 0) {
                                rod_no = ask_para.item->item_no;
                                MenuItemCmdRet.no_equipped_rod = 1;
                            }

                            CGameDataUsed *esa = user->GetActiveEsa(rod_no);
                            MenuItemCmdRet.result = user->SearchSpaceUsedData(esa->item_no);
                            CGameDataUsed *esa_space = user->SearchSpaceUsedDataPtr(esa->item_no);

                            if (MenuItemCmdRet.no_equipped_rod == 1) {
                                if (esa_space != nullptr) {
                                    if (esa_space->item_no > 0) {
                                        esa_space->AddNum(1, 1);
                                    } else {
                                        user->CopyGameData(esa_space, esa->item_no);
                                    }

                                    esa->DeleteNum(1);
                                }
                            } else {
                                GameDataSwap(esa, esa_space, 0);
                                MenuItemCmdRet.item2 = esa_space;
                            }
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_TAKE_ONE) {
                        MenuItemCmdRet.item2 = ask_para.item;
                    } else if (cmd == ITEM_MENU_COMMAND_ENABLE_RIDEPOD_VOICE || cmd == ITEM_MENU_COMMAND_DISABLE_RIDEPOD_VOICE) {
                        if (cmd == ITEM_MENU_COMMAND_ENABLE_RIDEPOD_VOICE) {
                            user->SetRoboVoiceFlag(1);
                        } else {
                            user->SetRoboVoiceFlag(0);
                        }

                        MenuSePlay(SYSTEM_SE_DECIDE);
                    } else if (cmd == ITEM_MENU_COMMAND_USE_ON_CORE) {
                        CGameDataUsed *core = MenuUserDataManPtr->SearchItemOnItemBrd(MenuUserDataManPtr->CheckRobotCore(), 1);
                        MenuItemCmdRet.result = MenuItemUse.UseItem(ask_para.item, ITEM_USE_TARGET_ITEM, core);
                        decided = true;
                    } else if (cmd == ITEM_MENU_COMMAND_VIEW_SCOOP_MEMO) {
                        decided = true;
                        MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                    } else if (cmd == ITEM_MENU_COMMAND_ESCAPE_DUNGEON) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_BREAK_SEAL) {
                        if (ask_para.cmd_color[cursor] == 0x80202020) {
                            MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                        } else {
                            MenuItemCmdRet.result = 1;
                        }
                    } else if (cmd == ITEM_MENU_COMMAND_SHOW_FISH_CODE) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                    } else if (cmd == ITEM_MENU_COMMAND_VIEW_FISHING_ROD) {
                        MenuItemCmdRet.se_no = SYSTEM_SE_DECIDE;
                    } else {
                        MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                    }

                    if (MenuItemCmdRet.se_no != SYSTEM_SE_CANCEL && MenuItemCmdRet.se_no != SYSTEM_SE_DENIED) {
                        decided = true;
                        if (!native) mes->MakeMsg(-100);
                    }

                    break;
                }
                case 1:
                    decided = true;
                    MenuItemCmdRet.se_no = SYSTEM_SE_CANCEL;
                    MenuItemCmdRet.menu_cmd = -1;
                    break;
            }

            if (decided) {
                if (MenuCommonInfo->cursor_form != nullptr) {
                    MenuCommonInfo->cursor_form->draw_flag = true;
                }

                MenuCommonInfo->SetVibeCnt(60, 30);
                ask_para.form->draw_flag = false;
                mode = MENU_ASK_MODE_NONE;
            }

            break;
        }
        case 1:
        case 2:
            if (push_button) {
                ret = 1;
            }

            break;
    }

    return ret;
}

namespace {

/**
 * Shares an inventory workspace's live tail while retaining its actual storage owner.
 */
void ShareItemWorkspace(mgCMemory &destination, mgCMemory *source) {
    if (source == nullptr) {
        throw std::invalid_argument("inventory menu requires a workspace");
    }
    const auto bytes = dc2::memory::RemainingBytes(*source);
    if (source->lock != 0 || bytes.empty() ||
        !destination.stShareBuffer(*source, std::span(source->stGetTop(), bytes.size() / sizeof(u_long128)))) {
        throw std::length_error("inventory menu workspace is unavailable");
    }
}

void MenuItemSelectInitCore(mgCMemory *stack, int *tex_block, int mode) {
    ShareItemWorkspace(MenuItemMainMemory, stack);
    auto *selection = dc2::memory::NewObject<CItemSelect>(MenuItemMainMemory);
    if (selection == nullptr) {
        throw std::length_error("inventory item selector does not fit its workspace");
    }
    ItemSelectPtr = selection;
    ItemSelectPtr->SetTexBlock(tex_block);
    MenuItemSelectMode = 0;

    if (mode == MENU_OPEN_USE_ITEM_B) {
        MenuItemSelectMode = 1;
    }

    MenuBGTextureBlock = ItemSelectPtr->tex_block[0];
    MenuCapture(MenuBGTextureBlock, &MenuItemMainMemory, 1);
    MenuPosData->AttachCommonTexInfo();
    MenuItemMainMemory.Align64();
    StartReadBG();

    int size{};

    if (mode == MENU_OPEN_USE_ITEM) {
        size = LoadFileMenu("itemsel.pac", dc2::memory::RemainingBytes(MenuItemMainMemory), MENU_FILE_LOAD_BG);
    }

    if (mode == MENU_OPEN_USE_ITEM_B) {
        size = LoadFileMenu("fishsel.pac", dc2::memory::RemainingBytes(MenuItemMainMemory), MENU_FILE_LOAD_BG);
    }

    MenuItemMainMemory.Alloc(QuadwordsFor(size));
    MenuDCMsg[0]->MsgPreset(2);
    MenuDCMsg[0]->fuchi = 5;
    MenuDCMsg[0]->MakeMsg(0);
}

void MenuItemSelectDrawCore() {
    int loaded_tex_no = -1;

    mgCDrawPrim *prim = GetMenuPrim();
    prim->offset_x = 0;
    prim->offset_y = 0;
    mgRect<int> dest;
    mgRect<int> source;
    source.Set(0, 0, mgScreenWidth / 2, mgScreenHeight / 2);
    dest.Set(0, 0, mgScreenWidth, mgScreenHeight);
    DrawMenuMainFrmImg(loaded_tex_no, dest, source, 128, 128, 128, 128, 1);
    mgRect<int> dest2;
    mgRect<int> source2;
    source2.Set(0, 0, mgScreenWidth / 2, mgScreenHeight / 2);
    dest2.Set(-1, -1, mgScreenWidth + 1, mgScreenHeight + 1);
    DrawMenuMainFrmImg(loaded_tex_no, dest2, source2, 128, 128, 128, ItemSelectPtr->bg_alpha, 0);
    prim->offset_x = 0;
    prim->offset_y = 0;

    if (ItemSelectPtr != nullptr) {
        ItemSelectPtr->Draw();
    }
}

void MenuItemDrawCore() {
    DrawMenuFillBox(0x80, 0, 0, 0);

    switch (CMenuItemInfoPt->sub_menu) {
        case MENU_ITEM_SUB_MENU_NONE: {
            std::optional<mgPortProjectionOffsetScope> preview_projection;
            const auto offset = menuworld::ItemModelOffset();
            if (offset.x || offset.y) {
                const gfx::UiAnchorScope layer({.layer = gfx::UiLayer::Menu});
                const auto scene = gfx::GetLogicalMapping(gfx::kMainTarget);
                const auto ui = gfx::GetUiMapping(gfx::kMainTarget);
                if (scene.scale_x > 0.0f && scene.scale_y > 0.0f) {
                    preview_projection.emplace(offset.x * ui.scale_x / scene.scale_x,
                                               offset.y * ui.scale_y / scene.scale_y);
                }
            }
            if (CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_WEAPON || CMenuItemInfoPt->view_mode == MENU_ITEM_VIEW_FISHING_ROD) {
                MenuDrawEnv->camera.SetRef(CMenuItemInfoPt->camera_ref);
                MenuDrawEnv->camera.SetPos(CMenuItemInfoPt->camera_pos);
            } else {
                MenuEquipCameraSetEnv(MenuActionChara[0], &MenuDrawEnv->camera, menu_camera_reference_id,
                                      menu_camera_reference_no);
            }

            int               loaded_tex_no = -1;
            CMenuPosDataForm *form = MenuPosData->GetDrawTopList();
            int               effect_drawn = 0;

            while (form != nullptr) {
                const auto &menu = class_menu_item_info;
                const auto question = inventory_browser::Question(menu);
                if (question.title && (form == MenuCommonInfo->how_much_form ||
                    (question.panel >= 0 && question.panel < 9 && form == MenuMesForm[question.panel]))) {
                    form = form->next;
                    continue;
                }
                if (form == menu.item_board_form && !menu_debug_flag) {
                    if (!inventory_browser::UseList(menu)) { form = form->next; continue; }
                    if (!inventory_browser::CommandsActive(menu)) inventory_browser::Draw(menu);
                    loaded_tex_no = -1;
                } else if (inventory_browser::Human(menu) && form == menu.view_form[menu.sub_view]) {
                    // Move the retail status art together with its name, leaving bait,
                    // model anchors and animation coordinates in their original space.
                    const auto statusOffset = ItemStatusOffset();
                    const auto moveStatus = [&](int sign) {
                        for (const char *key : {"hpbgfil","hp_bar","hpbar","hp0","slu0","hp1","DEF","\x8f\x82"})
                            if (auto *part = form->GetPartInfo(key)) {
                                part->x += sign * statusOffset.x;
                                part->y += sign * statusOffset.y;
                            }
                    };
                    if (menu.sub_menu == MENU_ITEM_SUB_MENU_NONE && menu.mode != MENU_ASK_MODE_CLOSE) {
                        const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
                        int x{}, y{};
                        form->GetPutPosXY("name", x, y);
                        x += statusOffset.x + std::lround(menuworld::ItemRegionShift(menuworld::ItemRegion::Equipment));
                        y += statusOffset.y;
                        const bool wide = statusOffset.x == 49;
                        inventory_browser::BagFrame({x-(wide ? 30 : 20),y-10,wide ? 237 : 211,69});
                        if (wide && menu.key_arg_no != ITEM_MENU_PANEL_BAG && !menu.viewing_weapon) {
                            PlanText(options::ButtonName("l2", ConfigGet()),x-18,y+5,16,10,true);
                            PlanText(options::ButtonName("r2", ConfigGet()),x+182,y+5,16,10,true);
                        }
                    }
                    moveStatus(1);
                    form->MenuFormDraw(loaded_tex_no);
                    moveStatus(-1);
                    // Equipment belongs beneath the modal fade and the Spectrumise preview.
                    inventory_browser::DrawEquipment(menu);
                    loaded_tex_no = -1;
                } else if ((form != MenuCommonInfo->cursor_form && form != MenuCommonInfo->waku_form) ||
                           (menu.key_arg_no != ITEM_MENU_PANEL_BAG && !inventory_browser::EquipmentFocus(menu)) ||
                           menu_debug_flag) {
                    form->MenuFormDraw(loaded_tex_no);
                }

                if (!effect_drawn && strcmp(form->name, "poly_chr0") == 0) {
                    DrawBuildUpInfoEffect();
                    loaded_tex_no = -1;
                    effect_drawn = 1;
                }

                form = form->next;

                if (form == nullptr) {
                    break;
                }
            }

            {
                // A projected bone has already been placed on screen. Don't spread
                // its particles to the left/right like the two inventory panels.
                std::optional<gfx::UiAnchorScope> projected;
                if (CMenuItemInfoPt->mode == MENU_ASK_MODE_FUSION && SpectolFusionTargetChara &&
                    CMenuItemInfoPt->key_arg_no != ITEM_MENU_PANEL_BAG)
                    projected.emplace(gfx::UiAnchor{.layer = gfx::UiLayer::Menu});
                MenuEffect[0]->Draw();
                MenuEffect[1]->Draw();
            }
            mgCTextureManager *tex_manager = &mgTexManager;

            if (CMenuItemInfoPt->build_up_chara != nullptr) {
                tex_manager->ReloadTexture(CMenuItemInfoPt->tex_block[2], (sceVif1Packet *) nullptr);
                CMenuItemInfoPt->build_up_chara->DrawDirect();
            }

            MenuRepairMan->Draw();

            if (MenuLevelUpMan.IsRun() && MenuLevelUpMan.label_tex != nullptr) {
                tex_manager->ReloadTexture(MenuLevelUpMan.label_tex->block, (sceVif1Packet *) nullptr);
                MenuLevelUpMan.Draw();
            }

            if (StepFishBoiledEffect()) {
                tex_manager->ReloadTexture(MenuLevelUpMan.label_tex->block, (sceVif1Packet *) nullptr);
                DrawFishBoiledEffect();
            }

            if (menu_debug_flag != 0) {
                MenuItemDebugDraw();
            }

            if (TrushMesWindowFlag != 0) {
                DrawTrushMenuMessage();
            }

            break;
        }
        case MENU_ITEM_SUB_MENU_AQUARIUM:
            MenuAquaDraw();
            break;
        case MENU_ITEM_SUB_MENU_MONSTER_BOX:
            MenuMonsterBoxDraw();
            break;
        case MENU_ITEM_SUB_MENU_NAME_REGIST:
            NameRegistDraw();
            break;
        case MENU_ITEM_SUB_MENU_QUEST_LIST:
        case MENU_ITEM_SUB_MENU_SCOOP_MEMO:
            MenuNPCQuestViewDraw();
            break;
        case MENU_ITEM_SUB_MENU_MONSTER_BOOK:
            MonsterBookDraw();
            break;
    }
}

int MenuItemInitCore(mgCMemory *stack, int *tex_block, int mode) {
    if (stack == nullptr) {
        throw std::invalid_argument("inventory menu requires a workspace");
    }
    if (stack->lock != 0 || dc2::memory::RemainingBytes(*stack).size() / sizeof(u_long128) <= 0x80) {
        throw std::length_error("inventory menu workspace is too small");
    }
    FxScriptManPauseFlag = false;
    u_long128 *buffer = stack->stack;
    if (stack->Alloc(0x80) == nullptr ||
        !MenuItemBGDataMemory.stShareBuffer(*stack, std::span(buffer, static_cast<std::size_t>(stack->stack_used)))) {
        throw std::length_error("inventory background workspace is unavailable");
    }
    u_int    *pack = reinterpret_cast<u_int *>(buffer);
    mgCMemory work;
    ShareItemWorkspace(work, stack);
    CMenuItemInfoPt = &class_menu_item_info;
    CMenuItemInfoPt->Initialize();
    CMenuItemInfoPt->SetTexBlock(tex_block);

    if (GetNowLoopNo() == LOOP_DUNGEON) {
        if (MenuMainScene == nullptr) {
            throw std::invalid_argument("dungeon inventory requires its scene");
        }
        MenuMainScene->AssignStack(5);
        mgCMemory *scene_stack = MenuMainScene->GetStack(5);
        ShareItemWorkspace(MainCharaReadStack, scene_stack);
    }

    MenuWeaponEnvSetListNo = -1;
    MenuWeaponEnvSetChara = nullptr;
    int   script_size = {};
    char *layout = reinterpret_cast<char *>(AssetDirectoryRead(pack, "item.cfg.json", &script_size));
    MenuDataAnalyze(layout, script_size, &work);
    CMenuItemInfoPt->script = reinterpret_cast<char *>(AssetDirectoryRead(pack, "item_com.cfg.json", &CMenuItemInfoPt->script_size));
    ShareItemWorkspace(MenuItemMainMemory, &work);
    CMenuItemInfoPt->MenuModeMalloc(&MenuItemMainMemory);
    MenuPosData->GetEtcTbl2Value("camref", CMenuItemInfoPt->camera_ref, 3);
    MenuPosData->GetEtcTbl2Value("campos", CMenuItemInfoPt->camera_pos, 3);
    CMenuItemInfoPt->AttachFormInfo();
    AttachMessageForm();
    CMenuItemInfoPt->ExeScript("ITEMINIT");
    CMenuItemInfoPt->EnterDataMenu(pack);
    MenuCommonInfo->SetWakuMoveMethod(0);
    MenuCommonInfo->key_enable = true;
    MenuCommonInfo->CursorFadeIn(1.0f, 0);
    CMenuItemInfoPt->ExeScript("MSGINIT");
    int chara_no = CMenuItemInfoPt->GetActiveCharaNo();
    CMenuItemInfoPt->equipped_model_no = -1;

    if (chara_no < 2) {
        CMenuItemInfoPt->equipped_model_no = MenuUserParam.chara[chara_no]->equip[0].GetModelNo();
    }

    MenuLoadInfo.town_model = false;

    if (GetMenuLoopType() == MENU_LOOP_TOWN) {
        MenuLoadInfo.town_model = true;
        CMenuItemInfoPt->equipped_model_no = -1;
    }

    MenuLoadInfo.mode = MENU_LOAD_MODE_MENU;
    MenuLoadInfo.load_phase = 0;
    MenuLoadInfo.request_phase = -1;
    MenuLoadInfo.update_scene = true;
    MenuLoadInfo.load_all = true;
    s8 view_mode = menuitem_initviewtbl[chara_no];
    CMenuItemInfoPt->view_mode = view_mode;
    CMenuItemInfoPt->active_chara_view_mode = view_mode;
    CMenuItemInfoPt->key_arg_no = ITEM_MENU_PANEL_BAG;
    MenuCommonInfo->cursor = 0;
    CheckEnableHaveItemNum();

    if (0 <= chara_no && chara_no < 2) {
        CMenuItemInfoPt->sub_view = chara_no;
    }

    if (chara_no == USER_CHARA_ROBO) {
        Robo_Sound_ID_Save = MenuMainScene->GetCharacter(0)->sound_info.se_bank;
    }

    CMenuItemInfoPt->SetEquipListNo(chara_no);

    if (chara_no == USER_CHARA_ROBO) {
        CMenuItemInfoPt->load_weapon_no = MenuUserParam.robo->parts[0].item_no;
    }

    if (chara_no == USER_CHARA_MAX || chara_no == USER_CHARA_MONICA) {
        CMenuItemInfoPt->load_weapon_no = MenuUserParam.chara[chara_no]->equip[1].item_no;
    }

    CMenuItemInfoPt->CheckLoadInfo(chara_no);
    MenuMemoryAdjust(&MenuItemMemory, &MenuCharaLoadStack, MenuActionCharaBuffer, chara_no);
    StartReadBG();
    CMenuItemInfoPt->ModelReadStart(CMenuItemInfoPt->view_mode, 1, 0);
    MenuCamInit(1.0f);
    MenuItem_ItemBoardTopSelect = 0;

    if (CursorSaveOptionState()) {
        MenuItem_ItemBoardTopSelect = MenuSystemDataPtr->item_board_select;
    }

    MenuItemBoardTotalNum = GetNowBagMax(ITEM_BOARD_MAIN);
    int trush = CheckTrushMenu();

    if (trush) {
        MenuItemBoardTotalNum = GetNowBagMax(ITEM_BOARD_ALL);
        MenuItem_ItemBoardTopSelect = GetNowBagMax(ITEM_BOARD_MAIN);
    }

    MenuItem_ItemBoardTopSelect = std::clamp<int>(MenuItem_ItemBoardTopSelect, 0, std::max(0, MenuItemBoardTotalNum - 1));

    if (chara_no == USER_CHARA_ROBO && !trush && menu_debug_flag == 0) {
        CMenuItemInfoPt->key_arg_no = ITEM_MENU_PANEL_RIDEPOD_PARTS;
        MenuCommonInfo->cursor = 1;
        if (CursorSaveOptionState() && MenuSystemDataPtr->item_key_arg_no == ITEM_MENU_PANEL_RIDEPOD_PARTS) {
            MenuCommonInfo->cursor = std::clamp<int>(MenuSystemDataPtr->item_cursor, 0, RidepodRowCount - 1);
        }
        MenuCommonInfo->top_line = 0;
    } else {
        MenuCommonInfo->cursor = MenuItem_ItemBoardTopSelect;
        MenuCommonInfo->top_line = 0;
    }
    itemmenu_chr_rotflag = true;

    if (!trush) {
        CMenuItemInfoPt->FadeInMenu(1, 0.0f);
    }

    MenuMainFrameModeSet(MENU_MAIN_FRAME_SLIDE_LEFT, true);
    SetSpectolInfo(nullptr, nullptr);
    BuildUpWeaponInfo.weapon = &MenuUserParam.chara[0]->equip[1];
    MenuWeaponStatusInfoFormSet(nullptr, nullptr);
    BuildUpWeaponInfo.mode = 0;
    BuildUpWeaponInfo.select_num = 0;
    BuildUpWeaponInfo.monster_mode = 0;
    InitFishBoiledEffect(nullptr, nullptr);

    if (!MenuUserParam.chara[0]->equip[CHARA_EQUIP_MELEE].IsFishingRod()) {
        SetFishingGamePreEquip(nullptr);
    }

    SetModeMenuDrawItemBoard(MENU_ITEM_BOARD_BAG);
    return 1;
}

// The item ids that CItemSelect::CheckUse reads after the request's use flag.
constexpr std::size_t kRequestIdMax = 10;
// MENU_INIT_ARG::end_code of the item picker's choice, which retail spells only as a number.
constexpr int kItemChosen = 7;

// Parts of the Item page's quick slots (the frame, icons, counts and cursor anchors), which the town and dungeon
// menus move toward the top of the screen.
constexpr std::array kQuickSlotNames = {"itemfrm", "item0", "item1", "item2", "item0num", "item1num",
                                        "item2num", "c_i0", "c_i1", "c_i2"};
// Logical pixels the quick slots move up.
constexpr float kQuickSlotLift = 20.0f;

// A quick slot part with the y retail last gave it, so a lift applies once however often the page is initialised.
struct QuickSlotPart {
    MENUFORMPARTS_TYPE *part = nullptr;
    float               retail_y = 0.0f;
    float               lifted_y = 0.0f;
};

std::array<QuickSlotPart, kQuickSlotNames.size()> quick_slot_parts{};

// Sets each quick slot part to its retail y, or to that y lifted when the page is the main menu's.
void SetQuickSlotLift(CMenuItemInfo &menu, bool lift) {
    CMenuPosDataForm *form = menu.view_form[0];
    if (form == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < kQuickSlotNames.size(); ++i) {
        MENUFORMPARTS_TYPE *part = form->GetPartInfo(const_cast<char *>(kQuickSlotNames[i]));
        if (part == nullptr) {
            continue;
        }
        QuickSlotPart &entry = quick_slot_parts[i];
        // A part whose y is not the last one lifted was rewritten by retail's init, so that y is the retail position.
        if (entry.part != part || part->y != entry.lifted_y) {
            entry = {part, part->y, part->y};
        }
        part->y = lift ? entry.retail_y - kQuickSlotLift : entry.retail_y;
        entry.lifted_y = part->y;
    }
}

} // namespace

int PortEventItemPlace(std::span<const int> param, std::span<CGameDataUsed> bag) {
    if (param.empty()) {
        return -1;
    }
    // param[0] says whether the chosen item is used up; the requested ids follow, ended by one that is not positive.
    const auto ids = param.subspan(1, std::min(kRequestIdMax, param.size() - 1));
    const auto end = std::ranges::find_if(ids, [](int id) { return id <= 0; });
    if (end - ids.begin() != 1) {
        return -1;
    }
    const int  wanted = ids.front();
    const auto found = std::ranges::find_if(bag, [wanted](CGameDataUsed &place) {
        // CItemSelect::SetPtrList leaves fitted Spectols and boiled items out of the picker.
        return place.item_no == wanted && place.GetSpectolNo() <= 0 && place.used_type != USED_ITEM_TYPE_BOILED;
    });
    return found == bag.end() ? -1 : static_cast<int>(found - bag.begin());
}

// With game.auto_use_event_item, an event that asks for one item the bag holds is handed it as if the picker had
// chosen it, and the picker never opens: MenuItemSelectKey then ends the menu at once.
void MenuItemSelectInit(mgCMemory *stack, int *tex_block, int mode) {
    if (stack == nullptr) {
        throw std::invalid_argument("inventory item selector requires a workspace");
    }
    const std::span<CGameDataUsed> bag(MenuUserParam.used_data, MENU_BAG_PLACE_MAX);
    const bool                     automatic = mode == MENU_OPEN_USE_ITEM && ConfigGet().auto_use_event_item;
    const int                      place = automatic ? PortEventItemPlace(MenuArg.param, bag) : -1;
    if (place < 0) {
        MenuItemSelectInitCore(stack, tex_block, mode);
        return;
    }

    ShareItemWorkspace(MenuItemMainMemory, stack);
    ItemSelectPtr = nullptr;
    CGameDataUsed &item = bag[static_cast<std::size_t>(place)];
    MenuArg.end_code = kItemChosen;
    MenuArg.result[0] = item.item_no;
    MenuArg.result[1] = GetSameAdrressUserData(&item, 0);
    MenuArg.result[2] = 0;
    MenuArg.result[3] = 0;
    if (MenuArg.param[0] == 1) {
        item.DeleteNum(1);
    }
}

void MenuItemSelectDraw() {
    if (ItemSelectPtr != nullptr) {
        MenuItemSelectDrawCore();
    }
}

void MenuItemDraw() {
    const menuworld::ItemDrawScope scope;
    MenuItemDrawCore();
    if (inventory_browser::Ridepod(class_menu_item_info)) inventory_browser::DrawEquipment(class_menu_item_info);
    inventory_browser::DrawCommands(class_menu_item_info);
    inventory_browser::DrawQuestion(class_menu_item_info);
    if (class_menu_item_info.mode == MENU_ASK_MODE_NONE) {
        const auto mouse = MenuMouseDisplaySample();
        auto *item = inventory_browser::DragItem(class_menu_item_info);
        if (item && item->item_no > 0 && mouse.pointing) {
            const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
            inventory_browser::StoredIcon(*item, mgRect<float>(mouse.x - 12, mouse.y - 15, 24, 30));
        }
    }
}

int MenuItemInit(mgCMemory *stack, int *tex_block, int mode) {
    inventory_browser::OpenList();
    const int  result = MenuItemInitCore(stack, tex_block, mode);
    const bool main_menu = MenuCommonInfo->open_type == MENU_OPEN_MAIN_TOWN || MenuCommonInfo->open_type == MENU_OPEN_MAIN_DUNGEON;
    SetQuickSlotLift(class_menu_item_info, main_menu);
    return result;
}
