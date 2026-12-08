#include "common.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>

#include "actionchara.hpp"
#include "cameracontrol.hpp"
#include "event_func.hpp"
#include "event_sprite_label.hpp"
#include "eventsprite.hpp"
#include "mainloop.hpp"
#include "mg_drawenv.hpp"
#include "mg_drawprim.hpp"
#include "mg_frame.hpp"
#include "mg_math.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "object.hpp"
#include "padcontrol.hpp"
#include "platform/config.hpp"
#include "platform/event_clock.hpp"
#include "render/renderer.hpp"
#include "scene.hpp"
#include "text/lettering.hpp"

namespace {

struct SpriteLabel {
    std::string_view name;
    EventSpriteLabel id;
    std::string_view text[6];
};

constexpr SpriteLabel kEventLabels[] = {
    {"spheda_repaired", EventSpriteLabel::SphedaRepaired,
     {"時空のひずみ消滅!", "Distortion Repaired!", "Distorsion réparée !", "Verzerrung behoben", "Distorsione Riparata!", "¡Distorsión arreglada!"}},
    {"spheda_off_course", EventSpriteLabel::SphedaOffCourse,
     {"Course Out", "Off course", "Hors-limite", "Im Aus", "Fuori Campo", "Fuera"}},
    {"spheda_map_help", EventSpriteLabel::SphedaMapHelp,
     {"セレクトボタンでマップ表示", "Press SELECT button for map", "Voir la carte : touche SELECT", "Karte mit SELECT-Taste aufrufen", "Premi il tasto SELECT per la mappa", "Pulsa botón SELECT para mapa"}},
    {"spheda_clear", EventSpriteLabel::SphedaClear,
     {"クリア", "Clear", "Effacer", "Geschafft", "Completato", "¡Superado!"}},
    {"spheda_total_score", EventSpriteLabel::SphedaTotalScore,
     {"トータルスコア", "Total Score", "Score total", "Gesamtergebnis", "Punteggio totale", "Puntuación"}},
    {"spheda_points", EventSpriteLabel::SphedaPoints,
     {"ポイント", "Points", "Point(s)", "Punkte", "Punti", "Puntos"}},
    {"spheda_plus", EventSpriteLabel::SphedaPlus, {"+", "+", "+", "+", "+", "+"}},
    {"spheda_nice_shot", EventSpriteLabel::SphedaNiceShot,
     {"NICE SHOT!", "NICE SHOT!", "JOLI COUP !", "Guter Schlag!", "BEL COLPO!", "¡BUEN TIRO!"}},
    {"spheda_hole", EventSpriteLabel::SphedaHole,
     {"第 ホール", "Hole No.", "Trou n°", "Loch-Nr.", "Buca No.", "Hoyo Nº"}},
    {"dungeon_victory", EventSpriteLabel::DungeonVictory,
     {"モンスターせん滅!", "All Monsters Defeated!", "Tu as vaincu tous les monstres !",
      "Alle Monster besiegt!", "Sconfitti tutti i mostri!", "¡Monstruos vencidos!"}},
};

bool DrawEventLabel(mgCDrawPrim &prim, EventSpriteLabel id, float x, float y, float half_width, float half_height) {
    if (id == EventSpriteLabel::None || !ConfigGet().font_sharp || LanguageCode < LANG_JAPANESE || LanguageCode > LANG_SPANISH) {
        return false;
    }
    if (!(half_width > 0 && half_height > 0)) {
        return true;
    }
    constexpr dc2::text::LetteringStyle style = {
        .typeface = dc2::font::Typeface::Title, .rim = 0.8f, .shadow_x = 0.6f, .shadow_y = 0.7f,
        .shadow_floor = 1.0f, .fill = 246.0f, .dark = {14.0f, 16.0f, 22.0f},
    };
    char digit_text[1];
    std::string_view text;
    const int digit = static_cast<int>(id) - static_cast<int>(EventSpriteLabel::Digit0);
    if (digit >= 0 && digit <= 9) {
        digit_text[0] = static_cast<char>('0' + digit);
        text = {digit_text, 1};
    } else {
        const auto entry = std::ranges::find(kEventLabels, id, &SpriteLabel::id);
        if (entry == std::end(kEventLabels)) {
            return false;
        }
        text = entry->text[LanguageCode];
    }
    const auto mapping = gfx::GetUiMapping(mgPortCurrentTarget());
    const float max_em = 480.0f / std::max({1.0f, mapping.scale_x, mapping.scale_y});
    const auto draw = [&](std::string_view line, float baseline, float em) {
        const float advance = dc2::text::LetteringAdvance(style.typeface, line);
        if (advance <= 0.0f) {
            return false;
        }
        em = std::min(em, max_em);
        const float em_x = std::min(em, 1.88f * half_width / advance);
        return dc2::text::DrawLettering(prim, style, line, x, baseline, em_x, em, 1.0f, 1.0f,
                                       dc2::text::LetteringAlign::InkCentre);
    };
    if (text.empty() || !dc2::text::HasLetteringGlyphs(style.typeface, text)) {
        return false;
    }
    if (LanguageCode == LANG_JAPANESE && (id == EventSpriteLabel::SphedaRepaired || id == EventSpriteLabel::DungeonVictory)) {
        const bool main = draw(text, y + half_height * 0.05f, half_height * 1.15f);
        const auto subtitle_text = id == EventSpriteLabel::DungeonVictory ? "Monster annihilation!" : "Gravity hole vanished!";
        const bool subtitle = draw(subtitle_text, y + half_height * 0.76f, half_height * 0.55f);
        return main || subtitle;
    }
    return draw(text, y + half_height * 0.43f, half_height * 1.50f);
}

} // namespace

