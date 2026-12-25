#include "common.h"
#include "mw_runtime.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "actionchara.hpp"
#include "automap.hpp"
#include "cameracontrol.hpp"
#include "dng_debug.hpp"
#include "dng_effect.hpp"
#include "dng_main.hpp"
#include "dng_status.hpp"
#include "object/dun/dng_hud_layout.hpp"
#include "ui/hud_anchor.hpp"
#include "effscript.hpp"
#include "event.hpp"
#include "event_func.hpp"
#include "font.hpp"
#include "gfx/gfx.hpp"
#include "mainloop.hpp"
#include "maintex.hpp"
#include "mapload.hpp"
#include "menucommon.hpp"
#include "mg_drawenv.hpp"
#include "mg_drawprim.hpp"
#include "mg_math.hpp"
#include "mg_tanime.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "monster.hpp"
#include "prespr.hpp"
#include "savedatadungeon.hpp"
#include "sceneevent.hpp"
#include "scenesnd.hpp"
#include "snd_seseq.hpp"
#include "subgame.hpp"
#include "text/menu_label.hpp"
#include "userdata.hpp"

/**
 *
 * Angle of the rotating active item cursor, in radians.
 *
 */
static float cur_ang_1005;

/**
 *
 * Whether cur_ang_1005 has been given its starting angle.
 *
 */
static s8 init_1006;

/**
 *
 * Phase of the low-gauge flash on the main characters' status board.
 *
 */
static float palanim_1023;

/**
 *
 * Whether palanim_1023 has been given its starting phase.
 *
 */
static s8 init_1024;

/**
 *
 * Phase of the low-gauge flash on the robot's status board.
 *
 */
static float palanim_1222;

/**
 *
 * Whether palanim_1222 has been given its starting phase.
 *
 */
static s8 init_1223;

namespace {

bool DrawStatusGlyph(CPreSprite &sprite, int x, int y, int height, char glyph) {
    return dc2::text::DrawGaugeGlyph(sprite, {static_cast<float>(x), static_cast<float>(y), 12.0f,
                                            static_cast<float>(height)}, glyph);
}

void DrawStatusSeparator(CPreSprite &sprite, int x, int y) {
    if (!DrawStatusGlyph(sprite, x, y, 12, '/')) {
        sprite.SetIRect(x, y, 12, 12, 0x78, 0xE8);
    }
}

} // namespace

void PrintV(int x, int y, int value, mgCTexture *texture, mgRect<int> rect, int digit_count,
            int right_align, int spacing, SP_RGBA *color) {
    int digits[6];

    int divisor = 1;
    int i = {};
    int shown = {};
    int j = {};
    int k = {};
    digits[0] = -1;
    digits[1] = -1;
    digits[2] = -1;
    digits[3] = -1;
    digits[4] = -1;
    digits[5] = -1;

    for (j = 0; j < digit_count - 1; j++) {
        divisor *= 10;
    }

    for (k = digit_count - 1; k >= 0; k--) {
        int digit = value / divisor;
        digits[k] = digit;
        value -= digit * divisor;
        divisor /= 10;
    }

    shown = digit_count;

    for (i = digit_count - 1; i > 0; i--) {
        if (digits[i] != 0) {
            break;
        }

        shown--;
    }

    CPreSprite sprite;
    CPreSprite spare;
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Texture(texture);

    if (color != nullptr) {
        sprite.Color(color->r, color->g, color->b, color->a);
    } else {
        sprite.Color(0x80, 0x80, 0x80, 0x80);
    }

    if (spacing < 0) {
        spacing = rect.right;
    }

    if (right_align != 0) {
        x += spacing * (digit_count - shown);
    }

    const bool status_digits = texture != nullptr && texture == TEX_SystenFrame && rect.left == 0 &&
                               rect.top == 0xE8 && rect.right == 12;
    for (shown--; shown >= 0; shown--) {
        const int digit = digits[shown];
        if (!status_digits || digit < 0 || digit > 9 ||
            !DrawStatusGlyph(sprite, x, y, rect.bottom + 1, static_cast<char>('0' + digit))) {
            sprite.SetIRect(x, y, rect.right, rect.bottom + 1, rect.left + rect.right * digit, rect.top);
        }
        x += spacing;
    }

    sprite.End();
}

void DrawDrumCounter(int x, int y, int value) {
    int digit[6];
    int index = {};

    index = 0;
    digit[index] = 0;
    digit[1] = 0;
    digit[2] = 0;
    digit[3] = 0;
    digit[4] = 0;
    digit[5] = 0;
    value -= (digit[index] = value / 10000) * 10000;
    value -= (digit[1] = value / 1000) * 1000;
    value -= (digit[2] = value / 100) * 100;
    value -= (digit[3] = value / 10) * 10;
    digit[4] = value;

    CPreSprite sprite[2];
    sprite[0].Initialize(nullptr, nullptr);
    sprite[0].Preset2D();
    sprite[0].Begin(MG_PRIM_SPRITE);
    sprite[0].Texture(TEX_SystenFrame);
    sprite[0].Color(0x80, 0x80, 0x80, 0x80);

    for (index = 0; index < 5; index++) {
        if (digit[index] < 0 || digit[index] > 9 ||
            !DrawStatusGlyph(sprite[0], x, y, 12, static_cast<char>('0' + digit[index]))) {
            sprite[0].SetIRect(x, y, 12, 12, digit[index] * 12, 0xE8);
        }
        x += 15;
    }

    sprite[0].End();
}

