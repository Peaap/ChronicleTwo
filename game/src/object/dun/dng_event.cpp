#include "platform/content_registry.hpp"
#include "object/dun/chest_selection.hpp"
#include "object/world/actors.hpp"
#include "platform/gameplay_definitions.hpp"
#include <unordered_map>
#include "object/dun/spheda_attempt.hpp"
#include "dungeon_lab_record.hpp"
#include "dungeon_lab.hpp"
#include "platform/party_affinity.hpp"
#include "object/dun/floor_snapshot.hpp"
// clang-format off
#include "platform/native_config.hpp"
#include "memory/tracked_copy.hpp"
#include "log/game_output.hpp"
// clang-format on

#include "common.h"
#include "platform/event_clock.hpp"
#include "mw_runtime.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <memory>
#include <span>
#include <string>

#include "actionchara.hpp"
#include "automap.hpp"
#include "cameracontrol.hpp"
#include "character.hpp"
#include "collision.hpp"
#include "dataread.hpp"
#include "dng_debug.hpp"
#include "dng_effect.hpp"
#include "dng_event.hpp"
#include "dng_main.hpp"
#include "dng_status.hpp"
#include "editexception.hpp"
#include "editriver.hpp"
#include "effscript.hpp"
#include "event.hpp"
#include "event_func.hpp"
#include "font.hpp"
#include "gameutil.hpp"
#include "mainloop.hpp"
#include "maintex.hpp"
#include "mapinfo.hpp"
#include "mapjump.hpp"
#include "mapload.hpp"
#include "mapparts.hpp"
#include "mapselect.hpp"
#include "menucommon.hpp"
#include "mg_drawenv.hpp"
#include "mg_drawprim.hpp"
#include "mg_frame.hpp"
#include "mg_math.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "monster.hpp"
#include "monster_memory.hpp"
#include "nd_meswin.hpp"
#include "object.hpp"
#include "pot.hpp"
#include "platform/config.hpp"
#include "quest.hpp"
#include "savedatadungeon.hpp"
#include "sceneevent.hpp"
#include "scenesnd.hpp"
#include "text/lettering.hpp"
#include "screeneffect.hpp"
#include "scriptinterpreter.hpp"
#include "snd_mngr.hpp"
#include "snd_seseq.hpp"
#include "test_hooks.hpp"
#include "text/bounded.hpp"
#include "userdata.hpp"
#include "water.hpp"

static int            FLS_FLOOR_ID;
static int            gatekey_index[7] = {337, 339, 341, 342, 344, 348, 350};
static int            keydoor_key_index[7] = {338, 340, -1, 343, 346, 349, 351};
static int            counter_1489;
static float          xchg_rot_list[4] = {0.0f, -HALF_PI, PI, HALF_PI};
static int            nowTboxGroup;
static int            nowTboxItemCnt;
static float          at_1936__2[4] = {0.0f, 20.0f, 80.0f, 1.0f};
static MapJumpMapInfo MainMapInfo;

namespace {
bool DrawEpisodeCaption(CPreSprite &sprite, int x, int y) {
    constexpr std::string_view captions[] = {
        "F L O O R   E P I S O D E", "F L O O R   E P I S O D E", "ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Â ÃƒÂ¢Ã¢â€šÂ¬Ã¢â€žÂ¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â° P I S O D E   N I V E A U", "E B E N E",
        "P I A N O   E P I S O D I O", "E P I S O D I O   E N  M A Z M O R R A", "E P I S O D I O   E N  M A Z M O R R A",
    };
    if (!ConfigGet().font_sharp || LanguageCode < 0 || LanguageCode >= static_cast<int>(std::size(captions))) {
        return false;
    }
    static constexpr dc2::text::LetteringStyle style{
        .typeface = dc2::font::Typeface::Menu, .rim = 0.7f, .shadow_x = 0.5f, .shadow_y = 0.75f,
        .shadow_floor = 0.8f, .fill = 245.0f, .dark = {12.0f, 12.0f, 15.0f},
    };
    const auto caption = captions[LanguageCode];
    if (!dc2::text::HasLetteringGlyphs(style.typeface, caption)) {
        return false;
    }
    const float width = LanguageCode == LANG_GERMAN ? 72.0f : 154.0f;
    const float advance = dc2::text::LetteringAdvance(style.typeface, caption);
    const float em_x = advance > 0 ? std::min(13.0f, (width - 2.0f) / advance) : 13.0f;
    return dc2::text::DrawLettering(sprite, style, caption, x + width * 0.5f, y + 11.0f, em_x, 13.0f, 1.0f, 1.0f,
                                   dc2::text::LetteringAlign::InkCentre);
}
} // namespace

void CStartupEpisodeTitle::DrawEpisode(int mes_tex_block, int frame_tex_block) {
    if (mes == nullptr || state == EPISODE_TITLE_OFF) {
        return;
    }

    mgTexManager.ReloadTexture(mes_tex_block, (sceVif1Packet *) nullptr);
    mes->DrawMesWin();
    mgTexManager.ReloadTexture(frame_tex_block, (sceVif1Packet *) nullptr);
    CPreSprite sprite;
    sprite.Initialize(nullptr, nullptr);
    sprite.Preset2D();
    sprite.Coord(0);
    sprite.TextureMapEnable(1);
    sprite.Begin(MG_PRIM_SPRITE);
    sprite.Texture(TEX_SystenFrame2);
    int y = mgScreenHeight - 0x38;
    sprite.Color(0x80, 0x80, 0x80, static_cast<int>(128.0f * alpha));
    sprite.SetIRect(0x16, y, 10, 8, 0x62, 0x38);
    int x = static_cast<int>(static_cast<float>(width) * alpha);
    sprite.SetIStretch(0x20, y, x, 8, 0x6C, 0x38, 10, 8);
    sprite.SetIRect(x + 0x20, y, 10, 8, 0x76, 0x38);
    int title_y = mgScreenHeight - 0x34;

    if (LanguageCode == LANG_GERMAN) {
        x = width / 2 - 8;
        int revealed = static_cast<int>(154.0f * reveal);
        sprite.SetScirror(x + 154 - revealed, title_y, revealed, 0xE);
        if (!DrawEpisodeCaption(sprite, x, title_y)) {
            sprite.SetIRect(x, title_y, 0x48, 0xE, 0, 0x24);
        }
    } else {
        x = width / 2 - 0x31;
        int revealed = static_cast<int>(154.0f * reveal);
        sprite.SetScirror(x + 154 - revealed, title_y, revealed, 0xE);
        if (!DrawEpisodeCaption(sprite, x, title_y)) {
            sprite.SetIRect(x, title_y, 0x48, 0xE, 0, 0x24);
            sprite.SetIRect(x + 0x48, title_y, 0x52, 0xE, 0, 0x32);
        }
    }

    sprite.SetScirror(0, 0, mgScreenWidth - 1, mgScreenHeight - 1);
    sprite.End();
}

void CStartupEpisodeTitle::Switch(int on) {
    char   *title = {};
    ClsMes *current = {};
    int     title_width = {};
    u8     *floor_manager = {};
    int     floor_id = {};

    floor_manager = reinterpret_cast<u8 *>(&DngMainScene->battle_area) + offsetof(DNG_BATTLE_AREA, floor_manager);
    floor_id = DngSaveDataDungeon->floor_id[DngSaveDataDungeon->stage_id];

    if (on != 0) {
        mes->abs_win.x = 0x22;
        mes->abs_win.y = 0x154;
        mes->font_w = 0x12;
        title = (reinterpret_cast<CDngFloorManager *>(floor_manager))->GetFloorTitle(floor_id);
        if (dungeon_lab::active) {
            static std::string episode;
            static constexpr const char *names[] = {"Underground Channel", "Rainbow Butterfly Wood",
                "Starlight Canyon", "Ocean's Roar Cave", "Mount Gundor", "Moon Flower Palace", "Zelmite Mine"};
            episode = std::format("Lab {:02} - {}", dungeon_lab::stage + 1, names[dungeon_lab::stage]);
            title = episode.data();
        }
        mes->MakeMesWin(title, 1, 1);
        title_width = static_cast<s16>(mes->GetStrWidth(title));
        width = title_width - 2;

        if (width < 0x9A) {
            width = 0x9A;
        }

        mes->abs_win.x = (width / 2 + 0x24) - title_width / 2;
        mes->open = 1;
        alpha = 0;
        reveal = 0;
        slide = 0;
        elapsed = 0.0f;
    } else if (state != EPISODE_TITLE_OFF) {
        current = mes;
        current->draw_speed = current->GetDrawSpeedDef();
        current->mes_no = -1;
        current->text_ptr = nullptr;
        current->open = 0;
        current->fade = 0.0f;
        current->fukidashi_centre_x = -1;
        current->fukidashi_centre_y = -1;
    }

    state = on;
}

void CStartupEpisodeTitle::Step() {
    if (mes == nullptr || state == EPISODE_TITLE_OFF) {
        return;
    }

    // These are authored timestamps, including the overlap between the slide and reveal.
    constexpr float slide_start = 5.0f;
    constexpr float hold_start = 46.0f;
    constexpr float fade_start = 105.0f;
    elapsed += event_clock::StepFraction();
    if (elapsed < hold_start) {
        alpha = reveal = std::min(1.0f, elapsed / 30.0f);
        slide = std::clamp((elapsed - slide_start) / 40.0f, 0.0f, 1.0f);
    } else if (elapsed <= fade_start) {
        state = EPISODE_TITLE_HOLD;
        alpha = reveal = slide = 1.0f;
    } else {
        state = EPISODE_TITLE_FADE_OUT;
        const float faded = elapsed - fade_start;
        slide = reveal = std::max(0.0f, 1.0f - 0.05f * faded);
        alpha = 1.0f - std::clamp((faded - 9.0f) / 25.0f, 0.0f, 1.0f);
        if (alpha <= 0.0f) {
            mes->draw_speed = mes->GetDrawSpeedDef();
            mes->mes_no = -1;
            mes->text_ptr = nullptr;
            mes->open = 0;
            mes->fade = 0.0f;
            mes->fukidashi_centre_x = -1;
            mes->fukidashi_centre_y = -1;
            state = EPISODE_TITLE_OFF;
        }
    }

    const int top = mgScreenHeight - 0x4C;
    mes->abs_win.y = (top + 0x15) - fptosi(22.0f * slide);
    mes->scissor_on = 2;
    mes->scissor.x = 1;
    mes->scissor.y = top - 2;
    mes->scissor.width = 0x1A0;
    mes->scissor.height = 0x15;
    mes->Step(event_clock::StepFraction());
}

void CStartupEpisodeTitle::Initialize() {
    mes = nullptr;
    state = EPISODE_TITLE_OFF;
    elapsed = 0.0f;
}

void MessageTaskManager::Draw() {
    ClsMes *current = {};

    current = mes;

    if (current != nullptr) {
        current->DrawMesWin();
    }
}