bool SetEventSpriteLabel(int index, const char *name, int digit) {
    if (index < 0 || index >= EVENT_SPRITE2_NUM || name == nullptr) {
        return false;
    }
    const std::string_view key(name);
    if (key == "spheda_digit" && digit >= 0 && digit <= 9) {
        EventSprite2[index].text_label = static_cast<EventSpriteLabel>(static_cast<int>(EventSpriteLabel::Digit0) + digit);
        return true;
    }
    const auto entry = std::ranges::find(kEventLabels, key, &SpriteLabel::name);
    if (entry == std::end(kEventLabels)) {
        return false;
    }
    EventSprite2[index].text_label = entry->id;
    return true;
}

float ParabolicInitialVectorY(float start_y, float end_y, float gravity, float frames) {
    return ((2.0f * (end_y - start_y)) - (frames * (gravity * frames))) / (2.0f * frames);
}

void CalcPosParabolicJump(float *pos, float *start, float *end, float gravity, float frames, float frame) {
    float rate = frame / frames;
    const float velocity = ParabolicInitialVectorY(start[1], end[1], gravity, frames);
    pos[0] = LinerInterpolation(start[0], end[0], rate);
    pos[1] = start[1] + frame * (velocity + 0.5f * gravity * frame);
    pos[2] = LinerInterpolation(start[2], end[2], rate);
    pos[3] = 1.0f;
}

void CMarker::Draw() {
    if (this->count > 0) {
        this->count = this->count - 1;
    }
}

void CMarker::Set(int count) {
    this->count = count;
}

void CMarker::Init() {
    return Set(0);
}

void CEventSprite::SetDraw(int draw) {
    this->draw = draw;
}

void CEventSprite::SetGet(int x, int y, int w, int h) {
    get[0] = x;
    get[1] = y;
    get[2] = w;
    get[3] = h;
}

void CEventSprite::SetPut(int x, int y, int w, int h) {
    put[0] = x;
    put[1] = y;
    put[2] = w;
    put[3] = h;
}

void CEventSprite::SetMove(int x, int y, int frames) {
    anime[0] = EVENT_SPRITE_ANIME_NONE;
    anime[1] = -1;
    anime[2] = -1;
    anime[3] = -1;
    anime[0] = EVENT_SPRITE_ANIME_MOVE;
    anime[1] = x;
    anime[2] = y;
    anime[3] = frames;
    anime_origin[0] = put[0];
    anime_origin[1] = put[1];
    anime_elapsed = 0.0f;
}

void CEventSprite::SetFade(int fade_in, int frames) {
    anime[0] = EVENT_SPRITE_ANIME_NONE;
    anime[1] = -1;
    anime[2] = -1;
    anime[3] = -1;
    anime[0] = EVENT_SPRITE_ANIME_FADE;

    if (fade_in != 0) {
        anime[1] = 0x80;
    } else {
        anime[1] = 0;
    }

    anime[2] = frames;
    anime_origin[0] = color[3];
    anime_elapsed = 0.0f;
}