/**
 *
 * Draws the rotating highlight around the active item slot with its fade alpha.
 *
 */
void DrawActiveItemCursor(int x, int y, float alpha) {
    CPreSprite sprite;
    CPreSprite spare;
    float      corner[4];
    float      u = {};
    float      v = {};
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Bilinear(1);
    sprite.Begin(MG_PRIM_TRIANGLE);
    sprite.Texture(TEX_SystenFrame);
    sprite.SetAlphaBlend(MG_ALPHA_BLEND_ADD);
    sprite.Color(0x80, 0x80, 0x80, fptosi(128.0f * alpha));

    if (!init_1006) {
        cur_ang_1005 = -PI;
        init_1006 = true;
    }

    cur_ang_1005 += DEG_TO_RAD;

    if (!(cur_ang_1005 <= PI)) {
        cur_ang_1005 -= 8.0f * PI;
    }

    v = -28.0f;
    u = v;
    corner[0] = x + (u * sinf(cur_ang_1005) - v * cosf(cur_ang_1005));
    corner[1] = y + (v * sinf(cur_ang_1005) + u * cosf(cur_ang_1005));
    sprite.TextureCrd(0x84, 0xCA);
    sprite.Vertex(corner);
    v += 55.0f;
    corner[0] = x + (u * sinf(cur_ang_1005) - v * cosf(cur_ang_1005));
    corner[1] = y + (v * sinf(cur_ang_1005) + u * cosf(cur_ang_1005));
    sprite.TextureCrd(0xB9, 0xCA);
    sprite.Vertex(corner);
    v -= 55.0f;
    u += 55.0f;
    corner[0] = x + (u * sinf(cur_ang_1005) - v * cosf(cur_ang_1005));
    corner[1] = y + (v * sinf(cur_ang_1005) + u * cosf(cur_ang_1005));
    sprite.TextureCrd(0x84, 0xFF);
    sprite.Vertex(corner);
    v += 55.0f;
    u -= 55.0f;
    corner[0] = x + (u * sinf(cur_ang_1005) - v * cosf(cur_ang_1005));
    corner[1] = y + (v * sinf(cur_ang_1005) + u * cosf(cur_ang_1005));
    sprite.TextureCrd(0xB9, 0xCA);
    sprite.Vertex(corner);
    v -= 55.0f;
    u += 55.0f;
    corner[0] = x + (u * sinf(cur_ang_1005) - v * cosf(cur_ang_1005));
    corner[1] = y + (v * sinf(cur_ang_1005) + u * cosf(cur_ang_1005));
    sprite.TextureCrd(0x84, 0xFF);
    sprite.Vertex(corner);
    v += 55.0f;
    corner[0] = x + (u * sinf(cur_ang_1005) - v * cosf(cur_ang_1005));
    corner[1] = y + (v * sinf(cur_ang_1005) + u * cosf(cur_ang_1005));
    sprite.TextureCrd(0xB9, 0xFF);
    sprite.Vertex(corner);
    sprite.End();
}