void MessageTaskManager::Step() {
    ClsMes       *current = {};
    MESSAGE_TASK *line = {};

    current = this->mes;

    if (current != nullptr && !(this->flag & MESSAGE_TASK_MANAGER_FLAG_HOLD)) {
        line = this->top;

        if (line != nullptr) {
            if (!line->started) {
                current->fukidashi_pos = line->slot;
                current->MakeMesWin(line->message, 1, 1);
                current->open = 1;
                line->started = true;
            }

            const float elapsed = event_clock::StepFraction();
            line->time -= elapsed;

            if (this->top->time <= 0) {
                current = this->mes;
                current->draw_speed = current->GetDrawSpeedDef();
                current->mes_no = -1;
                current->text_ptr = nullptr;
                current->open = 0;
                current->fade = 0.0f;
                current->fukidashi_centre_x = -1;
                current->fukidashi_centre_y = -1;
                this->top->message = nullptr;
                this->top = this->top->next;
            }

            current->Step(elapsed);
        }
    }
}

void MessageTaskManager::Print(char *message, int time, int slot, int priority) {
    MESSAGE_TASK *node = {};
    MESSAGE_TASK *head = {};
    MESSAGE_TASK *prev = {};
    MESSAGE_TASK *next = {};
    int           i = {};

    if (this->mes != nullptr) {
        node = nullptr;
        i = 0;

        do {
            if (task[i].message == nullptr) {
                node = &task[i];
                break;
            }

            i += 1;
        } while (i < MESSAGE_TASK_MAX);

        if (node != nullptr) {
            dc2::text::Copy(node->text, dc2::text::View(message));
            node->message = node->text;
            node->priority = priority;
            node->slot = slot;
            node->time = time;
            node->started = false;
            head = this->top;

            if (head == nullptr) {
                this->top = node;
                node->next = nullptr;
            } else if (priority < head->priority) {
                node->next = head;
                this->top = node;
            } else {
                prev = head;

                while ((next = prev->next) != nullptr) {
                    if (priority < next->priority) {
                        node->next = next;
                        prev->next = node;
                        return;
                    }

                    prev = next;
                }

                prev->next = node;
                node->next = nullptr;
            }
        }
    }
}

void MessageTaskManager::Clear() {
    ClsMes       *current = {};
    MESSAGE_TASK *line = {};

    current = this->mes;

    if (current != nullptr) {
        line = this->top;

        if (line != nullptr) {
            if (line->time > 0) {
                current->draw_speed = current->GetDrawSpeedDef();
                current->mes_no = -1;
                current->text_ptr = nullptr;
                current->open = 0;
                current->fade = 0.0f;
                current->fukidashi_centre_x = -1;
                current->fukidashi_centre_y = -1;
                this->mes->Step();
            }

            this->task[0].message = nullptr;
            this->task[0].message = nullptr;
            this->task[0].message = nullptr;
            this->task[0].message = nullptr;
            this->task[0].message = nullptr;
            this->task[0].message = nullptr;
            this->top = nullptr;
            this->flag = 0;
        }
    }
}

void MessageTaskManager::Initialize() {
    mes = nullptr;
    top = nullptr;
    flag = 0;
    task[0].message = nullptr;
    task[0].priority = 0;
    task[0].time = 0;
    task[0].slot = 8;
    task[0].next = nullptr;
    task[1].message = nullptr;
    task[1].priority = 0;
    task[1].time = 0;
    task[1].slot = 8;
    task[1].next = nullptr;
    task[2].message = nullptr;
    task[2].priority = 0;
    task[2].time = 0;
    task[2].slot = 8;
    task[2].next = nullptr;
    task[3].message = nullptr;
    task[3].priority = 0;
    task[3].time = 0;
    task[3].slot = 8;
    task[3].next = nullptr;
    task[4].message = nullptr;
    task[4].priority = 0;
    task[4].time = 0;
    task[4].slot = 8;
    task[4].next = nullptr;
    task[5].message = nullptr;
    task[5].priority = 0;
    task[5].time = 0;
    task[5].slot = 8;
    task[5].next = nullptr;
}

void CRedMarkModel::Step() {
    float next = {};

    angle += (PI / 16.0f) * event_clock::StepFraction();
    next = angle;

    if (!(next <= 0.0f)) {
        angle = next - PI;
    }
}

void CGeoStone::GeoDraw(float *view_pos) {
    float home_position[4];
    float draw_position[4];

    if (this->flag != 0) {
        GetPosition(home_position);
        GetPosition(draw_position);

        if (mgDistVector(view_pos, draw_position) < 1000.0f || this->anime == 0) {
            if (this->anime != 0) {
                draw_position[1] += 3.0f * sinf(this->angle);
            }

            SetPosition(draw_position);
            CCharacter2::DrawDirect();
        }

        SetPosition(home_position);
    }
}

void CGeoStone::DrawMiniMapSymbol(CMiniMapSymbol *symbol_drawer) {
    float position[4];

    if (this->flag != 0) {
        GetPosition(position);
        symbol_drawer->DrawSymbol(position, MINIMAP_SYMBOL_GEOSTONE);
    }
}

void CGeoStone::SetFlag(int flag) {
    CMapParts *object = {};

    this->flag = flag;

    if (this->flag == 0 && (object = AutoMapGen.gio_parts) != nullptr) {
        sceVu0FVECTOR hidden_pos = {0.0f, -99999.0f, 0.0f, 1.0f};
        object->SetPosition(hidden_pos);
    }
}

void CGeoStone::GeoStep() {
    float next = {};

    if (this->flag != 0) {
        CCharacter2::Step();
        this->angle += (3.0f * DEG_TO_RAD) * event_clock::StepFraction();
        next = this->angle;

        if (!(next <= PI)) {
            this->angle = next - TWO_PI;
        }
    }
}

int CGeoStone::CheckEvent(float *pos) {
    float position[4];

    if (this->flag == 0) {
        return false;
    }

    GetPosition(position);
    position[1] -= 20.0f;

    if (mgDistVector(pos, position) <= 30.0f) {
        return true;
    }

    return false;
}

void CGeoStone::Initialize() {
    CCharacter2::Initialize();
    this->flag = 0;
}

void CRandomCircle::Draw(float *view_pos) {
    int id = {};

    id = 0;

    do {
        if (active[id] != 0 && mgDistVector(view_pos, this->pos[id]) < 1000.0f) {
            model.SetPosition(this->pos[id]);
            model.SetRotation(0.0f, 0.0f, 0.0f);
            model.DrawDirect();
        }

        id += 1;
    } while (id < 3);
}

void CRandomCircle::Step() {
    model.Step();
}

void CRandomCircle::DrawSymbol(CMiniMapSymbol *mini_map) {
    int id = {};

    id = 0;

    do {
        if (active[id] != 0) {
            mini_map->DrawSymbol(this->pos[id], MINIMAP_SYMBOL_RANDOM_CIRCLE);
        }

        id += 1;
    } while (id < 3);
}

int CRandomCircle::CheckArea(float *pos, float radius) {
    int id = {};

    for (id = 0; id < 3; id++) {
        if (active[id] != 0 && mgDistVector(this->pos[id], pos) < radius) {
            return 0;
        }
    }

    return 1;
}

int CRandomCircle::GetPosition(float *out_pos, int index) {
    if (index == -1) {
        if (this->hit == -1) {
            return false;
        }

        sceVu0CopyVector(out_pos, this->pos[this->hit]);
        return true;
    }

    if (index < 0 || index >= 3) {
        return false;
    }

    sceVu0CopyVector(out_pos, this->pos[index]);
    return true;
}

int CRandomCircle::CheckEvent(float *pos) {
    int id = {};

    for (id = 0; id < 3; id++) {
        if (active[id] != 0 && mgDistVector(this->pos[id], pos) <= 20.0f) {
            hit = id;
            return id;
        }
    }

    hit = -1;
    return -1;
}

int CRandomCircle::SetCircle(float *pos) {
    int id = {};

    for (id = 0; id < 3; id++) {
        if (active[id] == 0) {
            sceVu0CopyVector(this->pos[id], pos);
            this->pos[id][3] = 1.0f;
            this->active[id] = 1;
            return id;
        }
    }

    return -1;
}

void CRandomCircle::Clear() {
    active[0] = false;
    active[1] = false;
    active[2] = false;
    hit = -1;
}

void CRandomCircle::Initialize() {
    model.Initialize();
    this->active[0] = false;
    this->active[1] = false;
    this->active[2] = false;
    this->hit = -1;
}

void CTreasureBox::Draw(float *view_pos) {
    float position[4];
    float rotation[4];

    if (this->frame != nullptr) {
        this->GetPosition(position);
        this->GetRotation(rotation);
        this->lid_frame->SetRotation(45.0f * (-PI * this->lid_open / 180.0f), 0.0f, 0.0f);
        this->lid_frame->SetPosition(0.0f, 9.0f, -7.4f);

        if (mgDistVector(view_pos, position) < 1000.0f) {
            this->model->SetPosition(position);
            this->model->SetRotation(rotation);
            this->model->DrawDirect();
            dc2::debug::DungeonStressBodyBounds(this->model->CObjectFrame::frame);
        }
    }
}

void CTreasureBox::DrawShadow(float *view_pos, std::span<const float> light_direction) {
    float position[4];
    float shadow_position[4];
    float rotation[4];

    if (this->model != nullptr) {
        sceVu0FVECTOR up = {0.0f, 1.0f, 0.0f, 0.0f};
        this->GetPosition(shadow_position);
        shadow_position[1] -= 20.0f;
        mgSetDropShadowMatrix(light_direction, shadow_position, up);
        this->GetPosition(position);
        position[1] += 2.0f;
        this->GetRotation(rotation);

        if (mgDistVector(view_pos, position) < 1000.0f) {
            this->model->SetPosition(position);
            this->model->SetRotation(rotation);
            this->model->DrawShadowDirect();
        }
    }
}

void CTreasureBoxManager::SetLargeModel(CCharacter2 *model, int tex_block) {
    mgCFrame     *frame = {};
    mgCFrame     *found = {};
    CTreasureBox *entry = {};
    int           i = {};

    this->tex_block = tex_block;
    this->model = model;
    frame = model->CObjectFrame::frame;

    if (frame != nullptr) {
        found = frame->SearchFrame("tbox1");

        if (found != nullptr) {
            entry = box;

            for (i = 0; i < TREASURE_BOX_MAX; i++) {
                entry->lid_frame = found;
                entry->frame = frame;
                entry->model = model;
                entry++;
            }
        }
    }
}

void CTreasureBoxManager::PutTreasureBox(int index, float *pos, float rot_y, int flags, int item0, int num0, int item1, int num1) {
    int           i = {};
    CTreasureBox *chest = {};

    if (index == -1) {
        i = 0;

        do {
            chest = &this->box[i];

            if (chest->state == TREASURE_BOX_STATE_NONE) {
                index = i;
                break;
            }

            i += 1;
        } while (i < TREASURE_BOX_MAX);
    }

    if (index < 0 || index >= TREASURE_BOX_MAX) {
        return;
    }

    if (near_box == index) {
        near_box = -1;
        interaction = {};
    }
    identities[index] = dc2::world::NewHandle(index);
    chest = &this->box[index];
    chest->lid_open = 0;
    chest->state = TREASURE_BOX_STATE_UNOPENED;
    chest->SetPosition(pos);
    chest->SetRotation(0.0f, rot_y, 0.0f);
    chest->flags = flags;
    chest->item[0] = item0;
    chest->item[1] = item1;
    chest->num[0] = num0;
    chest->num[1] = num1;
}