void CEventSprite::SetColor(int r, int g, int b, int a) {
    color[0] = r;
    color[1] = g;
    color[2] = b;
    color[3] = a;
}

void CEventSprite::Step() {
    const bool moving = anime[0] == EVENT_SPRITE_ANIME_MOVE;
    if (!moving && anime[0] != EVENT_SPRITE_ANIME_FADE) {
        return;
    }

    const int frames = moving ? anime[3] : anime[2];
    anime_elapsed += event_clock::StepFraction();
    const float progress = frames <= 0 ? 1.0f : std::min(1.0f, anime_elapsed / (static_cast<float>(frames) + 1.0f));
    const int first = static_cast<int>(std::lerp(anime_origin[0], static_cast<float>(anime[1]), progress));
    if (moving) {
        put[0] = first;
        put[1] = static_cast<int>(std::lerp(anime_origin[1], static_cast<float>(anime[2]), progress));
    } else {
        color[3] = first;
    }
    if (progress >= 1.0f) {
        anime[0] = EVENT_SPRITE_ANIME_NONE;
        anime[1] = anime[2] = anime[3] = -1;
    }
}

void CEventSprite::Draw() {
    if (draw != 0) {
        mgCDrawPrim  drawer;
        mgCDrawPrim *prim = &drawer;
        mgTexManager.ReloadTexture(tex_block, (sceVif1Packet *) nullptr);
        mgCTexture *texture = mgTexManager.GetTexture(name, -1);

        if (texture != nullptr) {
            prim->Initialize(nullptr, nullptr);
            prim->AlphaBlendEnable(1);
            prim->AlphaBlend(MG_ALPHA_BLEND_NORMAL);
            prim->AlphaTestEnable(1);
            prim->AlphaTest(1, 0);
            prim->DepthTestEnable(0);
            prim->ZMask(MG_Z_MASK_MASKED);
            prim->Shading(0);
            prim->TextureMapEnable(1);
            prim->Bilinear(0);
            prim->AntiAliasing(1);
            prim->Begin(MG_PRIM_SPRITE);
            prim->Texture(texture);
            prim->Color(color[0], color[1], color[2], color[3]);
            prim->TextureCrd(get[0], get[1]);
            prim->Vertex(put[0], put[1], 0);
            prim->TextureCrd(get[0] + get[2], get[1] + get[3]);
            prim->Vertex(put[0] + put[2], put[1] + put[3], 0);
            prim->End();
        }
    }
}

void CEventSprite::Init() {
    draw = 0;
    tex_block = 0;
    memset(name, 0, sizeof(name));
    memset(color, 0, sizeof(color));
    memset(get, 0, sizeof(get));
    memset(put, 0, sizeof(put));
    memset(anime, -1, sizeof(anime));
    anime_origin[0] = anime_origin[1] = 0.0f;
    anime_elapsed = 0.0f;
}

int CEventSpriteMother::SetName(int index, char *name) {
    if (index < 0 || index >= 8) {
        return 0;
    }

    sprite[index].SetName(name);
    return 1;
}

int CEventSpriteMother::SetDraw(int index, int draw) {
    if (index < 0 || index >= 8) {
        return 0;
    }

    sprite[index].SetDraw(draw);
    return 1;
}

int CEventSpriteMother::SetGet(int index, int a, int b, int c, int d) {
    if (index < 0 || index >= 8) {
        return 0;
    }

    sprite[index].SetGet(a, b, c, d);
    return 1;
}

int CEventSpriteMother::SetPut(int index, int a, int b, int c, int d) {
    if (index < 0 || index >= 8) {
        return 0;
    }

    sprite[index].SetPut(a, b, c, d);
    return 1;
}

int CEventSpriteMother::SetMove(int index, int a, int b, int c) {
    if (index < 0 || index >= 8) {
        return 0;
    }

    sprite[index].SetMove(a, b, c);
    return 1;
}

int CEventSpriteMother::SetFade(int index, int a, int b) {
    if (index < 0 || index >= 8) {
        return 0;
    }

    sprite[index].SetFade(a, b);
    return 1;
}

int CEventSpriteMother::SetColor(int index, int a, int b, int c, int d) {
    if (index < 0 || index >= 8) {
        return 0;
    }

    sprite[index].SetColor(a, b, c, d);
    return 1;
}