void DrawMainUnitStatusBord(float rate) {
    SP_RGBA           color{};
    CActionChara     *character = {};
    CBattleCharaInfo *info = {};
    CGameDataUsed    *active_items = {};
    int               hp_max = {};
    int               hp_now = {};
    int               whp[2];
    int               second_whp[2];
    int               weapon_abs[2];
    int               second_abs[2];
    int               event_running = {};
    float             hp_rate = {};
    float             whp_rate[2];
    float             flash[1];
    int               index = {};
    int               item_x = {};
    int               charge_max = {};
    int               element = {};
    int               charge_now = {};
    int               status_attr = {};
    int               status_x = {};
    int               width = {};
    int               top_right = {};
    int               bottom_right = {};
    int               red = {};
    int               green = {};
    int               blue = {};
    int               pulse = {};
    int               gauge_left = {};
    int               gauge_right = {};
    int               number_x = {};
    int               weapon_no = {};
    int               second_weapon_no = {};

    color.r = 0x80;
    color.g = 0x80;
    color.b = 0x80;
    color.a = 0x80;
    const auto board = dc2::ui::HumanHud(rate, SubGameRunning() != 0);
    const auto &hp = board.health;
    const auto &items = board.items;
    const int weapon_x = board.primary.x;
    const int weapon_y = board.primary.y;
    const auto &second = board.secondary;

    event_running = false;
    character = static_cast<CActionChara *>(DngMainScene->GetCharacter(0));

    if (character != nullptr) {
        event_running = character->CheckRunEvent();
    }

    info = GetBattleCharaInfo();
    hp_max = info->GetMaxHp_i();
    hp_now = info->GetNowHp_i();
    info->GetNowWhp(0, whp);
    info->GetNowWhp(1, second_whp);
    hp_rate = static_cast<float>(hp_now) / static_cast<float>(hp_max);
    whp_rate[0] = static_cast<float>(whp[0]) / static_cast<float>(whp[1]);
    whp_rate[1] = static_cast<float>(second_whp[0]) / static_cast<float>(second_whp[1]);

    if (!init_1024) {
        palanim_1023 = 0.0f;
        init_1024 = true;
    }

    palanim_1023 += PI / 16.0f;

    if (!(palanim_1023 <= 0.0f)) {
        palanim_1023 -= PI;
    }

    flash[0] = sinf(palanim_1023);

    CPreSprite sprite;
    CPreSprite spare;
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Bilinear(0);
    sprite.Texture(TEX_SystenFrame);
    sprite.Color(0x80, 0x80, 0x80, 0x80);
    sprite.SetIRect(hp.x, hp.y, hp.w, hp.h, 0, 0x8C);
    DrawStatusSeparator(sprite, hp.x + 188, hp.y + 14);
    sprite.SetIRect(items.x, items.y, items.w, items.h, 0xEC, 0);
    active_items = info->GetActiveItemInfo(0);
    sprite.Texture(TEX_DummyIcon1);

    if (active_items[0].GetNum() > 0) {
        sprite.SetIStretch(items.x + 6, items.y + 2, 28, 35, 0, 0, 31, 31);
    }

    if (active_items[1].GetNum() > 0) {
        sprite.SetIStretch(items.x + 48, items.y + 2, 28, 35, 32, 0, 31, 31);
    }

    if (active_items[2].GetNum() > 0) {
        sprite.SetIStretch(items.x + 90, items.y + 2, 28, 35, 0, 32, 31, 31);
    }

    sprite.End();

    if (event_running != 0) {
        DngStatus.cursor_fade += 0.16666667f;

        if (DngStatus.cursor_fade >= 1.0f) {
            DngStatus.cursor_fade = 1.0f;
        }
    } else {
        DngStatus.cursor_fade -= 0.33333334f;

        if (DngStatus.cursor_fade <= 0.0f) {
            DngStatus.cursor_fade = 0.0f;
        }
    }

    DrawActiveItemCursor(items.x + 20 + DngStatus.active_item * 42, items.y + 20, DngStatus.cursor_fade);

    for (index = 0, item_x = 0; index < 3; index++, active_items++, item_x += 41) {
        if (active_items->GetNum() > 1) {
            PrintV(items.x + 16 + item_x, items.y + 27, active_items->GetNum(), TEX_SystenFrame, mgRect<int>(0, 0xE8, 12, 12), 2, true, 10, nullptr);
        }
    }

    {
        const gfx::UiAnchorScope weapon_anchor(dc2::ui::HudAnchor(dc2::ui::Anchor::TopRight, true));
        charge_max = info->GetMagicSwordCounterMax();
        element = info->GetMagicSwordElem();
        charge_now = info->GetMagicSwordCounterNow();
        int charge_glyph[4][2] = {
            {218, 206},
            {228, 206},
            {218, 216},
            {228, 216}
        };

        sprite.Initialize(nullptr, nullptr);
        sprite.Preset2D();
        sprite.Begin(MG_PRIM_SPRITE);
        sprite.Texture(TEX_SystenFrame);
        sprite.Color(0x80, 0x80, 0x80, static_cast<int>(128.0f * rate));

        for (int i = 0; i < std::min(charge_max, 7); i++) {
            if (i < charge_now) {
                sprite.SetIRect(board.charges.x + 12 * i, board.charges.y, 10, 10,
                                charge_glyph[element][0], charge_glyph[element][1]);
            } else {
                sprite.SetIRect(board.charges.x + 12 * i, board.charges.y, 10, 10, 0xD0, 0xD8);
            }
        }

        sprite.End();
    }
    status_attr = info->GetAttr();
    int status_mask[7] = {CHARA_STATUS_POISON, CHARA_STATUS_SLOW, CHARA_STATUS_STOP, CHARA_STATUS_CURSE, CHARA_STATUS_POWER, CHARA_STATUS_STONE, CHARA_STATUS_DRY};
    s16 status_glyph[7][2] = {
        {0,  0 },
        {24, 24},
        {0,  24},
        {48, 0 },
        {24, 0 },
        {48, 24},
        {72, 0 }
    };

    if (status_attr != 0) {
        status_x = board.status.x;
        sprite.Initialize(nullptr, nullptr);
        sprite.Preset2D();
        sprite.Begin(MG_PRIM_SPRITE);
        sprite.Texture(TEX_StatusIcon);
        sprite.Color(0x80, 0x80, 0x80, static_cast<int>(128.0f * rate));

        for (int i = 0; i < 7; i++) {
            if (status_attr & status_mask[i]) {
                sprite.SetIRect(status_x, board.status.y, 24, 24, status_glyph[i][0], status_glyph[i][1]);
                status_x += 26;
            }
        }

        sprite.End();
    }

    width = static_cast<int>(171.0f * hp_rate);
    red = 0x80;
    green = 0x80;
    blue = 0x80;

    if (hp_rate < 0.2f) {
        pulse = static_cast<int>(-64.0f * flash[0]);
        red += pulse;
        green -= pulse;
        blue -= pulse;
    }

    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_TRIANGLE_STRIP);
    sprite.Texture(TEX_SystenFrame);
    sprite.Color(red, green, blue, 0x80);

    if (hp_now > 0) {
        top_right = width + hp.x + 21;
        bottom_right = top_right;

        if (top_right < hp.x + 26) {
            top_right = hp.x + 26;
        }

        if (bottom_right > hp.x + 187) {
            bottom_right = hp.x + 187;
        }

        sprite.TextureCrd(0x46, 0xA2);
        sprite.Vertex(hp.x + 26, hp.y + 6, 0);
        sprite.TextureCrd(0x4E, 0xA2);
        sprite.Vertex(top_right, hp.y + 6, 0);
        sprite.TextureCrd(0x46, 0xA7);
        sprite.Vertex(hp.x + 21, hp.y + 11, 0);
        sprite.TextureCrd(0x4E, 0xA7);
        sprite.Vertex(bottom_right, hp.y + 11, 0);
    }

    sprite.End();
    PrintV(hp.x + 137, hp.y + 14, hp_now, TEX_SystenFrame, mgRect<int>(0, 0xE8, 12, 12), 5, true, 10, nullptr);
    PrintV(hp.x + 197, hp.y + 14, hp_max, TEX_SystenFrame, mgRect<int>(0, 0xE8, 12, 12), 5, false, 10, nullptr);
    const gfx::UiAnchorScope weapon_anchor(dc2::ui::HudAnchor(dc2::ui::Anchor::TopRight, true));
    weapon_no = info->equip[0].item_no;
    second_weapon_no = info->equip[1].item_no;

    if (whp_rate[0] < 0.2f) {
        if (whp[0] <= 0) {
            pulse = static_cast<int>(-64.0f * flash[0]);
            color.r = pulse + 0x80;
            color.g = 0x80 - pulse;
            color.b = 0x80 - pulse;
            color.a = 0x80;
        } else {
            pulse = static_cast<int>(-64.0f * flash[0]);
            color.r = 0x80 - pulse;
            color.g = 0x80 - pulse;
            color.b = 0x80 - pulse;
            color.a = 0x80;
        }
    } else {
        color.r = 0x80;
        color.g = 0x80;
        color.b = 0x80;
        color.a = 0x80;
    }

    sprite.Preset2D();
    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Color(color.r, color.g, color.b, color.a);
    sprite.SetIRect(weapon_x, weapon_y, board.primary.w, board.primary.h, 0xEC, 0x2E);
    DrawStatusSeparator(sprite, weapon_x + 64, weapon_y + 19);

    if (weapon_no > 0) {
        sprite.Texture(TEX_DummyIcon2);
        sprite.SetIStretch(weapon_x + 4, weapon_y + 10, 28, 35, 0, 0, 31, 31);
        sprite.Texture(TEX_SystenFrame);

        if (whp[0] <= 0) {
            sprite.SetIRect(weapon_x + 20, weapon_y + 28, 14, 16, 0x50, 0xBA);
        }
    }

    sprite.End();
    number_x = weapon_x + 76;
    PrintV(number_x - 61, weapon_y + 19, whp[0], TEX_SystenFrame, mgRect<int>(0, 0xE8, 12, 12), 5, true, 10, &color);
    PrintV(number_x - 4, weapon_y + 19, whp[1], TEX_SystenFrame, mgRect<int>(0, 0xE8, 12, 12), 5, false, 10, &color);
    width = static_cast<int>(95.0f * whp_rate[0]);
    gauge_left = weapon_x + 36;
    gauge_right = gauge_left + width;
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_TRIANGLE_STRIP);
    sprite.Color(0x80, 0x80, 0x80, 0x80);
    sprite.TextureCrd(0x46, 0xB2);
    sprite.Vertex(gauge_left, weapon_y + 5, 0);
    sprite.TextureCrd(0x4E, 0xB2);
    sprite.Vertex(gauge_right, weapon_y + 5, 0);
    sprite.TextureCrd(0x46, 0xB6);
    sprite.Vertex(gauge_left, weapon_y + 9, 0);
    sprite.TextureCrd(0x4E, 0xB6);
    sprite.Vertex(gauge_right, weapon_y + 9, 0);
    sprite.End();
    info->GetNowAbs(0, weapon_abs);
    width = static_cast<int>(95.0f * (static_cast<float>(weapon_abs[0]) / static_cast<float>(weapon_abs[1])));
    gauge_left = weapon_x + 38;
    gauge_right = gauge_left + width;
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_TRIANGLE_STRIP);
    sprite.TextureCrd(0x46, 0xB6);
    sprite.Vertex(gauge_left, weapon_y + 10, 0);
    sprite.TextureCrd(0x4E, 0xB6);
    sprite.Vertex(gauge_right, weapon_y + 10, 0);
    sprite.TextureCrd(0x46, 0xBA);
    sprite.Vertex(gauge_left, weapon_y + 13, 0);
    sprite.TextureCrd(0x4E, 0xBA);
    sprite.Vertex(gauge_right, weapon_y + 13, 0);
    sprite.End();

    if (whp_rate[1] < 0.2f) {
        if (second_whp[0] <= 0) {
            pulse = static_cast<int>(-64.0f * flash[0]);
            color.r = pulse + 0x80;
            color.g = 0x80 - pulse;
            color.b = 0x80 - pulse;
            color.a = 0x80;
        } else {
            pulse = static_cast<int>(-64.0f * flash[0]);
            color.r = 0x80 - pulse;
            color.g = 0x80 - pulse;
            color.b = 0x80 - pulse;
            color.a = 0x80;
        }
    } else {
        color.r = 0x80;
        color.g = 0x80;
        color.b = 0x80;
        color.a = 0x80;
    }

    sprite.Preset2D();
    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Color(color.r, color.g, color.b, color.a);
    sprite.SetIRect(second.x, second.y, second.w, second.h, 0xEC, 0x60);
    DrawStatusSeparator(sprite, second.x + 71, second.y + 19);

    if (second_weapon_no > 0) {
        sprite.Texture(TEX_DummyIcon2);
        sprite.SetIStretch(second.x + 112, second.y + 1, 28, 35, 32, 0, 31, 31);
        sprite.Texture(TEX_SystenFrame);

        if (second_whp[0] <= 0) {
            sprite.SetIRect(second.x + 128, second.y + 19, 14, 16, 0x50, 0xBA);
        }
    }

    sprite.End();
    width = static_cast<int>(95.0f * whp_rate[1]);
    gauge_left = second.x + 16;
    gauge_right = gauge_left + width;
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_TRIANGLE_STRIP);
    sprite.TextureCrd(0x46, 0xB2);
    sprite.Vertex(gauge_left, second.y + 38, 0);
    sprite.TextureCrd(0x4E, 0xB2);
    sprite.Vertex(gauge_right, second.y + 38, 0);
    sprite.TextureCrd(0x46, 0xB6);
    sprite.Vertex(gauge_left, second.y + 42, 0);
    sprite.TextureCrd(0x4E, 0xB6);
    sprite.Vertex(gauge_right, second.y + 42, 0);
    sprite.End();
    info->GetNowAbs(1, second_abs);
    width = static_cast<int>(95.0f * (static_cast<float>(second_abs[0]) / static_cast<float>(second_abs[1])));
    gauge_left = second.x + 18;
    gauge_right = gauge_left + width;
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_TRIANGLE_STRIP);
    sprite.TextureCrd(0x46, 0xB6);
    sprite.Vertex(gauge_left, second.y + 43, 0);
    sprite.TextureCrd(0x4E, 0xB6);
    sprite.Vertex(gauge_right, second.y + 43, 0);
    sprite.TextureCrd(0x46, 0xBA);
    sprite.Vertex(gauge_left, second.y + 46, 0);
    sprite.TextureCrd(0x4E, 0xBA);
    sprite.Vertex(gauge_right, second.y + 46, 0);
    sprite.End();
    number_x = second.x + 84;
    PrintV(number_x - 61, second.y + 19, second_whp[0], TEX_SystenFrame, mgRect<int>(0, 0xE8, 12, 12), 5, true, 10, &color);
    PrintV(number_x - 4, second.y + 19, second_whp[1], TEX_SystenFrame, mgRect<int>(0, 0xE8, 12, 12), 5, false, 10, &color);

    if (rate < 1.0f || SubGameRunning() != 0) {
        return;
    }

    if (hp_rate < 0.3f) {
        WarningGage2.warning[0] = true;
    } else {
        WarningGage2.warning[0] = false;
    }

    if (whp_rate[0] < 0.2f) {
        WarningGage2.warning[1] = true;
    } else {
        WarningGage2.warning[1] = false;
    }

    if (whp_rate[1] < 0.2f) {
        WarningGage2.warning[2] = true;
    } else {
        WarningGage2.warning[2] = false;
    }

    WarningGage2.rate[0] = hp_rate;
    WarningGage2.rate[1] = whp_rate[0];
    WarningGage2.rate[2] = whp_rate[1];
    WarningGage2.layout = WARNING_GAGE_LAYOUT_MAIN;
}