// Restored boxes are new runtime instances, even on the same dungeon floor.
void CTreasureBoxManager::RebindBoxes() {
    near_box = -1;
    interaction = {};
    for (int i = 0; i < TREASURE_BOX_MAX; ++i)
        identities[i] = box[i].state == TREASURE_BOX_STATE_NONE ? dc2::world::EntityHandle{} : dc2::world::NewHandle(i);
}

CTreasureBox *CTreasureBoxManager::Resolve(dc2::world::EntityHandle id) {
    if (!id || id.slot >= TREASURE_BOX_MAX || identities[id.slot] != id ||
        box[id.slot].state == TREASURE_BOX_STATE_NONE) return nullptr;
    return &box[id.slot];
}

int CTreasureBoxManager::CheckArea(float *pos, float radius) {
    float         chest_pos[4];
    int           i = {};
    CTreasureBox *slot = {};

    for (i = 0; i < 0x18; i++) {
        slot = &this->box[i];

        if (slot->state != TREASURE_BOX_STATE_NONE) {
            slot->GetPosition(chest_pos);

            if (mgDistVector(chest_pos, pos) < radius) {
                return 0;
            }
        }
    }

    return 1;
}

void CTreasureBoxManager::DrawMiniMapSymbol(CMiniMapSymbol *symbol_drawer) {
    float         chest_pos[4];
    int           i = {};
    CTreasureBox *slot = {};

    i = 0;

    do {
        slot = &this->box[i];

        if (slot->state == TREASURE_BOX_STATE_UNOPENED) {
            slot->GetPosition(chest_pos);
            symbol_drawer->DrawSymbol(chest_pos, MINIMAP_SYMBOL_TREASURE_BOX);
        }

        i += 1;
    } while (i < TREASURE_BOX_MAX);
}

void CTreasureBoxManager::Draw(float *view_pos) {
    int           i = {};
    CTreasureBox *slot = {};

    i = 0;

    do {
        slot = &this->box[i];

        if (slot->state != TREASURE_BOX_STATE_NONE) {
            dc2::debug::DungeonStressBodyScope body(dc2::debug::DungeonStressEntityKind::Chest, i);
            slot->Draw(view_pos);
        }

        i += 1;
    } while (i < TREASURE_BOX_MAX);
}

void CTreasureBoxManager::DrawShadow(float *view_pos) {
    float light_direction[4][4];
    float light_color[4][4];
    mgGetLight(light_direction, light_color);
    float shadow_direction[4] = {light_direction[0][0], light_direction[1][0], light_direction[2][0]};
    shadow_direction[1] = shadow_direction[1] < 0.0f ? -shadow_direction[1] : shadow_direction[1];

    if (shadow_direction[1] < 0.8f) {
        shadow_direction[1] = 0.8f;
    }

    int           i = {};
    CTreasureBox *slot = {};

    i = 0;

    do {
        slot = &this->box[i];

        if (slot->state != TREASURE_BOX_STATE_NONE) {
            slot->DrawShadow(view_pos, shadow_direction);
        }

        i += 1;
    } while (i < TREASURE_BOX_MAX);
}

int CTreasureBoxManager::PickupCollision(float *pos, CCPoly *polys, mgVu0FBOX box, int flag) {
    int           count = {};
    int           i = {};
    CTreasureBox *slot = {};
    float         chest_pos[4];
    float         rotation[4];

    i = 0;
    count = 0;

    do {
        slot = &this->box[i];

        if (slot->state != TREASURE_BOX_STATE_NONE) {
            slot->GetPosition(chest_pos);

            if (mgDistVector(chest_pos, pos) <= 40.0f) {
                this->col_frame->SetPosition(chest_pos);
                slot->GetRotation(rotation);
                this->col_frame->SetRotation(rotation);
                count += this->col_frame->PickUpNearPoly(&polys[count], box, flag);
            }
        }

        i += 1;
    } while (i < TREASURE_BOX_MAX);

    return count;
}

int CTreasureBoxManager::MimicCount() {
    int           count = {};
    int           i = {};
    CTreasureBox *slot = {};

    count = 0;
    i = 0;

    do {
        slot = &this->box[i];

        if (slot->state == TREASURE_BOX_STATE_UNOPENED && (slot->flags & TREASURE_BOX_FLAG_MIMIC)) {
            count += 1;
        }

        i += 1;
    } while (i < TREASURE_BOX_MAX);

    return count;
}

int CTreasureBoxManager::CheckEvent(float *pos, float dist) {
    float         chest_pos[4];
    float         nearest = {};
    int           i = {};
    CTreasureBox *slot = {};
    float         distance = {};

    int selected = -1;
    if (dc2::floor::CacheBlocked()) return dc2::dungeon::SelectChest(*this, -1);
    nearest = 9999.0f;
    i = 0;

    do {
        slot = &this->box[i];

        if (slot->state == TREASURE_BOX_STATE_UNOPENED) {
            slot->GetPosition(chest_pos);
            distance = mgDistVector(chest_pos, pos);

            if (distance < dist && nearest > distance) {
                nearest = distance;
                selected = i;
            }
        }

        i += 1;
    } while (i < TREASURE_BOX_MAX);

    return dc2::dungeon::SelectChest(*this, selected);
}

int GetGateKeyIndex(int dungeon, int floor) {
    if (dungeon == 4 && floor >= 17) {
        return ITEM_ID_ROPE;
    }

    return gatekey_index[dungeon];
}

int GetKeyDoorIndex(int dungeon, int floor) {
    if (dungeon == 4 && floor >= 17) {
        return ITEM_ID_WHITE_WIND_VASE;
    }

    return keydoor_key_index[dungeon];
}

int Lamb2WolfManager() {
    CBattleCharaInfo *info = {};
    int               form = {};
    CActionChara     *chara = {};
    mgCFrame         *wolf = {};
    mgCFrame         *lamb = {};
    mgCFrame         *object = {};
    float             rotation[4];

    info = GetBattleCharaInfo();

    if (info->chr_no != USER_CHARA_MONICA) {
        return -1;
    }

    form = info->equip[0].item_no;

    if (form != ITEM_ID_LAMBS_SWORD && form != ITEM_ID_ISLAND_KING) {
        return -1;
    }

    chara = static_cast<CActionChara *>(DngMainScene->GetCharacter(0));

    if (chara == nullptr) {
        return -1;
    }

    if (form == ITEM_ID_ISLAND_KING) {
        object = chara->SearchObject("parts01");

        if (object != nullptr) {
            object->GetRotation(rotation);
            rotation[1] += 16.0f * DEG_TO_RAD * event_clock::StepFraction();
            rotation[1] = mgAngleLimit(rotation[1]);
            object->SetRotation(rotation);
        }

        return 0;
    }

    lamb = chara->SearchObject("w15a");
    wolf = chara->SearchObject("w15b");

    if (lamb == nullptr || wolf == nullptr) {
        return -1;
    }

    if (GetTimeBand(DngMainScene->time) == MAP_TIME_BAND_NIGHT) {
        lamb->SetAttrParamDraw(0, 0);
        wolf->SetAttrParamDraw(1, 0);
        return 1;
    }

    lamb->SetAttrParamDraw(1, 0);
    wolf->SetAttrParamDraw(0, 0);
    return 0;
}

void LoopSoundManager(int sound_id) {
    (void) sound_id;
}

void BattleSoundManager() {
    BattleAreaBGMCtrl();
    StatusWarningSnd();
}

void StatusWarningSnd() {
    CBattleCharaInfo *info = {};
    float             ratio = {};

    if (!(DngMainScene->battle_area.pause_flag & DNG_PAUSE_PLAYER_STATUS)) {
        if (counter_1489 < 20) {
            counter_1489 += 1;
        } else {
            counter_1489 = 0;
            info = GetBattleCharaInfo();
            ratio = static_cast<float>(info->GetNowHp_i());
            ratio /= static_cast<float>(info->GetMaxHp_i());

            if (ratio > 0.0f && ratio < 0.3f) {
                sndSePlay(DngMainScene->se_battle_id, 10, 0);

                if (ratio < 0.15f) {
                    counter_1489 = 10;
                }
            }
        }
    }
}

void BattleAreaBGMCtrl() {
    CActionChara    *player = {};
    DNG_BATTLE_AREA *state = {};
    float            distance = {};
    int              phase = {};
    float            fade = {};
    float            rate = {};
    CScene          *scene = {};

    state = &DngMainScene->battle_area;
    player = static_cast<CActionChara *>(DngMainScene->GetCharacter(0));

    if (dngGetDebugInfo()->sound_flag == 0) {
        sndSeStop(EdEventInfo.snd_id[4], 0, 0);
        return;
    }

    distance = 9999999.0f;

    if (ActiveMonster != nullptr) {
        distance = ActiveMonster->IsBattleStyleDist();
    }

    if (distance <= 340.0f) {
        player->battle_stance = true;
    } else {
        player->battle_stance = false;
    }

    if (!(state->pause_flag & DNG_PAUSE_BATTLE_MUSIC) && state->boss_map == 0) {
        phase = state->battle_bgm_state;
        fade = state->battle_bgm_vol;

        if (phase == DNG_BGM_MAP) {
            if (!(340.0f < distance)) {
                state->battle_bgm_state = DNG_BGM_FADE_OUT_MAP;
            }
        }

        if (phase == DNG_BGM_BATTLE) {
            if (400.0f <= distance) {
                state->battle_bgm_state = DNG_BGM_FADE_OUT_BATTLE;
            }
        }

        switch (phase) {
            case DNG_BGM_FADE_OUT_MAP:
                fade += 0.05f;

                if (!(fade < 1.0f)) {
                    state->battle_bgm_state = DNG_BGM_BATTLE;
                    fade = 1.0f;
                    sndSePlay(EdEventInfo.snd_id[4], 0, 0);
                    DngMainScene->PauseBGM();
                }

                scene = DngMainScene;
                DngMainScene->GetActiveBgmInfo()->master_volf = 1.0f - fade;
                scene->SetVolfBGM(scene->GetActiveBgmInfo()->volf);
                state->battle_bgm_vol = fade;
                return;
            case DNG_BGM_FADE_OUT_BATTLE:
                fade -= 0.016666668f;

                if (fade <= 0.0f) {
                    state->battle_bgm_state = DNG_BGM_FADE_IN_MAP;
                    fade = 0.0f;
                    sndSeStop(EdEventInfo.snd_id[4], 0, 0);
                    DngMainScene->RePlayBGM();
                    scene = DngMainScene;
                    DngMainScene->GetActiveBgmInfo()->master_volf = 0.0f;
                    scene->SetVolfBGM(scene->GetActiveBgmInfo()->volf);
                } else {
                    sndSetSeVolf(EdEventInfo.snd_id[4], 0, fade, 0);
                }

                state->battle_bgm_vol = fade;
                return;
            case DNG_BGM_FADE_IN_MAP:
                rate = DngMainScene->GetActiveBgmInfo()->master_volf;
                rate += 0.033333335f;

                if (!(rate < 1.0f)) {
                    state->battle_bgm_state = DNG_BGM_MAP;
                    rate = 1.0f;
                }

                scene = DngMainScene;
                DngMainScene->GetActiveBgmInfo()->master_volf = rate;
                scene->SetVolfBGM(scene->GetActiveBgmInfo()->volf);
                break;
        }
    }
}