void CEventSpriteMother::Step() {
    for (int i = 0; i < 8; i++) {
        sprite[i].Step();
    }
}

void CEventSpriteMother::Draw() {
    for (int i = 0; i < 8; i++) {
        sprite[i].Draw();
    }
}

int CEventSpriteMother::Set(int index, int value) {
    if (index < 0) {
        return 0;
    }

    if (index >= 8) {
        return 0;
    }

    sprite[index].Init();
    sprite[index].SetDraw(0);
    sprite[index].tex_block = value;
    sprite[index].color[0] = 0x80;
    sprite[index].color[1] = 0x80;
    sprite[index].color[2] = 0x80;
    sprite[index].color[3] = 0x80;
    return 1;
}

void CEventSpriteMother::Init() {
    for (int i = 0; i < 8; i++) {
        sprite[i].Init();
    }
}

CEventSprite2::CEventSprite2() {
    Initialize();
}

void CEventSprite2::Initialize() {
    draw_flag = EVENT_SPRITE2_DRAW_OFF;
    sprite_type = -1;
    tex_block = -1;
    memset(tex_name, 0, sizeof(tex_name));
    alpha_blend = 1;
    mgZeroVector(pos);
    color[3] = 128.0f;
    color[2] = 128.0f;
    color[1] = 128.0f;
    color[0] = 128.0f;
    put_h = 0;
    put_w = 0;
    uv_y = 0;
    uv_x = 0;
    uv_h = 0;
    uv_w = 0;
    scale_y = 1.0f;
    scale_x = 1.0f;
    rot_z = 0;
    text_label = EventSpriteLabel::None;
}

void CEventSprite2::SetDrawFlag(int draw_flag) {
    this->draw_flag = draw_flag;
}

void CEventSprite2::SetSpriteType(int sprite_type) {
    this->sprite_type = sprite_type;
}

void CEventSprite2::SetPosition(float *pos) {
    sceVu0CopyVector(this->pos, pos);
}

void CEventSprite2::SetColor(float *new_color) {
    sceVu0CopyVector(color, new_color);
}

void CEventSprite2::SetPutSize(int w, int h) {
    put_w = w;
    put_h = h;
}

void CEventSprite2::SetUvSize(int u, int v, int width, int height) {
    uv_x = u;
    uv_y = v;
    uv_w = width;
    uv_h = height;
    text_label = EventSpriteLabel::None;
}

void CEventSprite2::SetScale(float scale_x, float scale_y) {
    this->scale_x = scale_x;
    this->scale_y = scale_y;
}

void CEventSprite2::GetScale(float *out_x, float *out_y) {
    *out_x = scale_x;
    *out_y = scale_y;
}

void CEventSprite2::GetPosition(float *out) {
    sceVu0CopyVector(out, pos);
}

void CEventSprite2::GetColor(float *out) {
    sceVu0CopyVector(out, color);
}

int CEventSprite2::GetType() {
    return sprite_type;
}

void CEventSprite2::SetAlphaBlend(int alpha_blend) {
    this->alpha_blend = alpha_blend;
}

void CEventSprite2::SetRotZ(float rot_z) {
    this->rot_z = rot_z;
}

float CEventSprite2::GetRotZ() {
    return rot_z;
}

void CEventSprite2::NormalDraw() {
    if (draw_flag == EVENT_SPRITE2_DRAW_NORMAL) {
        this->Draw();
    }
}

void CEventSprite2::FirstDraw() {
    if (draw_flag == EVENT_SPRITE2_DRAW_FIRST) {
        this->Draw();
    }
}

