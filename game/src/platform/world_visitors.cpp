#include "common.h"
#include "platform/world_packs.hpp"
#include "platform/model_assets.hpp"
#include "platform/asset_catalog.hpp"
#include "mainloop.hpp"
#include "scenevillager.hpp"
#include "vlgr_info.hpp"
#include "scenesnd.hpp"
#include "character.hpp"
#include "gamepad.hpp"
#include "menu_mouse.hpp"
#include "mglib.hpp"
#include "render/renderer.hpp"
#include "ui/layout.hpp"
#include "gamedata.hpp"
#include <yoga/Yoga.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace desktop_ui::loader {
void WorldDialog(dc2::ui::Rect box, const std::string &name, const std::string &body,
                 const std::vector<dc2::ui::Rect> &rows, const dc2::packs::Page *page, int selected);
}
namespace dc2::packs {
namespace {
constexpr int firstBlock = 221;
struct Visitor {
    std::string id;
    int place = -1;
    std::unique_ptr<u_long128[]> storage;
    mgCMemory arena;
    std::unique_ptr<CCharacter2> actor;
};
std::array<std::unique_ptr<Visitor>, 4> guests;
int nearest = -1, talking = -1, selected = 0;
std::string page, notice;
bool stick = false;
bool Trace() {
    return std::getenv("DC2_TRACE_NPCS") != nullptr;
}

void Release(int i) {
    if (!guests[i])
        return;
    mgTexManager.DeleteBlock(firstBlock + i);
    guests[i].reset();
}
void Pose(int i, const Page *p) {
    auto &v = *guests[i];
    if (!v.actor)
        return;
    int motion = VILLAGER_MOTION_STAND;
    if (p && p->motion == "talk")
        motion = VILLAGER_MOTION_TALK;
    if (p && p->motion == "special")
        motion = VILLAGER_MOTION_SPECIAL;
    if (p && p->motion == "sit")
        motion = VILLAGER_MOTION_SIT;
    SetCharaMotion(v.actor.get(), motion, CHARA_MOTION_RESTART);
    if (p && !p->clip.empty()) {
        auto clip = p->clip;
        if (v.actor->GetKeyListPtr(clip.data(), nullptr)) {
            v.actor->SetMotion(clip.data(), CHARA_MOTION_RESTART);
            if (Trace())
                std::fprintf(stderr, "world clip %s %s\n", v.id.c_str(), clip.c_str());
        }
    }
    mgTexManager.TexAnimeAllOff(firstBlock + i);
    if (p && !p->expression.empty()) {
        auto name = p->expression;
        mgTexManager.TexAnimeOn(firstBlock + i, name.data());
    }
}
void Spawn(int i, const Npc &n, int place) {
    auto &v = *(guests[i] = std::make_unique<Visitor>());
    v.id = n.key;
    v.place = place;
    auto path = n.asset.empty() ? GetVillagerModelName(n.model) : assets::Resolve(n.asset, "npc");
    if (!path)
        return;
    constexpr int blocks = 0x40000;
    v.storage = std::make_unique<u_long128[]>(blocks);
    v.arena.stSetBuffer(v.storage.get(), blocks);
    auto actor = std::make_unique<CCharacter2>();
    actor->Initialize();
    model_assets::CharacterLoadOptions options{.model_memory = &v.arena,
                                               .motion_memory = &v.arena,
                                               .image_memory = &v.arena,
                                               .textures = &mgTexManager,
                                               .texture_block = firstBlock + i};
    std::string error;
    if (!model_assets::LoadCharacter(*actor, *path, "info", options, error)) {
        std::fprintf(stderr, "world NPC %s unavailable: %s\n", n.key.c_str(), error.c_str());
        return;
    }
    const auto &p = n.places[place];
    actor->SetPosition(p.x, p.y, p.z);
    actor->SetRotation(0, p.yaw * 0.01745329252f, 0);
    actor->Show(1);
    v.actor = std::move(actor);
    Pose(i, nullptr);
    if (Trace())
        std::fprintf(stderr, "world spawn %s map=%s slot=%d xyz=%d,%d,%d\n", n.key.c_str(), p.map.c_str(), i, p.x, p.y,
                     p.z);
}
ui::Rect box;
std::vector<ui::Rect> rows;
int layoutColumns = 0;
void Layout(const Page &p) {
    const gfx::UiAnchorScope scope({.layer = gfx::UiLayer::Menu});
    const auto e = mgPortVisibleUiExtent(gfx::kMainTarget);
    const int w = std::min(p.width, int(e.right - e.left) - 24);
    const int h = 98 + 29 * ((int(p.choices.size()) + p.columns - 1) / p.columns);
    int left = int(e.left + e.right - w) / 2;
    if (p.align == "left")
        left = int(e.left) + 12;
    if (p.align == "right")
        left = int(e.right) - 12 - w;
    int top = int(e.bottom) - h - 16;
    if (box.x == left && box.y == top && box.w == w && layoutColumns == p.columns && rows.size() == p.choices.size())
        return;
    box = {left, top, w, h};
    layoutColumns = p.columns;
    auto root = YGNodeNew();
    YGNodeStyleSetFlexDirection(root, YGFlexDirectionRow);
    YGNodeStyleSetFlexWrap(root, YGWrapWrap);
    YGNodeStyleSetGap(root, YGGutterAll, 4);
    for (size_t j = 0; j < p.choices.size(); ++j) {
        auto child = YGNodeNew();
        YGNodeStyleSetWidth(child, (w - 24 - 4 * (p.columns - 1)) / p.columns);
        YGNodeStyleSetHeight(child, 25);
        YGNodeInsertChild(root, child, j);
    }
    YGNodeCalculateLayout(root, w - 24, h - 98, YGDirectionLTR);
    rows.clear();
    for (size_t j = 0; j < p.choices.size(); ++j) {
        auto child = YGNodeGetChild(root, j);
        rows.push_back({box.x + 12 + int(YGNodeLayoutGetLeft(child)), box.y + 86 + int(YGNodeLayoutGetTop(child)),
                        int(YGNodeLayoutGetWidth(child)), 25});
    }
    YGNodeFreeRecursive(root);
}
void ShowPage(const Npc &npc, std::string id) {
    notice.clear();
    selected = 0;
    page = std::move(id);
    const auto *p = page == "exit" ? nullptr : &npc.pages.at(page);
    Pose(talking, p);
    if (p)
        Layout(*p);
    if (Trace())
        std::fprintf(stderr, "world page %s %s\n", npc.key.c_str(), page.c_str());
    if (!p) {
        GamePad__2.MenuModeOff();
        talking = -1;
    }
}
} // namespace
void ResetWorld() {
    if (talking >= 0)
        GamePad__2.MenuModeOff();
    ResetEffects();
    for (int i = 0; i < int(guests.size()); ++i)
        Release(i);
    nearest = talking = -1;
    stick = false;
}
bool Tick(CScene &scene, CUserDataManager *user, int chapter, bool available) {
    nearest = -1;
    if (!available || !user || Active().npcs.empty()) {
        if (talking >= 0) {
            Pose(talking, nullptr);
            GamePad__2.MenuModeOff();
        }
        talking = -1;
        return false;
    }
    auto *player = scene.GetCharacter(scene.player_chara);
    auto *map = scene.GetMapName(scene.active_map);
    if (!player || !map) {
        if (talking >= 0)
            ShowPage(Active().npcs.at(guests[talking]->id), "exit");
        return false;
    }
    float origin[4];
    player->GetPosition(origin);
    if (talking < 0) {
        int i = 0;
        float closest = 70;
        for (auto &[id, n] : Active().npcs) {
            if (i >= int(guests.size()))
                break;
            for (int k = 0; k < int(n.places.size()); ++k) {
                const auto &p = n.places[k];
                if (!p.Matches(map, chapter, int(scene.time) % 24))
                    continue;
                if (!guests[i] || guests[i]->id != id || guests[i]->place != k) {
                    Release(i);
                    Spawn(i, n, k);
                    if (Trace())
                        std::fprintf(stderr, "world player %.2f %.2f %.2f chapter=%d hour=%.2f\n", origin[0], origin[1],
                                     origin[2], chapter, scene.time);
                }
                float d = std::hypot(origin[0] - p.x, origin[1] - p.y, origin[2] - p.z);
                if (guests[i]->actor && d < closest) {
                    closest = d;
                    nearest = i;
                }
                ++i;
                break;
            }
        }
        for (; i < int(guests.size()); ++i)
            Release(i);
    }
    for (auto &v : guests)
        if (v && v->actor)
            v->actor->Step();
    if (talking >= 0 && Trace() && guests[talking]->actor)
        std::fprintf(stderr, "npc frame %s %.3f\n", page.c_str(), guests[talking]->actor->GetNowFrame());
    const int down = GamePad__2.GetPadDown();
    const bool accept = down & (LanguageCode ? PAD_CROSS : PAD_CIRCLE);
    if (talking < 0) {
        if (nearest < 0 || !accept)
            return false;
        talking = nearest;
        GamePad__2.MenuModeOn(120);
        stick = false;
        const auto &npc = Active().npcs.at(guests[talking]->id);
        constexpr const char *initial[] = {"start", "active", "ready", "done"};
        ShowPage(npc, initial[int(Status(npc).stage)]);
        return true;
    }
    const auto &npc = Active().npcs.at(guests[talking]->id);
    const auto &p = npc.pages.at(page);
    Layout(p);
    const auto mouse = MenuMouseTake();
    if (Trace() && (mouse.moved || mouse.clicked))
        std::fprintf(stderr, "world pointer %.1f %.1f clicked=%u target=%d,%d\n", mouse.x, mouse.y,
                     unsigned(mouse.clicked), rows.back().x, rows.back().y);
    if ((down & (LanguageCode ? PAD_CIRCLE : PAD_CROSS)) || (mouse.clicked & 2)) {
        ShowPage(npc, "exit");
        return true;
    }
    float x = GamePad__2.GetLXf(), y = GamePad__2.GetLYf();
    int delta = (down & PAD_RIGHT ? 1 : 0) - (down & PAD_LEFT ? 1 : 0) +
                p.columns * ((down & PAD_DOWN ? 1 : 0) - (down & PAD_UP ? 1 : 0));
    if (!stick && !delta) {
        if (std::abs(y) > .6f)
            delta = y > 0 ? p.columns : -p.columns;
        else if (std::abs(x) > .6f)
            delta = x > 0 ? 1 : -1;
    }
    stick = std::abs(x) > .6f || std::abs(y) > .6f;
    int count = int(p.choices.size());
    if (std::abs(delta) == p.columns && p.columns > 1) {
        const int lines = (count + p.columns - 1) / p.columns;
        const int line = (selected / p.columns + delta / p.columns + lines) % lines;
        selected = std::min(line * p.columns + selected % p.columns, count - 1);
    } else
        selected = (selected + delta + count * 2) % count;
    bool click = false;
    for (int j = 0; j < count; ++j)
        if (mouse.pointing && (mouse.moved || (mouse.clicked & 1)) && rows[j].Contains(mouse.x, mouse.y)) {
            selected = j;
            click = (mouse.clicked & 1) != 0;
        }
    if (click || accept) {
        const auto &choice = p.choices[selected];
        if (Choose(npc, choice, user))
            ShowPage(npc, choice.next);
        else
            notice = "Unavailable. Check your quest progress and bag space.";
    }
    return true;
}
void DrawActors() {
    for (int i = 0; i < int(guests.size()); ++i)
        if (guests[i] && guests[i]->actor) {
            mgTexManager.ReloadTexture(firstBlock + i, static_cast<sceVif1Packet *>(nullptr));
            guests[i]->actor->DrawDirect();
        }
}
void DrawPanel() {
    int i = talking >= 0 ? talking : nearest;
    if (i < 0 || !guests[i])
        return;
    const auto &n = Active().npcs.at(guests[i]->id);
    if (talking < 0) {
        desktop_ui::loader::WorldDialog({156, 378, 200, 32}, n.name, "", {}, nullptr, 0);
        return;
    }
    auto &p = n.pages.at(page);
    std::string name = n.name;
    if (n.goal)
        name += "   " + std::to_string(Status(n).count) + " / " + std::to_string(n.goal);
    desktop_ui::loader::WorldDialog(box, name, notice.empty() ? p.text : notice, rows, &p, selected);
}
} // namespace dc2::packs