void ScriptDebugCommand(int command) {
    CBattleCharaInfo *info = {};

    info = GetBattleCharaInfo();

    switch (command) {
        case SCRIPT_DEBUG_COMMAND_RESTORE_HP:
            info->AddHp_Point(512.0f, -1.0f);
            info->ForceSet();
            break;
    }
}

void XChgMapLighting() {
    if (DngMainScene == nullptr) {
        return;
    }
    auto *map = DngMainScene->GetMap(DngMainScene->active_map);
    if (map == nullptr || map->map_info.lighting_info == nullptr || map->map_info.lighting_info_num < MAP_INFO_LIGHTING_MAX) {
        return;
    }
    auto           lighting = std::span(map->map_info.lighting_info, static_cast<std::size_t>(MAP_INFO_LIGHTING_MAX));
    constexpr auto half = static_cast<std::size_t>(MAP_INFO_LIGHTING_MAX / 2);
    for (std::size_t index = 0; index < half; ++index) {
        std::swap(lighting[index], lighting[index + half]);
    }
}

float XChgMapRotation(int index) {
    if (index < 0 || index > 3) {
        return 0.0f;
    }

    return xchg_rot_list[index];
}

int SearchMapEventParts(int kind, CMapParts **parts, float *rotation, int max) {
    char       name[64];
    int        result = {};
    CMap      *map = {};
    CMapParts *found = {};
    int        i = {};

    result = false;

    if ((map = DngMainScene->GetMap(DngMainScene->active_map)) == nullptr) {
        return false;
    }

    switch (kind) {
        case MAP_EVENT_PARTS_WAY_32:
            for (i = 0; i < 4; i++) {
                std::snprintf(name, sizeof(name), "way%d", i + 32);
                found = map->GetPlaceParts(name);

                if (found != nullptr) {
                    parts[0] = found;
                    *rotation = XChgMapRotation(i);
                    result = true;
                    parts[1] = nullptr;
                    break;
                }
            }

            break;
        case MAP_EVENT_PARTS_WAY_36:
            for (i = 0; i < 16; i++) {
                std::snprintf(name, sizeof(name), "way%d", i + 36);
                // A side exit can share the same oriented mesh as a campaign exit.
                int count = 0;
                auto *placed = map->GetPlacPartsTable(&count);
                for (int n = 0; placed && n < count; ++n) {
                    if (std::strcmp(placed[n].name, name) == 0 && !dc2::floor::IsBackExit(&placed[n])) {
                        found = &placed[n];
                        break;
                    }
                }
                if (found != nullptr) {
                    parts[0] = found;
                    *rotation = XChgMapRotation(i);
                    result = true;
                    parts[1] = nullptr;
                    break;
                }
            }

            break;
        case MAP_EVENT_PARTS_NONE:
            break;
    }

    return result;
}

static int SearchMapFlatPosition(sceVu0FVECTOR out_pos, CAutoMapGen *map_gen, int part_attempts) {
    float       center[4];
    float       from[4];
    float       to[4];
    CCPoly      polys[128];
    mgVu0FBOX   box{};
    int         hit_polys[32];
    float       hit_points[32][4];
    float       found[4];
    CMapParts  *parts = {};
    int         place_num = {};
    int         poly_num = {};
    CMapParts  *place_parts = {};
    int         attempt = {};
    CMap       *map = {};
    int         hit_num = {};
    int         attr = {};
    int         axis = {};
    CMap *const scene_map = DngMainScene->GetMap(DngMainScene->active_map);

    if ((map = scene_map) == nullptr) {
        return false;
    }

    place_parts = scene_map->GetPlacPartsTable(&place_num);

    if (place_parts == nullptr) {
        return false;
    }

    if (place_num <= 0) {
        return false;
    }

    int populated = 0;
    while (populated < place_num && place_parts[populated].name[0] != 0) {
        ++populated;
    }
    if (populated == 0) {
        return false;
    }

    box.min[3] = box.max[3] = center[3] = from[3] = to[3] = 1.0f;

    for (int part_attempt = 0; part_attempt < part_attempts; ++part_attempt) {
        parts = &place_parts[iRand(populated)];
        attr = 0;

        if (map_gen != nullptr) {
            for (const auto &cell : map_gen->GridCells()) {
                if (cell.parts_no >= 0 && cell.parts == parts) {
                    attr = cell.attr;
                    break;
                }
            }
        }

        if (attr & AUTOMAP_ATTR_HIDE) {
            continue;
        }

        parts->GetPosition(center);

        for (axis = 0; axis < 3; axis++) {
            if (axis == 1) {
                box.max[axis] = 4160.0f + center[axis];
                box.min[axis] = center[axis] - 4160.0f;
            } else {
                box.max[axis] = 100.0f + center[axis];
                box.min[axis] = center[axis] - 100.0f;
            }
        }

        poly_num = map->GetColPoly(polys, box, 128);

        for (attempt = 0; attempt < 16; attempt++) {
            sceVu0CopyVector(from, center);
            from[0] += fRand(320.0f) - 160.0f;
            from[2] += fRand(320.0f) - 160.0f;
            sceVu0CopyVector(to, from);
            from[1] += 4200.0f;
            to[1] -= 4200.0f;
            hit_num = CheckHits(polys, poly_num, from, to, 32, hit_polys, hit_points, 0, 0);

            for (int i = 0; i < hit_num; i++) {
                short area_kind = polys[hit_polys[i]].area_kind;

                if (area_kind == COL_AREA_NO_PLACE) {
                    break;
                }

                if (area_kind == COL_AREA_FLAT) {
                    sceVu0CopyVector(from, hit_points[i]);
                    sceVu0CopyVector(to, hit_points[i]);
                    from[1] += 10.0f;
                    to[1] -= 10.0f;

                    if (CheckHit(polys, poly_num, from, to, found, 1, 1) >= 0) {
                        sceVu0CopyVector(out_pos, found);
                        out_pos[3] = 1.0f;
                        return true;
                    }
                }
            }
        }

    }
    return false;
}

int SearchMapFlatPosition(sceVu0FVECTOR out_pos, CAutoMapGen *map_gen) {
    return SearchMapFlatPosition(out_pos, map_gen, 1001);
}

int GetDungeonEventPoint(float *out_pos, float *out_rot, int kind) {
    float euler[4];

    if (kind == DUNGEON_EVENT_POINT_PLAYER) {
        CCharacter2 *player = DngMainScene->GetCharacter(0);

        if (player == nullptr) {
            return false;
        }

        player->GetPosition(out_pos);
        out_pos[0] = static_cast<int>((80.0f + out_pos[0]) / 160.0f) * 160;
        out_pos[1] = 0.0f;
        out_pos[2] = static_cast<int>((80.0f + out_pos[2]) / 160.0f) * 160;
        *out_rot = 0.0f;
    }

    if (kind == DUNGEON_EVENT_POINT_WAY_32) {
        CMapParts *parts[8];
        float      rotation[8];
        CMap      *map = DngMainScene->GetMap(DngMainScene->active_map);

        if (map == nullptr) {
            return false;
        }

        if (SearchMapEventParts(MAP_EVENT_PARTS_WAY_32, parts, rotation, 8) <= 0) {
            return false;
        }

        CMapParts *found = parts[0];
        found->GetPosition(out_pos);
        *out_rot = rotation[0];
        CSceneEventData *event = &DngMainScene->event_data;
        event->map_event.parts_no = map->ConvertParts(found);
        EdEventInfo.dng_event_parts = found;
        EdEventInfo.dng_event_found = true;
    }

    if (kind == DUNGEON_EVENT_POINT_WAY_36) {
        CMapParts *parts[16];
        float      rotation[16];
        CMap      *map = DngMainScene->GetMap(DngMainScene->active_map);

        if (map == nullptr) {
            return false;
        }

        if (SearchMapEventParts(MAP_EVENT_PARTS_WAY_36, parts, rotation, 16) <= 0) {
            return false;
        }

        CMapParts *found = parts[0];
        found->GetPosition(out_pos);
        *out_rot = rotation[0];
        CSceneEventData *event = &DngMainScene->event_data;
        event->map_event.parts_no = map->ConvertParts(found);
        EdEventInfo.dng_event_parts = found;
        EdEventInfo.dng_event_found = true;
    }

    if (kind == DUNGEON_EVENT_POINT_TREASURE_BOX) {
        DNG_BATTLE_AREA *area = &DngMainScene->battle_area;

        if (area == nullptr) {
            return false;
        }

        CTreasureBoxManager *boxes = area->treasure_box;

        if (boxes == nullptr) {
            return false;
        }

        CTreasureBox *box = boxes->Resolve(boxes->interaction);

        if (box == nullptr) {
            return false;
        }

        box->GetPosition(out_pos);
        box->GetRotation(euler);
        *out_rot = euler[1];
    }

    return true;
}

void PickupRandomItemCheckMax(TRESURE_BOX_FLOOR_INFO *table, int floor_index) {
    TRESURE_BOX_GROUP *group = {};
    int                count = {};
    int                i = {};
    int                j = {};
    int                id = {};

    table->rank_max = 0;
    table->rank_min = 0;
    count = table->floor[floor_index].group_num;

    for (i = 0; i < count; i++) {
        id = table->floor[floor_index].group_id[i];
        group = table->group;

        while (1) {
            if (group->group_id == id) {
                break;
            }

            group++;
        }

        for (j = 0; j < group->item_num; j++) {
            if (group->item[j].rank > table->rank_max) {
                table->rank_max = group->item[j].rank;
            }

            if (group->item[j].rank < table->rank_min) {
                table->rank_min = group->item[j].rank;
            }
        }
    }
}

TRESURE_BOX_ITEM *PickupRandomItem(TRESURE_BOX_FLOOR_INFO *table, int floor_index, int value) {
    int                want_higher = {};
    TRESURE_BOX_GROUP *group = {};
    TRESURE_BOX_ITEM  *entry = {};
    int                i = {};
    int                id = {};

    want_higher = 1;

    if (value < 0) {
        want_higher = 0;
        value = -value;
    }

    if (table->rank_max < value) {
        value = table->rank_max;
    }

    if (value < table->rank_min) {
        value = table->rank_min;
    }

    while (1) {
        id = table->floor[floor_index].group_id[iRand(table->floor[floor_index].group_num)];
        group = table->group;
        i = 0;

        for (;;) {
            if (group->group_id == id) {
                break;
            }

            i++;
            group++;

            if (i >= table->group_num) {
                dc2::log::PrintGame("ERR:GROUP_ID OVER!! %d\n", i);

                while (1) {
                }
            }
        }

        entry = &group->item[iRand(group->item_num)];

        if (want_higher) {
            if (entry->rank >= value) {
                return entry;
            }
        } else if (entry->rank <= value) {
            return entry;
        }
    }
}

int CheckObjectPutArea(float *pos) {
    float      position[4];
    CMapParts *object = {};

    if (!DngMainScene->battle_area.treasure_box->CheckArea(pos, 40.0f)) {
        return false;
    }

    if (!RandomCircle.CheckArea(pos, 40.0f)) {
        return false;
    }

    if ((object = AutoMapGen.gio_parts) != nullptr) {
        object->GetPosition(position);
        position[3] = 1.0f;

        if (mgDistVector(position, pos) < 40.0f) {
            return false;
        }
    }

    return (AutoMapGen.SearchRandomStone(pos, 40.0f) != nullptr) ^ 1;
}