void CEventSprite2::Draw() {
    mgCTextureManager *textures = &mgTexManager;
    textures->ReloadTexture(tex_block, (sceVif1Packet *) nullptr);
    mgCTexture *texture = {};

    if (strcmp(tex_name, "") == 0) {
        texture = nullptr;
    } else {
        texture = textures->GetTexture(tex_name, -1);
    }

    mgCDrawPrim prim;
    prim.Initialize(nullptr, nullptr);
    prim.DepthTestEnable(1);
    prim.DepthTest(MG_DEPTH_TEST_ALWAYS);

    if (texture != nullptr) {
        prim.TextureMapEnable(1);
    } else {
        prim.TextureMapEnable(0);
    }

    prim.AlphaBlendEnable(1);
    prim.AlphaBlend(alpha_blend);
    prim.AlphaTestEnable(0);
    prim.Bilinear(1);
    float width = put_w * scale_x;
    float height = put_h * scale_y;

    switch (sprite_type) {
        case EVENT_SPRITE2_TYPE_SCREEN:
            prim.Coord(0);
            width /= 2.0f;
            height /= 2.0f;

            if (rot_z != 0.0f) {
                float x0 = -width * cosf(rot_z) - -height * sinf(rot_z);
                float y0 = -width * sinf(rot_z) + -height * cosf(rot_z);
                float x1 = width * cosf(rot_z) - -height * sinf(rot_z);
                float y1 = width * sinf(rot_z) + -height * cosf(rot_z);
                float x2 = -width * cosf(rot_z) - height * sinf(rot_z);
                float y2 = -width * sinf(rot_z) + height * cosf(rot_z);
                float x3 = width * cosf(rot_z) - height * sinf(rot_z);
                float y3 = width * sinf(rot_z) + height * cosf(rot_z);
                prim.Begin(MG_PRIM_TRIANGLE_STRIP);

                if (texture != nullptr) {
                    prim.Texture(texture);
                    prim.Color(color);
                    prim.TextureCrd(uv_x, uv_y);
                    prim.Vertex(pos[0] + x0, pos[1] + y0, 0.0f);
                    prim.TextureCrd(uv_x + uv_w, uv_y);
                    prim.Vertex(pos[0] + x1, pos[1] + y1, 0.0f);
                    prim.TextureCrd(uv_x, uv_y + uv_h);
                    prim.Vertex(pos[0] + x2, pos[1] + y2, 0.0f);
                    prim.TextureCrd(uv_x + uv_w, uv_y + uv_h);
                    prim.Vertex(pos[0] + x3, pos[1] + y3, 0.0f);
                } else {
                    prim.Color(color);
                    prim.Vertex(pos[0] + x0, pos[1] + y0, 0.0f);
                    prim.Vertex(pos[0] + x1, pos[1] + y1, 0.0f);
                    prim.Vertex(pos[0] + x2, pos[1] + y2, 0.0f);
                    prim.Vertex(pos[0] + x3, pos[1] + y3, 0.0f);
                }

                prim.End();
            } else {
                prim.Begin(MG_PRIM_SPRITE);
                prim.Color(color);
                if (DrawEventLabel(prim, text_label, pos[0], pos[1], width, height)) {
                    prim.End();
                    break;
                }

                if (texture != nullptr) {
                    prim.Texture(texture);
                    prim.Color(color);
                    prim.TextureCrd(uv_x, uv_y);
                    prim.Vertex(pos[0] - width, pos[1] - height, 0.0f);
                    prim.TextureCrd(uv_x + uv_w, uv_y + uv_h);
                    prim.Vertex(pos[0] + width, pos[1] + height, 0.0f);
                } else {
                    prim.Color(color);
                    prim.Vertex(pos[0] - width, pos[1] - height, 0.0f);
                    prim.Vertex(pos[0] + width, pos[1] + height, 0.0f);
                }
            }

            prim.End();
            break;
        case EVENT_SPRITE2_TYPE_WORLD:
            prim.DepthTestEnable(1);
            prim.DepthTest(MG_DEPTH_TEST_GEQUAL);
            prim.ZMask(MG_Z_MASK_MASKED);
            prim.Bilinear(0);
            prim.Coord(1);
            pos[3] = 1.0f;
            int top_left[4];
            int bottom_right[4];

            if (mgTransWorldPrim3DSprite(top_left, bottom_right, pos, width, height, 0)) {
                prim.Begin(MG_PRIM_SPRITE);

                if (texture != nullptr) {
                    prim.Texture(texture);
                    prim.Color(color);
                    prim.TextureCrd(uv_x, uv_y);
                    prim.Vertex4(top_left);
                    prim.TextureCrd(uv_x + uv_w, uv_y + uv_h);
                    prim.Vertex4(bottom_right);
                } else {
                    prim.Color(color);
                    prim.Vertex4(top_left);
                    prim.Vertex4(bottom_right);
                }

                prim.End();
            }

            break;
        default:
            draw_flag = EVENT_SPRITE2_DRAW_OFF;
            break;
    }
}