void DrawRoboUnitStatusBord(float rate) {
    const gfx::UiAnchorScope cluster(dc2::ui::HudAnchor(dc2::ui::Anchor::TopLeft, true));
    int               color[4];
    CBattleCharaInfo *info = {};
    int               hp_max = {};
    int               hp_now = {};
    int               whp[2];
    int               abs[2];
    float             hp_rate[1];
    float             whp_rate = {};
    float             flash = {};
    int               pulse = {};
    int               width = {};
    int               top_right = {};
    int               bottom_right = {};

    color[0] = 0x80;
    color[1] = 0x80;
    color[2] = 0x80;
    color[3] = 0x80;
    const auto board = dc2::ui::RidepodHud(rate);
    const auto &fuel = board.fuel;
    const auto &arm = board.arm;
    const auto &exp = board.experience;
    info = GetBattleCharaInfo();
    hp_max = info->GetMaxHp_i();
    hp_now = info->GetNowHp_i();
    info->GetNowWhp(0, whp);
    hp_rate[0] = hp_max > 0 ? std::clamp(static_cast<float>(hp_now) / hp_max, 0.0f, 1.0f) : 0.0f;
    whp_rate = whp[1] > 0 ? std::clamp(static_cast<float>(whp[0]) / whp[1], 0.0f, 1.0f) : 0.0f;

    if (!init_1223) {
        palanim_1222 = 0.0f;
        init_1223 = true;
    }

    palanim_1222 += PI / 16.0f;

    if (!(palanim_1222 <= 0.0f)) {
        palanim_1222 -= PI;
    }

    flash = sinf(palanim_1222);

    if (whp_rate < 0.2f) {
        if (whp_rate <= 0.0f) {
            pulse = static_cast<int>(-64.0f * flash);
            color[0] = pulse + 0x80;
            color[1] = 0x80 - pulse;
            color[2] = 0x80 - pulse;
            color[3] = 0x80;
        } else {
            pulse = static_cast<int>(-64.0f * flash);
            color[0] = 0x80 - pulse;
            color[1] = 0x80 - pulse;
            color[2] = 0x80 - pulse;
            color[3] = 0x80;
        }
    } else {
        color[0] = 0x80;
        color[1] = 0x80;
        color[2] = 0x80;
        color[3] = 0x80;
    }

    CPreSprite sprite;
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Bilinear(0);
    sprite.Texture(TEX_SystenFrame);
    sprite.Color(0x80, 0x80, 0x80, 0x80);
    sprite.SetIRect(fuel.x + 170, fuel.y + 8, 42, 22, 0xC0, 0);
    sprite.SetIRect(fuel.x, fuel.y, 192, fuel.h, 0, 0);
    DrawStatusSeparator(sprite, fuel.x + 90, fuel.y + 20);
    sprite.Texture(TEX_DummyIcon2);
    sprite.Color(0x80, 0x80, 0x80, 0x80);
    sprite.SetIStretch(fuel.x + 6, fuel.y + 6, 28, 35, 0, 0, 31, 31);
    sprite.End();

    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Texture(TEX_SystenFrame);
    sprite.Color(0x80, 0x80, 0x80, 0x80);
    sprite.SetIRect(exp.x, exp.y, exp.w, exp.h, 0x120, 0x92);
    sprite.End();

    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Texture(TEX_SystenFrame);
    sprite.Color(color[0], color[1], color[2], 0x80);
    sprite.SetIRect(arm.x, arm.y, arm.w, 40, 0, 0x2A);
    DrawStatusSeparator(sprite, arm.x + 100, arm.y + 18);
    sprite.Texture(TEX_DummyIcon2);
    sprite.Color(color[0], color[1], color[2], 0x80);
    sprite.SetIStretch(arm.x + 140, arm.y + 6, 28, 35, 32, 0, 31, 31);
    sprite.End();
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_TRIANGLE_STRIP);
    sprite.Texture(TEX_SystenFrame);
    sprite.Color(0x80, 0x80, 0x80, 0x80);
    top_right = (width = static_cast<int>(141.0f * hp_rate[0])) + fuel.x + 42;
    bottom_right = top_right;
    int limit = fuel.x + 180;

    if (bottom_right > limit) {
        bottom_right = limit;
    }

    sprite.TextureCrd(0x50, 0xB4);
    sprite.Vertex(fuel.x + 46, fuel.y + 5, 0);
    sprite.TextureCrd(0x58, 0xB4);
    sprite.Vertex(top_right, fuel.y + 5, 0);
    sprite.TextureCrd(0x50, 0xB9);
    sprite.Vertex(fuel.x + 42, fuel.y + 9, 0);
    sprite.TextureCrd(0x58, 0xB9);
    sprite.Vertex(bottom_right, fuel.y + 9, 0);
    sprite.End();
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_TRIANGLE_STRIP);
    sprite.Texture(TEX_SystenFrame);
    sprite.Color(color[0], color[1], color[2], 0x80);
    top_right = static_cast<int>(107.0f * whp_rate) + arm.x + 17;
    sprite.TextureCrd(0x46, 0xB2);
    sprite.Vertex(arm.x + 17, arm.y + 8, 0);
    sprite.TextureCrd(0x4E, 0xB2);
    sprite.Vertex(top_right, arm.y + 8, 0);
    sprite.TextureCrd(0x46, 0xB6);
    sprite.Vertex(arm.x + 17, arm.y + 12, 0);
    sprite.TextureCrd(0x4E, 0xB6);
    sprite.Vertex(top_right, arm.y + 12, 0);
    sprite.End();
    int blue = (reinterpret_cast<SP_RGBA *>(&color[2]))->r;
    int green = (reinterpret_cast<SP_RGBA *>(&color[1]))->r;
    color[1] = green;
    color[2] = blue;
    color[3] = 0x80;
    mgRect<int> whp_now_glyph(0, 0xE8, 12, 12);
    PrintV(arm.x + 50, arm.y + 18, whp[0], TEX_SystenFrame, whp_now_glyph, 5, true, 10, reinterpret_cast<SP_RGBA *>(color));
    mgRect<int> whp_max_glyph(0, 0xE8, 12, 12);
    PrintV(arm.x + 110, arm.y + 18, whp[1], TEX_SystenFrame, whp_max_glyph, 5, false, 10, reinterpret_cast<SP_RGBA *>(color));
    color[0] = 0x80;
    color[1] = 0x80;
    color[2] = 0x80;
    color[3] = 0x80;
    mgRect<int> hp_now_glyph(0, 0xE8, 12, 12);
    PrintV(fuel.x + 40, fuel.y + 20, hp_now, TEX_SystenFrame, hp_now_glyph, 5, true, 10, reinterpret_cast<SP_RGBA *>(color));
    mgRect<int> hp_max_glyph(0, 0xE8, 12, 12);
    PrintV(fuel.x + 100, fuel.y + 20, hp_max, TEX_SystenFrame, hp_max_glyph, 5, false, 10, reinterpret_cast<SP_RGBA *>(color));
    info->GetNowAbs(0, abs);
    DrawDrumCounter(exp.x + 11, exp.y + 19, abs[0]);
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Texture(TEX_SystenFrame);
    sprite.Color(0x80, 0x80, 0x80, 0x80);
    sprite.SetIRect(fuel.x + width + 41, fuel.y - 3, 8, 24, 0xB0, 0x2A);
    sprite.End();

    if (hp_rate[0] < 0.3f) {
        WarningGage2.warning[0] = true;
    } else {
        WarningGage2.warning[0] = false;
    }

    if (whp_rate < 0.2f) {
        WarningGage2.warning[1] = true;
    } else {
        WarningGage2.warning[1] = false;
    }

    WarningGage2.rate[0] = hp_rate[0];
    WarningGage2.layout = WARNING_GAGE_LAYOUT_ROBO;
    WarningGage2.rate[1] = whp_rate;
}