float ScanEyePoint(float *eye_pos) {
    float     position[4];
    float     hit[4];
    CCPoly    polys[128];
    mgVu0FBOX box{};
    float     direction[4];
    float     rotated[4];
    float     rotation[4][4];
    float     identity[4][4];
    float     angle = {};
    CMap     *map = {};
    int       poly_count = {};
    int       i = {};
    float     z = {};

    angle = 0.0f;
    sceVu0CopyVector(position, eye_pos);
    position[1] += 20.0f;
    map = DngMainScene->GetMap(DngMainScene->active_map);

    if (map == nullptr) {
        return angle;
    }

    box.max[0] = 200.0f + position[0];
    box.min[0] = position[0] - 200.0f;
    box.max[1] = 200.0f + position[1];
    box.min[1] = position[1] - 200.0f;
    z = position[2];
    box.max[3] = 1.0f;
    box.min[3] = 1.0f;
    box.max[2] = 200.0f + z;
    box.min[2] = z - 200.0f;
    poly_count = map->GetColPoly(polys, box, 128);
    *reinterpret_cast<DngEventVector *>(direction) = *reinterpret_cast<DngEventVector *>(at_1936__2);
    sceVu0UnitMatrix(identity);
    i = 0;

    while (1) {
        sceVu0RotMatrixY(rotation, identity, angle);
        sceVu0ApplyMatrix(rotated, rotation, direction);
        rotated[0] += position[0];
        rotated[2] += position[2];

        if (CheckHit(polys, poly_count, position, rotated, hit, 0, 0) < 0) {
            return angle;
        }

        dc2::log::PrintGame("-------------------------> hit %.2f,%.2f\n", position[0], position[2]);
        angle += PI / 8.0f;
        angle = mgAngleLimit(angle);
        i++;

        if (i >= 16) {
            return angle;
        }
    }
}

void AutoSetTreasureBox(int id, float *position, float power) {
    DngMainScene->battle_area.treasure_box->PutTreasureBox(-1, position, power, 0x41, id, 1, -1, 0);
}

void AutoSetTreasureBox() {
    if (dc2::floor::BackFloor()) return;
    DNG_BATTLE_AREA     *area = &DngMainScene->battle_area;
    CTreasureBoxManager *manager = DngMainScene->battle_area.treasure_box;
    int                  stage = DngSaveDataDungeon->stage_id;
    u32                  floor = DngSaveDataDungeon->floor_id[stage];
    float                event_pos[4];
    float                event_rot = {};
    float                angle = {};
    int                  box = {};
    int                  i = {};

    GetDungeonEventPoint(event_pos, &event_rot, DUNGEON_EVENT_POINT_WAY_32);
    event_pos[3] = 1.0f;
    float      pos[4];
    float      mimic_pos[4];
    const auto path = std::format("dungeon/cfg_file/tbox_d0{}.cfg.json", stage + 1);
    auto       table = std::make_unique<TRESURE_BOX_FLOOR_INFO>();
    auto      *info = table.get();
    if (!dc2::dungeon::LoadTreasureBoxInfo(*info, path)) {
        return;
    }
    PickupRandomItemCheckMax(info, floor);

    for (box = dungeon_lab::active ? 2 : 0; box < (dungeon_lab::active ? 3 : 8); box++) {
        int searching = true;

        while (searching) {
            if (SearchMapFlatPosition(pos, &AutoMapGen) && !(mgDistVector(event_pos, pos) <= 320.0f) &&
                manager->CheckArea(pos, 60.0f)) {
                angle = (2.0f * (PI * static_cast<float>(rand()))) / 2.1474836e9f - PI;
                int flags = {};
                int num0 = 1;
                int item0 = 0;
                int item1 = -1;
                int num1 = 1;

                if (box < 2) {
                    if (box == 0) {
                        item0 = ITEM_ID_MAGIC_CRYSTAL;
                    }

                    if (box == 1) {
                        item0 = ITEM_ID_MAP;
                    }

                    flags = 0x41;
                } else {
                    int roll = iRand(100);
                    flags = 1;

                    if (roll > 92) {
                        flags = 2;
                    }

                    if (roll > 96) {
                        flags = 4;
                    }

                    switch (iRand(3)) {
                        default:
                            flags |= 8;
                            break;
                        case 1:
                            flags |= 0x10;
                            break;
                        case 2:
                            flags |= 0x20;
                            break;
                    }

                    roll = iRand(100);
                    int kind = 0x40;

                    if (roll > 94) {
                        kind = 0x200;
                    }

                    if (roll > 96) {
                        kind = 0x80;
                    }

                    flags |= kind;

                    if (flags & TREASURE_BOX_FLAG_TWO_ITEMS) {
                        TRESURE_BOX_ITEM *item = PickupRandomItem(info, floor, 60);
                        item0 = item->item_no;
                        num0 = item->num;
                        item = PickupRandomItem(info, floor, -50);
                        item1 = item->item_no;
                        num1 = item->num;
                        angle = ScanEyePoint(pos);
                    } else {
                        TRESURE_BOX_ITEM *item = {};

                        if (flags & 2) {
                            item = PickupRandomItem(info, floor, -30);
                        } else {
                            item = PickupRandomItem(info, floor, (iRand(100) + iRand(100)) / 2);
                        }

                        item0 = item->item_no;
                        num0 = item->num;
                    }
                }

                if (num0 >= 3 && num0 < 10) {
                    num0 += iRand(3) - 1;
                }

                if (num0 >= 10) {
                    num0 = static_cast<int>(0.8f * static_cast<float>(num0) + fRand(0.4f * static_cast<float>(num0)) + 0.5f);
                }

                if (num1 >= 3 && num1 < 10) {
                    num1 += iRand(3) - 1;
                }

                if (num1 >= 10) {
                    num1 = static_cast<int>(0.8f * static_cast<float>(num1) + fRand(0.4f * static_cast<float>(num1)) + 0.5f);
                }

                manager->PutTreasureBox(-1, pos, angle, flags, item0, num0, item1, num1);
                searching = false;
            }
        }
    }

    for (i = 0; i < ActiveMonster->locate.Count(); i++) {
        int monster_id = ActiveMonster->locate.roster[i].monster_id;

        if (monster_id >= MONSTER_ID_MIMIC_FIRST && monster_id <= MONSTER_ID_MIMIC_LAST) {
            int placed = false;
            int param = ActiveMonster->locate.roster[i].param;

            do {
                if (SearchMapFlatPosition(mimic_pos, &AutoMapGen) && !(mgDistVector(event_pos, mimic_pos) <= 320.0f) &&
                    CheckObjectPutArea(mimic_pos)) {
                    manager->PutTreasureBox(-1, mimic_pos,
                                            (2.0f * (PI * static_cast<float>(rand()))) / 2.1474836e9f - PI,
                                            TREASURE_BOX_FLAG_MIMIC | 1, monster_id, param, -1, 0);
                    placed = true;
                }
            } while (!placed);
        }
    }

    int circle_num = 0;

    if (iRand(100) > 75) {
        circle_num++;
    }

    if (iRand(100) > 80) {
        circle_num++;
    }

    if (iRand(100) > 90) {
        circle_num++;
    }

    if (dungeon_lab::active) circle_num = 1;
    for (int circle = 0; circle < circle_num; circle++) {
        int retry = 0;

        while (1) {
            if (!SearchMapFlatPosition(pos, &AutoMapGen)) {
                break;
            }

            if (mgDistVector(event_pos, pos) <= 320.0f) {
                continue;
            }

            if (CheckObjectPutArea(pos)) {
                RandomCircle.SetCircle(pos);
                break;
            }

            retry++;

            if (retry > 100) {
                break;
            }
        }
    }

    int geo_stone = area->floor_manager.IsGeoStone(floor);

    if (geo_stone && (DngSaveDataDungeon->GetFloorInfoPtr(stage, floor)->flag & DNG_FLOOR_FLAG_GEOSTONE_FOUND)) {
        geo_stone = 0;
    }

    if (dungeon_lab::active) geo_stone = 1;
    while (geo_stone) {
        if (!SearchMapFlatPosition(pos, &AutoMapGen)) {
            break;
        }

        if (CheckObjectPutArea(pos) && !(mgDistVector(event_pos, pos) <= 320.0f)) {
            pos[1] += 20.0f;
            pos[3] = 1.0f;
            CGeoStone *stone = &GeoStone;
            stone->SetPosition(pos);
            stone->angle = 0.0f;
            stone->flag = true;
            stone->anime = true;

            if (AutoMapGen.gio_parts != nullptr) {
                AutoMapGen.gio_parts->SetPosition(pos);
            }

            break;
        }
    }

    for (int stone_no = 0; stone_no < 12 && AutoMapGen.random_stone[stone_no] != nullptr;) {
        if (!SearchMapFlatPosition(pos, &AutoMapGen)) {
            break;
        }

        if (CheckObjectPutArea(pos) && !(mgDistVector(event_pos, pos) <= 320.0f)) {
            AutoMapGen.random_stone[stone_no]->SetPosition(pos);
            stone_no++;
        }
    }

    while (AutoMapGen.door_room >= 0) {
        if (!SearchMapFlatPosition(pos, &AutoMapGen)) {
            break;
        }

        if (CheckObjectPutArea(pos) && !(mgDistVector(event_pos, pos) <= 320.0f)) {
            AUTOMAP_ROOM *room = &AutoMapGen.room[AutoMapGen.door_room];
            int           x = static_cast<int>((pos[0] + 0.5f * AutoMapGen.cell_w) / AutoMapGen.cell_w);
            int           y = static_cast<int>((pos[2] + 0.5f * AutoMapGen.cell_d) / AutoMapGen.cell_d);

            if (room->x > x || x >= room->x + room->w || room->y > y || room->y + room->h <= y) {
                manager->PutTreasureBox(-1, pos, 0.0f, 1, GetKeyDoorIndex(stage, floor), 1, -1, 0);
                break;
            }
        }
    }
    if (dungeon_lab::active) {
        dungeon_lab::healingFallback = false;
        if (!AutoMapGen.healing_point.enable) {
            for (int j=0; j<128; ++j) {
                if (!SearchMapFlatPosition(pos, &AutoMapGen, 16) || !CheckObjectPutArea(pos) ||
                    mgDistVector(event_pos,pos) < 320.0f) continue;
                HealingEffectMan.Set(pos);
                AutoMapGen.healing_point.enable = 1;
                dungeon_lab::healingFallback = true;
                break;
            }
        }
    }
    dc2::debug::DungeonStressAfterTreasures();
}

void CreatMonsterFloorInfo(char *script, int length);