void DrawMonsterUnitStatusBord(float rate) {

    int               whp[2];
    int               abs[2];
    CBattleCharaInfo *info = {};
    int               max_hp = {};
    int               now_hp = {};
    float             hp_rate = {};
    int               hp_right = {};
    int               hp_bottom_right = {};
    int               whp_left = {};
    int               whp_right = {};
    int               whp_bottom_right = {};
    int               abs_right = {};

    if (rate < 1.0f) {
        return;
    }

    info = GetBattleCharaInfo();
    max_hp = info->GetMaxHp_i();
    now_hp = info->GetNowHp_i();
    info->GetNowWhp(0, whp);

    CPreSprite  prim;
    constexpr auto health = dc2::ui::AtViewportAnchor({202, 22}, dc2::ui::Anchor::TopLeft, 16, 8);
    constexpr auto weapon = dc2::ui::AtViewportAnchor({200, 36}, dc2::ui::Anchor::TopRight, -12, 8);
    SP_RGBA     color{};
    mgRect<int> rect0;
    mgRect<int> rect1;
    mgRect<int> rect2;
    mgRect<int> rect3;
    prim.Initialize(nullptr, nullptr);
    prim.Preset2D();
    prim.Begin(MG_PRIM_SPRITE);
    prim.Bilinear(0);
    prim.Texture(TEX_SystenFrame);
    prim.Color(0x80, 0x80, 0x80, 0x80);
    prim.SetIRect(health.x, health.y, health.w, health.h, 0, 0x52);
    DrawStatusSeparator(prim, health.x + 146, health.y + 16);
    prim.End();
    prim.Initialize(nullptr, nullptr);
    prim.Preset2D();
    prim.Begin(MG_PRIM_TRIANGLE_STRIP);
    prim.Texture(TEX_SystenFrame);
    prim.Color(0x80, 0x80, 0x80, 0x80);
    hp_rate = static_cast<float>(now_hp) / static_cast<float>(max_hp);
    hp_right = fptosi(176.0f * hp_rate) + health.x + 16;
    hp_bottom_right = hp_right;

    if (hp_bottom_right > health.x + 184) {
        hp_bottom_right = health.x + 184;
    }

    prim.TextureCrd(0x46, 0xA2);
    prim.Vertex(health.x + 24, health.y + 6, 0);
    prim.TextureCrd(0x4E, 0xA2);
    prim.Vertex(hp_right, health.y + 6, 0);
    prim.TextureCrd(0x46, 0xA7);
    prim.Vertex(health.x + 16, health.y + 11, 0);
    prim.TextureCrd(0x4E, 0xA7);
    prim.Vertex(hp_bottom_right, health.y + 11, 0);
    prim.End();
    color.r = 0x80;
    color.g = 0x80;
    color.b = 0x80;
    color.a = 0x80;
    rect0.Set(0, 0xE8, 0xC, 0xC);
    PrintV(health.x + 94, health.y + 16, now_hp, TEX_SystenFrame, rect0, 5,
           true, 0xA, &color);
    rect1.Set(0, 0xE8, 0xC, 0xC);
    PrintV(health.x + 156, health.y + 16, max_hp, TEX_SystenFrame, rect1, 5,
           false, 0xA, &color);
    const gfx::UiAnchorScope weapon_anchor(dc2::ui::HudAnchor(dc2::ui::Anchor::TopRight, true));
    prim.Initialize(nullptr, nullptr);
    prim.Preset2D();
    prim.Begin(MG_PRIM_SPRITE);
    prim.Texture(TEX_SystenFrame);
    prim.Color(128, 128, 128, 128);
    prim.SetIRect(weapon.x, weapon.y, weapon.w, weapon.h, 0, 0x68);
    DrawStatusSeparator(prim, weapon.x + 75, weapon.y + 21);
    prim.End();
    prim.Initialize(nullptr, nullptr);
    prim.Preset2D();
    prim.Begin(MG_PRIM_TRIANGLE_STRIP);
    prim.Bilinear(0);
    prim.Texture(TEX_SystenFrame);
    prim.Color(0x80, 0x80, 0x80, 0x80);
    whp_right = fptosi(137.0f * (static_cast<float>(whp[0]) / static_cast<float>(whp[1]))) + weapon.x + 43;
    whp_left = weapon.x + 39;
    whp_bottom_right = std::min(whp_right + 4, weapon.x + 181);

    prim.TextureCrd(0x46, 0xA8);
    prim.Vertex(whp_left, weapon.y + 5, 0);
    prim.TextureCrd(0x4E, 0xA8);
    prim.Vertex(whp_right, weapon.y + 5, 0);
    prim.TextureCrd(0x46, 0xAC);
    prim.Vertex(weapon.x + 43, weapon.y + 10, 0);
    prim.TextureCrd(0x4E, 0xAC);
    prim.Vertex(whp_bottom_right, weapon.y + 10, 0);
    prim.End();
    info->GetNowAbs(0, abs);
    abs_right = fptosi(137.0f * (static_cast<float>(abs[0]) / static_cast<float>(abs[1]))) + weapon.x + 43;
    prim.Preset2D();
    prim.Begin(MG_PRIM_TRIANGLE_STRIP);
    prim.TextureCrd(0x46, 0xB6);
    prim.Vertex(weapon.x + 43, weapon.y + 12, 0);
    prim.TextureCrd(0x4E, 0xB6);
    prim.Vertex(abs_right, weapon.y + 12, 0);
    prim.TextureCrd(0x46, 0xBA);
    prim.Vertex(weapon.x + 43, weapon.y + 15, 0);
    prim.TextureCrd(0x4E, 0xBA);
    prim.Vertex(abs_right, weapon.y + 15, 0);
    prim.End();

    color.r = 0x80;
    color.g = 0x80;
    color.b = 0x80;
    color.a = 0x80;
    rect2.Set(0, 0xE8, 0xC, 0xC);
    PrintV(weapon.x + 52, weapon.y + 21, whp[1], TEX_SystenFrame, rect2, 5,
           true, 0xA, &color);
    rect3.Set(0, 0xE8, 0xC, 0xC);
    PrintV(weapon.x + 55, weapon.y + 21, whp[0], TEX_SystenFrame, rect3, 5,
           false, 0xA, &color);

    if (hp_rate < 0.3f) {
        WarningGage2.warning[0] = true;
    } else {
        WarningGage2.warning[0] = false;
    }

    WarningGage2.rate[0] = hp_rate;
    WarningGage2.layout = WARNING_GAGE_LAYOUT_MAIN;
}