namespace {
struct FloorMonsterSpawn {
    int refer;
    int param;
};

bool AwayFromSpawn(CMonsterMan &manager, float *position) {
    for (int slot = 0; slot < PortMonsterActiveLimit(); ++slot) {
        auto *monster = manager.GetActiveMonster(slot);
        if (monster != nullptr && monster->state == ACTIVE_MONSTER_LIVE) {
            float other_position[4];
            monster->GetPosition(other_position);
            if (mgDistVector(other_position, position) < 64.0f) {
                return false;
            }
        }
    }
    return true;
}

void PlaceBonusMonsters(CMonsterMan &manager, std::span<const FloorMonsterSpawn> roster, float *entrance,
                        MonsterDensity density) {
    if (roster.empty()) {
        return;
    }
    const int regular = static_cast<int>(roster.size());
    const int bonus = density == MonsterDensity::Double ? regular : (regular + 1) / 2;
    float direction[4] = {};
    for (int index = 0; index < bonus && manager.SearchActiveMonsterBlock() >= 0; ++index) {
        const auto &entry = roster[index % regular];
        for (int attempt = 0; attempt < 16; ++attempt) {
            float position[4];
            if (!SearchMapFlatPosition(position, &AutoMapGen, 4) || mgDistVector(entrance, position) <= 520.0f ||
                !CheckObjectPutArea(position) || !AwayFromSpawn(manager, position)) {
                continue;
            }
            if (auto *monster = manager.SetActiveMonster(entry.refer, position, direction, -1)) {
                monster->locate_param = entry.param;
            }
            break;
        }
    }
}
} // namespace

namespace dungeon_lab {
static bool reported = false;
static int key = -1;

void Report() {
    if (!reported) tape::Begin(stage);
    float pos[4]{};
    MainChara__2->GetPosition(pos);
    tape::Checkpoint(stage, wave, ActiveMonster->GetMonsterNum(-1.0f), pos);
    // Offscreen roster verification only. Exercise the normal death and
    // slot release path without needing a combat macro for every species.
    if (sweep && reported && wave > 0) {
        static int ticks{};
        if (++ticks % 15 == 0) {
            for (int slot = 0; slot < PortMonsterActiveLimit(); ++slot) {
                auto *m = ActiveMonster->GetActiveMonster(slot);
                if (!m || m->state != ACTIVE_MONSTER_LIVE) continue;
                m->life = 0;
                m->state = ACTIVE_MONSTER_DEAD;
                m->dead_alpha = 3;
            }
        }
    }
    if (reported) return;
    reported = true;
    if (armory) {
        int weapons = 0, freeSlots = 0;
        for (int id : dc2::catalog::ItemIds())
            if ((id <= 110 || id >= ITEM_EXTENSION_FIRST) && GetWeaponInfoData(id) && DngUserData->GetNumSameItem(id)) ++weapons;
        for (int i = 0; i < GetNowBagMax(ITEM_BOARD_MAIN); ++i)
            if (DngUserData->used_data[i].item_no <= 0) ++freeSlots;
        std::fprintf(stderr, "lab arsenal weapons=%d free=%d\n", weapons, freeSlots);
    }
    if (progressive) {
        for (int id : {USER_CHARA_MAX, USER_CHARA_MONICA}) {
            const auto &h = *DngUserData->GetCharaDataPtr(id);
            const auto &a = h.equip[CHARA_EQUIP_MELEE];
            const auto &b = h.equip[CHARA_EQUIP_SUB];
            std::fprintf(stderr, "lab kit stage=%d actor=%d hp=%.0f def=%d weapons=%d,%d whp=%.0f,%.0f\n",
                         stage,id,h.hp.now,h.defence,a.item_no,b.item_no,a.data.weapon.whp.now,b.data.weapon.whp.now);
        }
        auto &r = DngUserData->robo_data;
        int capacity{};
        const int used = CheckNowRoboUseCapacity(&r, &capacity);
        std::fprintf(stderr, "lab ridepod stage=%d core=%d capacity=%d/%d energy=%.0f parts=%d,%d,%d,%d\n",
                     stage,DngUserData->CheckRobotCore(),used,capacity,r.hp.now,r.parts[0].item_no,
                     r.parts[1].item_no,r.parts[2].item_no,r.parts[3].item_no);
    }
    CMapParts *parts[16]{};
    float turns[16]{};
    const int exits = SearchMapEventParts(MAP_EVENT_PARTS_WAY_36, parts, turns, 16);
    std::fprintf(stderr,"lab gate=%d\n",exits);
    std::fprintf(stderr,"lab chest=%d fallback=%d\n", int(TreasureBoxMan->box[0].state), int(healingFallback));
    std::fprintf(stderr, "lab ready stage=%d rooms=%d pool=%d stone=%d aura=%d key=%d roster=%zu live=%d\n",
        stage, AutoMapGen.room_num, int(AutoMapGen.healing_point.enable), int(GeoStone.flag),
        int(RandomCircle.active[0]), key, roster.size(), ActiveMonster->GetMonsterNum(-1.0f));
}

bool SpawnWave() {
    delay = 0;
    float origin[4]{}, angle{}, position[4]{}, direction[4]{};
    if (wave && MainChara__2) MainChara__2->GetPosition(origin);
    else GetDungeonEventPoint(origin, &angle, DUNGEON_EVENT_POINT_WAY_32);
    origin[3] = 1;
    int placed = 0;
    for (int attempt = 0; attempt < 256 && cursor < roster.size() && placed < waveSize; ++attempt) {
        if (!SearchMapFlatPosition(position, &AutoMapGen, 16) || mgDistVector(origin, position) <= 400.0f ||
            !CheckObjectPutArea(position) || !AwayFromSpawn(*ActiveMonster, position)) continue;
        const int id = roster[cursor];
        const int ref = ActiveMonster->SearchBaseIndex(id);
        if (ref < 0) break;
        const auto spawningScene = DngMainScene->GetSceneView();
        const auto variant = dc2::content::FloorEnemy(stage, DngSaveDataDungeon->floor_id[stage], id, 0);
        auto *monster = ActiveMonster->SetActiveMonster(ref, position, direction, -1, variant ? &*variant : nullptr);
        if (!DngMainScene || spawningScene.Get() != DngMainScene) return false;
        if (!monster) break;
        // Replays may explicitly exercise the roster outside camera range.
        const auto *simulate = std::getenv("DC2_LAB_SIMULATE_ROSTER");
        if (simulate && std::string_view(simulate) == "1") monster->attrib |= MONSTER_ATTRIB_ALWAYS_VIEW;
        monster->locate_param = placed;
        if (cursor == 0) {
            key = GetGateKeyIndex(stage, DngSaveDataDungeon->floor_id[stage]);
            monster->gate_key = key;
        }
        ++cursor;
        ++placed;
    }
    if (placed) ++wave;
    std::fprintf(stderr, "lab wave stage=%d wave=%d spawned=%d progress=%zu/%zu\n",stage,wave,placed,cursor,roster.size());
    return placed != 0;
}
} // namespace dungeon_lab

void AutoSetMonster() {
    if (dungeon_lab::active) {
        BattleAreaScene->battle_clear = false;
        BattleAreaScene->minimap_reveal |= MINIMAP_REVEAL_SYMBOLS | MINIMAP_REVEAL_ROOMS;
        dungeon_lab::SpawnWave();
        return;
    }
    if (dc2::debug::RosterStressPlaceMonsters() || dc2::debug::DungeonStressPlaceMonsters()) {
        return;
    }
    float           event_point[4] = {};
    float           position[4];
    float           direction[4];
    float           event_extra[4];
    int             i = {};
    int             placed = {};
    CActiveMonster *monster = {};
    int             dungeon = {};
    int             floor_id = {};
    int             spawn_count = {};
    int             base_id = {};
    int             gate_key = {};

    if (ActiveMonster != nullptr) {
        DngMainScene->battle_area.battle_clear = false;
        dungeon = DngSaveDataDungeon->stage_id;
        spawn_count = ActiveMonster->locate.Count();
        floor_id = DngSaveDataDungeon->floor_id[DngSaveDataDungeon->stage_id];

        if (spawn_count > PortMonsterActiveLimit()) {
            spawn_count = PortMonsterActiveLimit();
        }

        const bool have_entrance = GetDungeonEventPoint(event_point, &event_extra[3], DUNGEON_EVENT_POINT_WAY_32) != 0;
        event_point[3] = 1.0f;
        const MonsterDensity density = PortMonsterDensity();
        const bool back = dc2::floor::BackFloor();
        if (back) BattleAreaScene->minimap_reveal |= MINIMAP_REVEAL_SYMBOLS | MINIMAP_REVEAL_ROOMS;
        const bool add_bonus = !back && density != MonsterDensity::Normal && have_entrance;
        int guards = 0;
        std::vector<FloorMonsterSpawn> roster;
        if (add_bonus) roster.reserve(spawn_count);
        const auto spawningScene = DngMainScene->GetSceneView();
        dc2::world::EntityHandle backKeyCarrier;
        bool needsKey = !back;
        std::unordered_map<int, int> occurrences;

        for (i = 0; i < spawn_count && guards < 3; i++) {
            placed = false;
            int attempts = 0;
            do {
                if (SearchMapFlatPosition(position, &AutoMapGen, back ? 16 : 1001) != 0) {
                    rand();
                    direction[3] = 0.0f;
                    direction[2] = 0.0f;
                    direction[1] = 0.0f;
                    direction[0] = 0.0f;

                    if (!(mgDistVector(event_point, position) <= 520.0f) &&
                        CheckObjectPutArea(position) != 0) {
                        base_id = ActiveMonster->locate.roster[i].monster_id;

                        if (base_id >= MONSTER_ID_MIMIC_FIRST && base_id <= MONSTER_ID_MIMIC_LAST) {
                            placed = true;
                        } else {
                            const int refer = ActiveMonster->SearchBaseIndex(base_id);
                            // Count successful placements by species. No extra RNG draws or persistent IDs.
                            const auto variant = back || DngMainScene->battle_area.boss_map || dc2::floor::InTrial()
                                ? std::nullopt
                                : dc2::content::FloorEnemy(dungeon, floor_id, base_id, occurrences[base_id]);
                            monster = ActiveMonster->SetActiveMonster(refer, position, direction, -1,
                                                                     variant ? &*variant : nullptr);
                            if (!DngMainScene || spawningScene.Get() != DngMainScene) return;
                            // Retrying a different position cannot fix missing models or slots.
                            if (!monster) break;
                            placed = true;
                            ++occurrences[base_id];
                            monster->locate_param = ActiveMonster->locate.roster[i].param;
                            if (add_bonus && monster->tbl != nullptr && !monster->tbl->boss) {
                                roster.push_back({refer, monster->locate_param});
                            }

                            if (back) {
                                ++guards;
                                monster->life += dc2::floor::InTrial() ? monster->life : monster->life / 2;
                                monster->max_life = monster->life;
                                monster->reward_exp *= 2;
                                monster->reward_money *= 2;
                            } else if (needsKey) {
                                needsKey = false;
                                gate_key = GetGateKeyIndex(dungeon, floor_id);

                                if (gate_key != -1) {
                                    monster->gate_key = gate_key;
                                }
                            } else if (monster->tbl && !monster->tbl->boss && monster->gate_key <= 0) {
                                backKeyCarrier = DngMainScene->Actors().Capture(monster->chara_type);
                            }
                        }
                    }
                }
            } while (!placed && ++attempts < (back ? 64 : 512));
        }
        if (auto *carrier = dynamic_cast<CActiveMonster *>(DngMainScene->Actors().Resolve(backKeyCarrier));
            carrier && dc2::floor::HasBackGate() && dc2::floor::GateLocked())
            carrier->gate_key = ITEM_ID_BACK_ROOM_KEY;
        if (add_bonus && !DngMainScene->battle_area.boss_map) {
            PlaceBonusMonsters(*ActiveMonster, roster, event_point, density);
        }
    }
}

void AutoSetMonster(int base_index, float *position, float *direction, int option) {
    int             index = {};
    CActiveMonster *monster = {};

    if (ActiveMonster != nullptr) {
        DngMainScene->battle_area.battle_clear = false;
        index = ActiveMonster->SearchBaseIndex(base_index);

        if (index != -1) {
            monster = ActiveMonster->SetActiveMonster(index, position, direction, -1);

            if (monster != nullptr) {
                monster->locate_param = option;
            }
        }
    }
}

void DungeonFloorInit();

void DungeonFloorFinish() {
}

void LoadDungeonMapFile(char *map_name, char *cfg_name, int gen_flag) {
    dc2::sphida::revisiting = false;
    PrewarmLensFlareTargets();
    mgCMemory           *stack = {};
    u_long128           *image = {};
    mgCTextureManager   *textures = {};
    int                  new_map = {};
    int                  image_size = {};
    CMap                *map = {};
    int                  box = {};
    mgCCamera           *camera = {};
    int                  map_no = {};
    CTreasureBoxManager *boxes = {};
    int                  cell = {};
    int                  snd_id = {};
    int                  stage_size = {};
    int                  seal = {};
    int                  step = {};
    int                  bgm_no = {};
    u_long128           *stage_image = {};
    int                  room = {};

    DNG_BATTLE_AREA *area = &DngMainScene->battle_area;
    DngMainScene->battle_area.battle_clear = true;
    area->battle_clear = true;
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
    area->pause_flag |= DNG_PAUSE_PLAYER_STATUS;
    if (!dc2::floor::BackFloor()) CheckItemDngKey();
    mgInitLighting();
    DngMainScene->AutoChangeEnvOffset(0);
    CommonStageClassInit();
    ReEquipFishingGameWeapon();
    int stage = DngSaveDataDungeon->stage_id;
    int floor = DngSaveDataDungeon->floor_id[stage];
    NowFloorInfoPtr = DngSaveDataDungeon->GetFloorInfoPtr(stage, floor);
    seal = area->floor_manager.IsSealFloor(floor);

    if (0 < seal) {
        area->floor_status |= 1 << (seal - 1);
    }

    area->pause_flag |= DNG_PAUSE_MINIMAP;

    if (cfg_name != nullptr) {
        area->pause_flag &= ~DNG_PAUSE_MINIMAP;

        if (party::HasPassive(GetBattleCharaInfo()->GetNowNPC(), 9)) {
            area->minimap_reveal |= 1;
        }
    }

    DngMainScene->StopSeSrc();
    sndSeAllStop(-1);
    sndStopVoice(1);
    snd_id = GetMapSndDataID(SearchMapNo(map_name));
    DngMainScene->LoadSound(snd_id, dc2::dungeon::ReadStorage());

    if (DngMainScene->skip_load_bgm == 0) {
        bgm_no = DngMainScene->GetDefBgmNo(snd_id);

        if (bgm_no == -1) {
            DngMainScene->StopBGM(0);
        }

        if (DngMainScene->CheckLoadBGM(bgm_no) == 0 || bgm_no == 9999) {
            DngMainScene->PlayBGM(0, -1, 1.0f);
        } else {
            DngMainScene->StopBGM(0);
            sndStep(2.0f);

            if (DngMainScene->LoadBGM(bgm_no, dc2::dungeon::ReadStorage())) {
                DngMainScene->PlayBGM(0, -1, 1.0f);

                if (bgm_no == 0) {
                    DngMainScene->AutoChangeBGMVol(1);
                    DngMainScene->StepSnd();
                    sndStep(2.0f);
                }
            }
        }
    } else {
        DngMainScene->skip_load_bgm = 0;
    }

    if (strcmp(area->map_name, map_name) == 0) {
        new_map = false;
    } else {
        dc2::text::Copy(area->map_name, dc2::text::View(map_name));
        new_map = true;
    }

    if (new_map) {
        map_no = SearchMapNo(map_name);

        if (map_no < 0) {
            dc2::log::PrintGame("NOT MAP ENTRY !! %s\n", map_name);
        }

        SCN_LOADMAP_INFO2 load_info;
        MainMapInfo.map_no = 0;
        MainMapInfo.stack_no = 1;
        MainMapInfo.efp_tex_block = 0xF;
        MainMapInfo.tex_block = 0;
        MainMapInfo.load_buf = reinterpret_cast<u8 *>(BuffReadData);
        SetMainMapInfo(&MainMapInfo);
        GetLoadMapInfo(&load_info, map_no);
        load_info.sky_tex_block = 0x4C;
        load_info.load_sky = 1;
        load_info.place_parts_max = 400;
        DngMainScene->DeleteMap(0, 1);
        DngMainScene->LoadMap(0, &load_info, 0);
        DngMainScene->SetNowMapNo(map_no);
        DngMainScene->SetActive(SCENE_DATA_MAP, 0);
        auto *main_map_slot = DngMainScene->GetSceneMap(DngMainScene->active_map);
        dc2::dungeon::SetMainMap(main_map_slot != nullptr ? main_map_slot->GetMapView() : dc2::scene::MapView{});
        stack = DngMainScene->GetStack(1);

        if (stack != nullptr && cfg_name != nullptr) {
            stack->stSetLocked(false);
            stack->Align64();
            image = stack->stAllocTest(1);

            if (image != nullptr) {
                textures = &mgTexManager;
                textures->DeleteBlock(0x66);
                char image_path[64];
                std::snprintf(image_path, sizeof(image_path), "textures/dungeon/minimap/%s.json", map_name);

                if (LoadFile2(image_path, dc2::memory::AvailableFrom(*stack, image), &image_size, 0)) {
                    stack->Alloc(image_size / 16 + 1);
                    textures->EnterIMGFile(reinterpret_cast<u_char *>(image), 0x66, stack, nullptr);
                }
            }
        }

        map_effect.type = MAP_EFFECT_NONE;

        if (strcmp(map_name, "d01f01") == 0) {
            map_effect.type = MAP_EFFECT_D01;
        }

        if (strcmp(map_name, "d02f01") == 0) {
            map_effect.type = MAP_EFFECT_D02;
        }

        if (strcmp(map_name, "d03f01") == 0) {
            map_effect.type = MAP_EFFECT_D03;
        }

        if (strcmp(map_name, "d03f02") == 0) {
            map_effect.type = MAP_EFFECT_D03;
        }

        if (strcmp(map_name, "d03f03") == 0) {
            map_effect.type = MAP_EFFECT_D03;
        }

        if (map_effect.type >= 0) {
            map_effect.Init_LightBoll(stack, 0x30);
            camera = DngMainScene->GetCamera(0);

            if (camera != nullptr) {
                for (step = 0; step < 16; step++) {
                    map_effect.Step(camera);
                }
            }
        }

        stack->stSetLocked(false);
        stack->Align64();
        stage_image = stack->stAllocTest(1);

        if (stage_image != nullptr) {
            char stage_path[48];

            if (stage != 4) {
                std::snprintf(stage_path, sizeof(stage_path), "textures/dungeon/articles/d0%detc.json", stage + 1);
            } else if (floor < 16) {
                std::snprintf(stage_path, sizeof(stage_path), "textures/dungeon/articles/d05f01etc.json");
            } else {
                std::snprintf(stage_path, sizeof(stage_path), "textures/dungeon/articles/d05f02etc.json");
            }

            LoadFile(stage_path, dc2::memory::AvailableFrom(*stack, stage_image), &stage_size);
            stack->Alloc(stage_size / 16 + 1);
            mgTexManager.DeleteBlock(0x6A);
            mgTexManager.EnterIMGFile(reinterpret_cast<u_char *>(stage_image), 0x6A, stack, nullptr);
        }

        stack->stSetLocked(true);
    }

    const auto grid_cells = AutoMapGen.GridCells();
    for (cell = 0; std::cmp_less(cell, grid_cells.size()); cell++) {
        grid_cells[static_cast<std::size_t>(cell)].Initialize();
    }

    for (room = 0; room < 8; room++) {
        AutoMapGen.room[room].no_door = 0;
    }

    AutoMapGen.healing_point.enable = 0;
    AutoMapGen.healing_point.timer = 0;
    AutoMapGen.ClearRoomInfo();
    AutoMapGen.gio_parts = nullptr;

    for (int stone = 0; stone < 12; stone++) {
        AutoMapGen.random_stone[stone] = nullptr;
    }

    AutoMapGen.pot_parts = nullptr;
    AutoMapGen.gen_flag = 0;
    AutoMapGen.door_room = -1;
    AutoMapGen.navi_valid = 0;
    AutoMapGen.navi_enable = 0;
    AutoMapGen.random_map = 0;
    AutoMapGen.minimap_enable = 0;

    area->boss_map = 0;
    if (cfg_name != nullptr) {
        const auto room_path = std::format("dungeon/cfg_file/{}.cfg.json", cfg_name);
        if (!AutoMapGen.SetupRoomInfo(room_path)) {
            return;
        }
        AutoMapGen.gen_flag |= gen_flag;
        AutoMapGen.Build();
    }

    if (cfg_name) dc2::floor::PrepareAreas();
    BTsubo.Init(0);
    BTsubo2.Init();
    BTsuboCol = nullptr;
    EdEventMapInit();

    if (ActiveMonster != nullptr) {
        ActiveMonster->Initialize(DngMainScene);
    }

    map = DngMainScene->GetMap(DngMainScene->active_map);
    AutoMapGen.mini_map.blink_cnt = 0;
    AutoMapGen.mini_map.large = 0;
    auto *map_slot = DngMainScene->GetSceneMap(DngMainScene->active_map);
    AutoMapGen.mini_map.SetMapInfo(map_slot != nullptr ? map_slot->GetMapView() : dc2::scene::MapView{}, AutoMapGen.GridStorage(), AutoMapGen.grid_w, AutoMapGen.grid_h, AutoMapGen.cell_w,
                                   AutoMapGen.cell_d);
    boxes = area->treasure_box;

    for (box = 0; box < TREASURE_BOX_MAX; box++) {
        boxes->box[box].Initialize();
    }

    RandomCircle.Clear();
    GeoStone.SetFlag(0);
    PullItemMan.Clear();
    ColPrimMan.Initialize(DngMainScene);
    FxScriptMan->AllClearEffSpt();
    InitS51Thunder();
}

void MinimapDoorEnable(float *pos) {
    AutoMapGen.MinimapDoorOpen(pos);
    AutoMapGen.UpdateNaviMap(pos, 4);
}

void LoadMonsterFile();

void LoadMonsterFile(int monster_id, int initialize);

// nlohmann must precede the game headers, whose macros it would otherwise see.
// clang-format off
// clang-format on

#include "common.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <format>
#include <iterator>
#include <ranges>
#include <span>
#include <vector>

#include "assets/data_registry.hpp"
#include "collision_assets.hpp"
#include "dataread.hpp"
#include "dng_event.hpp"
#include "dng_main.hpp"
#include "mg_memory.hpp"
#include "monster.hpp"
#include "object/dun/floor_monster_ids.hpp"
#include "platform/arena.hpp"
#include "runscript.hpp"
#include "save_slots.hpp"
#include "scene.hpp"
#include "snd_mngr.hpp"