void DrawStatusBord();

#include "common.h"

#include <cmath>

#include "dng_hud.hpp"
#include "dng_main.hpp"
#include "dng_status.hpp"
#include "quick_loadout.hpp"
#include "render/renderer.hpp"
#include "scenesnd.hpp"
#include "userdata.hpp"

void DrawStatusBord() {
    // Draws a slot's new picture, if one is due, before the board's anchor applies to anything.
    PortQuickLoadoutPrepare();
    gfx::UiAnchorScope anchor(dc2::ui::HudAnchor(dc2::ui::Anchor::TopLeft, true));

    float rate = NAN;
    int   chara = 0;

    chara = DngUserData->active_chr_no;
    rate = BattleAreaScene->statusbar_rate;
    WarningGage2.warning[0] = false;
    WarningGage2.warning[1] = false;
    WarningGage2.warning[2] = false;
    LockOnModel.pos[3] = 0.0f;

    // Retail keeps TEX0 in the GS across Initialize; the second weapon's synth gauge relies on it.
    mgPortGs().inherit_prim_texture = true;

    switch (chara) {
        case USER_CHARA_MAX:
        case USER_CHARA_MONICA: {
            DrawMainUnitStatusBord(rate);
            break;
        }
        case USER_CHARA_ROBO:
            DrawRoboUnitStatusBord(rate);
            break;
        case USER_CHARA_MONSTER:
            DrawMonsterUnitStatusBord(rate);
            break;
    }

    mgPortGs().inherit_prim_texture = false;
    PortQuickLoadoutDraw(rate);
}