// Retail's body is empty. Every dungeon's floor load event (1010) calls it once the floor is chosen and before the
// floor's own events, which makes it the state a dungeon autosave keeps.
void DungeonFloorInit() { SaveSlotRecordFloorEntry(); }

void CTreasureBoxManager::SetCollisionModel(u32 *model, mgCMemory *memory) {
    const auto path = DataReadBufferPath(model);
    col_frame = path ? LoadCollisionModel(*path, memory, "tbox_a") : nullptr;
}

// Later waves load effects after menus and events have borrowed the tail of
// scene stack 3. Keep their models and bytecode alive for the entire floor.
static mgCMemory labMonsterEffects;

mgCMemory *dungeon_lab::MonsterEffectMemory() {
    return &labMonsterEffects;
}

void PrepareMonsterMemory(CMonsterMan &manager) {
    if (dungeon_lab::active) {
        // Initialize() has already retired the previous level-3 bases.
        constexpr int capacity = (32 * 1024 * 1024) / sizeof(u_long128);
        auto &effects = labMonsterEffects;
        auto *buffer = reinterpret_cast<u_long128 *>(ArenaBlock(&effects, capacity * sizeof(u_long128)));
        effects.stSetBuffer(buffer, capacity);
        effects.stReset();
    }
    // Model copies grow individual slots when their source character is known.
    constexpr int quadwords = kMonsterScriptQuadwords + 4;
    for (int index = 0; index < PortMonsterActiveLimit(); ++index) {
        auto &slot = manager.memory[index];
        std::snprintf(slot.name, sizeof(slot.name), "monster slot %d", index);
        auto *buffer = reinterpret_cast<u_long128 *>(ArenaBlock(&slot, static_cast<std::size_t>(quadwords) * sizeof(u_long128)));
        slot.stSetBuffer(buffer, quadwords);
        slot.stReset();
    }
}

void LoadMonsterFile() {
    if (!ActiveMonster) {
        return;
    }
    ActiveMonster->Initialize(DngMainScene);
    DngMainScene->AssignStack(3);
    DngMainScene->ClearStack(3);
    auto *memory = DngMainScene->GetStack(3);
    if (!memory) {
        return;
    }
    PrepareMonsterMemory(*ActiveMonster);
    sndInitPort(5);
    auto &locate = ActiveMonster->locate;
    locate = {};
    char path[76];
    std::snprintf(path, sizeof path, "dungeon/cfg_file/mos_place%d.cfg.json", DngSaveDataDungeon->stage_id);
    int        size = 0;
    const auto read_storage = dc2::dungeon::ReadStorage();
    if (read_storage.empty() || !LoadFile(path, read_storage, &size)) {
        return;
    }
    CreatMonsterFloorInfo(reinterpret_cast<char *>(BuffReadData), size);
    for (int i = 0; i < locate.Count(); ++i) {
        const int id = locate.roster[i].monster_id;
        if (ActiveMonster->SearchBaseIndex(id) < 0) {
            ActiveMonster->EntryRefer(id, memory);
        }
    }
    if (dungeon_lab::active) {
        std::erase_if(dungeon_lab::roster, [&](int id) {
            if (ActiveMonster->SearchBaseIndex(id) >= 0 || ActiveMonster->EntryRefer(id, memory)) return false;
            std::fprintf(stderr, "lab load failed id=%d\n", id);
            return true;
        });
    }
    dc2::debug::RosterStressLoadMonsters(memory);
}

void LoadMonsterFile(int monster_id, int initialize) {
    CScene      *scene = DngMainScene;
    CMonsterMan *manager = ActiveMonster;

    if (manager == nullptr) {
        return;
    }

    if (initialize != 0) {
        manager->Initialize(scene);
        scene->AssignStack(3);
        scene->ClearStack(3);
    }

    mgCMemory *memory = scene->GetStack(3);
    if (memory == nullptr) {
        return;
    }

    if (initialize != 0) {
        // Retail places these at +4 with a 0x30 stride; host pointers enlarge both fields.
        PrepareMonsterMemory(*manager);
        sndInitPort(5);
    }

    if (manager->SearchBaseIndex(monster_id) < 0) {
        manager->EntryRefer(monster_id, memory);
    }
}

// Retail's definition returns void against the fixed-up declaration (scripts/port/header_fixups.py).
int CRedMarkModel::Draw() {
    float position[4];
    float saved_position[4];

    if (draw_request != 0) {
        GetPosition(position);
        GetPosition(saved_position);
        position[1] += 2.0f * sinf(angle);
        SetPosition(position);
        CObjectFrame::DrawDirect();
        SetPosition(saved_position);
        draw_request = false;
    }

    return 0;
}

namespace {

/**
 * Whether an index lies inside an array.
 */
template <typename Array>
bool Inside(const Array &array, int index) {
    return index >= 0 && static_cast<std::size_t>(index) < std::size(array);
}

/**
 * One monster of a floor's placement list.
 */
struct MonsterPlacement {
    int monster_id; /**< Monster kind. */
    int param;      /**< Value given to the monster. */
};

/**
 * Monsters placed on one floor of a monster_floors document.
 */
struct MonsterFloor {
    int                           floor;    /**< Floor the list belongs to. */
    std::vector<MonsterPlacement> monsters; /**< Monsters to place, in script order. */
};

/**
 * Parses a monster_floors document.
 */
std::vector<MonsterFloor> ParseMonsterFloors(const native_config::Json &document) {
    using namespace native_config;
    std::vector<MonsterFloor> floors;
    for (const auto &floor : Array(document, "floors")) {
        auto &entry = floors.emplace_back(MonsterFloor{.floor = Int(floor, "floor"), .monsters = {}});
        for (const auto &monster : Array(floor, "monsters")) {
            entry.monsters.push_back({.monster_id = Int(monster, "monster_id"), .param = Int(monster, "param")});
        }
    }
    return floors;
}

/**
 * The floor's placement list: the last block for it, which replaces any earlier one as FLS restarts the list.
 */
const MonsterFloor *FloorPlacements(const std::vector<MonsterFloor> &floors, int floor) {
    const MonsterFloor *found = nullptr;
    for (const auto &entry : floors) {
        if (entry.floor == floor) {
            found = &entry;
        }
    }
    return found;
}

/**
 * One item of a treasure box group.
 */
struct TreasureItem {
    int item_no; /**< Item that the box holds. */
    int rank;    /**< Value of the item. */
    int num;     /**< Number of the item. */
};

/**
 * One item group of a treasure_boxes document.
 */
struct TreasureGroup {
    int                       group_id; /**< Identifier that the floors use to name the group. */
    int                       item_num; /**< Item count the script gives the group. */
    std::vector<TreasureItem> items;    /**< Items of the group, in script order. */
};

/**
 * Groups that one floor draws from in a treasure_boxes document.
 */
struct TreasureFloor {
    int              floor;    /**< Floor number. */
    std::vector<int> group_id; /**< Identifiers of the groups the floor draws from. */
};

/**
 * Typed contents of a treasure_boxes document.
 */
struct TreasureTable {
    std::vector<TreasureGroup> groups;      /**< Item groups, in script order. */
    int                        floor_start; /**< Value of the script's FLOOR_START. */
    std::vector<TreasureFloor> floors;      /**< Floor assignments, in script order. */
};

/**
 * Parses a treasure_boxes document.
 */
TreasureTable ParseTreasureTable(const native_config::Json &document) {
    using namespace native_config;
    TreasureTable table{.groups = {}, .floor_start = Int(document, "floor_start"), .floors = {}};
    for (const auto &group : Array(document, "groups")) {
        auto &entry = table.groups.emplace_back(TreasureGroup{.group_id = Int(group, "group_id"), .item_num = Int(group, "item_num"), .items = {}});
        for (const auto &item : Array(group, "items")) {
            entry.items.push_back({.item_no = Int(item, "item_no"), .rank = Int(item, "rank"), .num = Int(item, "num")});
        }
    }
    for (const auto &floor : Array(document, "floors")) {
        table.floors.push_back({.floor = Int(floor, "floor"), .group_id = IntList(floor, "group_id")});
    }
    return table;
}

} // namespace

void CreatMonsterFloorInfo(char *script, int /*length*/) {
    const auto floors = native_config::ReadBuffer<std::vector<MonsterFloor>>(script, "monster_floors", ParseMonsterFloors);
    if (!floors || ActiveMonster == nullptr) {
        return;
    }

    const MonsterFloor *floor = FloorPlacements(*floors, DngSaveDataDungeon->floor_id[DngSaveDataDungeon->stage_id]);
    if (floor == nullptr) {
        return;
    }

    auto &locate = ActiveMonster->locate;
    locate.roster.clear();
    if (dungeon_lab::active) {
        using namespace dungeon_lab;
        roster.clear();
        cursor = wave = delay = 0;
        reported = false;
        key = -1;
        for (const auto &level : *floors) {
            for (const auto &m : level.monsters) {
                const int id = m.monster_id;
                auto *entry = ActiveMonster->GetReferPtr2(id);
                if (!entry || entry->boss || (id >= MONSTER_ID_MIMIC_FIRST && id <= MONSTER_ID_MIMIC_LAST)) continue;
                if (std::ranges::find(roster, id) == roster.end()) roster.push_back(id);
            }
        }
        return;
    }
    locate.roster.reserve(floor->monsters.size());
    for (const auto &monster : floor->monsters)
        locate.roster.push_back({monster.monster_id, monster.param});
}

std::vector<int> PortFloorMonsterIds(int dungeon, int floor) {
    const auto floors = native_config::Read<std::vector<MonsterFloor>>(
        std::format("dungeon/cfg_file/mos_place{}.cfg.json", dungeon), "monster_floors", ParseMonsterFloors);
    const MonsterFloor *entry = floors ? FloorPlacements(*floors, floor) : nullptr;
    std::vector<int>    ids;
    if (entry != nullptr) {
        for (const auto &monster : entry->monsters) {
            ids.push_back(monster.monster_id);
        }
    }
    return ids;
}

bool dc2::dungeon::LoadTreasureBoxInfo(TRESURE_BOX_FLOOR_INFO &table, std::string_view path) {
    table = {};
    table.rank_min = 100;
    const auto loaded = native_config::Read<TreasureTable>(std::string(path), "treasure_boxes", ParseTreasureTable);
    if (!loaded) {
        return false;
    }
    for (const auto &source : loaded->groups) {
        if (table.group_num == static_cast<int>(std::size(table.group))) {
            break;
        }
        auto &group = table.group[table.group_num];
        group.group_id = source.group_id;
        const auto initialized = std::min(source.items.size(), std::size(group.item));
        group.item_num = std::min(std::max(source.item_num, 0), static_cast<int>(initialized));
        for (int index = 0; index < group.item_num; ++index) {
            const auto &item = source.items[static_cast<std::size_t>(index)];
            group.item[index] = {.item_no = item.item_no, .rank = item.rank, .num = item.num};
        }
        ++table.group_num;
    }
    table.floor_start = loaded->floor_start;
    for (const auto &source : loaded->floors) {
        if (!Inside(table.floor, source.floor)) {
            continue;
        }
        auto      &floor = table.floor[source.floor];
        const auto count = std::min(source.group_id.size(), std::size(floor.group_id));
        std::copy_n(source.group_id.begin(), count, floor.group_id);
        floor.group_num = static_cast<int>(count);
    }
    return true;
}
