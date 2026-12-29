#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <span>
#include <vector>

#include "automap.hpp"
#include "dng_hud.hpp"
#include "dng_main.hpp"
#include "dng_status.hpp"
#include "gfx/gfx.hpp"
#include "maintex.hpp"
#include "mg_drawprim.hpp"
#include "object/dun/dng_hud_layout.hpp"
#include "object/dun/minimap_layout.hpp"
#include "mglib.hpp"
#include "render/primitive_submission.hpp"
#include "render/renderer.hpp"
#include "scenesnd.hpp"
#include "userdata.hpp"

namespace {
struct HudBatch {
    std::vector<gfx::Vertex2D> vertices;
    gfx::UiAnchor              anchor;
    gfx::TextureHandle         texture;
};

class HumanHudRig {
public:
    explicit HumanHudRig(int hud_character = USER_CHARA_MAX) {
        mgScreenWidth = 512;
        mgScreenHeight = 480;
        mgScreenOffx = 2048 - 256;
        mgScreenOffy = 2048 - 240;
        mgDrawManager.render_info = &render_info;
        mgVif1Packet = &packet;
        DngMainScene = scene.get();
        DngUserData = user.get();
        DngUserData->active_chr_no = hud_character;
        BattleAreaScene = &area;
        area.statusbar_rate = 1.0f;
        TEX_SystenFrame = &texture;
        texture.tex0.TBP0 = 1234;
        mgPortSetTextureLookup(nullptr, [](uint64_t tex0) {
            return mgPortTexture{.texture = (tex0 & 0x3FFF) == 1234 ? 42u : gfx::kNullTexture, .palette = gfx::kNullTexture};
        });
        auto *battle = GetBattleCharaInfo();
        battle->Initialize();
        battle->chr_no = USER_CHARA_MAX;
        battle->chara_type = BATTLE_CHARA_HUMAN;
        battle->hp = &hp;
        hp.now = hp.max = 32.0f;
        battle->equip = equip;
        battle->active_item = items;
        for (int i = 0; i < 2; ++i) {
            battle->GetNowAccessWHp(i)->now = battle->GetNowAccessWHp(i)->max = 36.0f;
            battle->GetNowAccessAbs(i)->max = 100.0f;
            battle->GetNowAccessAbs(i)->now = 75.0f;
        }
        mgPortSetPrimSink([this](gfx::Primitive, std::span<const gfx::Vertex2D> vertices,
                                 const gfx::TextureBinding &binding, const gfx::DrawState &) {
            batches.push_back({
                .vertices = {vertices.begin(), vertices.end()},
                .anchor = gfx::CurrentUiAnchor(),
                .texture = binding.texture
            });
        });
    }

    ~HumanHudRig() {
        mgPortSetPrimSink({});
        mgPortSetTextureLookup(nullptr, nullptr);
        mgDrawManager.render_info = saved_info;
        mgVif1Packet = saved_packet;
        DngMainScene = saved_scene;
        DngUserData = saved_user;
        BattleAreaScene = saved_area;
        TEX_SystenFrame = saved_texture;
        *GetBattleCharaInfo() = saved_battle;
        mgScreenWidth = saved_width;
        mgScreenHeight = saved_height;
        mgScreenOffx = saved_offx;
        mgScreenOffy = saved_offy;
    }

    std::vector<HudBatch> batches;
    DNG_BATTLE_AREA       area{};

private:
    mgRENDER_INFO                    *saved_info = mgDrawManager.render_info;
    sceVif1Packet                    *saved_packet = mgVif1Packet;
    CScene                           *saved_scene = DngMainScene;
    CUserDataManager                 *saved_user = DngUserData;
    DNG_BATTLE_AREA                  *saved_area = BattleAreaScene;
    mgCTexture                       *saved_texture = TEX_SystenFrame;
    CBattleCharaInfo                  saved_battle = *GetBattleCharaInfo();
    int                               saved_width = mgScreenWidth, saved_height = mgScreenHeight;
    int                               saved_offx = mgScreenOffx, saved_offy = mgScreenOffy;
    std::unique_ptr<CScene>           scene = std::make_unique<CScene>();
    std::unique_ptr<CUserDataManager> user = std::make_unique<CUserDataManager>();
    mgRENDER_INFO                     render_info{};
    sceVif1Packet                     packet{};
    mgCTexture                        texture;
    COMMON_GAGE                       hp{};
    CGameDataUsed                     equip[2]{};
    CGameDataUsed                     items[3]{};
};

int AnchorX(const HudBatch &batch) {
    float lo = INFINITY;
    float hi = -INFINITY;
    for (const auto &vertex : batch.vertices) {
        lo = std::min(lo, vertex.x);
        hi = std::max(hi, vertex.x);
    }
    const float centre = (lo + hi) * 0.5f;
    return centre < batch.anchor.left_until ? -1 : centre >= batch.anchor.right_from ? 1
                                                                                     : 0;
}
} // namespace

TEST(DngStatus, HumanPanelsKeepTheirOwnScreenSide) {
    HumanHudRig rig;
    DrawStatusBord();
    int left = 0;
    int right = 0;
    for (const auto &batch : rig.batches) {
        float lo = INFINITY;
        float hi = -INFINITY;
        for (const auto &vertex : batch.vertices) {
            lo = std::min(lo, vertex.x);
            hi = std::max(hi, vertex.x);
        }
        // Each panel extends inward from its viewport edge.
        const int expected = lo >= 0.0f ? -1 : 1;
        if (expected == 1) {
            EXPECT_LT(hi, 0.0f);
        }
        EXPECT_EQ(batch.anchor.layer, gfx::UiLayer::ViewportHud);
        EXPECT_EQ(AnchorX(batch), expected) << "batch bounds " << lo << "," << hi;
        EXPECT_EQ(batch.anchor.top_until, INFINITY);
        EXPECT_TRUE(batch.anchor.scissor);
        (expected < 0 ? left : right)++;
    }
    EXPECT_GT(left, 0);
    EXPECT_GT(right, 0);
    EXPECT_EQ(gfx::CurrentUiAnchor().left_until, -INFINITY);
    EXPECT_EQ(gfx::CurrentUiAnchor().right_from, INFINITY);
}

TEST(DngStatus, MaxAndMonicaStackBothWeaponPanelsAtTheRightEdge) {
    for (int character : {USER_CHARA_MAX, USER_CHARA_MONICA}) {
        HumanHudRig rig(character);
        const auto board = dc2::ui::HumanHud(1.0f);
        DrawStatusBord();
        bool primary = false, secondary = false;
        for (const auto &batch : rig.batches) {
            if (AnchorX(batch) == 1) {
                for (const auto &vertex : batch.vertices) {
                    primary |= board.primary.Contains(vertex.x, vertex.y);
                    secondary |= board.secondary.Contains(vertex.x, vertex.y);
                }
            }
        }
        EXPECT_TRUE(primary);
        EXPECT_TRUE(secondary);
    }
}

TEST(DngStatus, HudRootsUseLocalInsetsAndSlideOutOfView) {
    const auto human = dc2::ui::HumanHud(1);
    EXPECT_EQ(human.health.x, 16);
    EXPECT_EQ(human.primary.Right(), -16);
    EXPECT_EQ(human.health.y, 8);
    EXPECT_EQ(human.secondary.Right(), human.primary.Right());
    const auto hidden = dc2::ui::HumanHud(0);
    EXPECT_LE(hidden.status.Bottom(), 0);
    EXPECT_LE(hidden.charges.Bottom(), 0);
    const auto mounted = dc2::ui::RidepodHud(1);
    EXPECT_EQ(mounted.fuel.x, human.health.x);
    EXPECT_EQ(mounted.fuel.y, human.health.y);
    EXPECT_LE(dc2::ui::RidepodHud(0).fuel_warning.Bottom(), 0);
}

TEST(DngStatus, MinimapClipAndSymbolsShareTheViewportAnchor) {
    HumanHudRig rig;
    CMiniMapSymbol map;
    for (auto view : {dc2::ui::MiniMapView::Dungeon, dc2::ui::MiniMapView::Spheda, dc2::ui::MiniMapView::Expanded}) {
        dc2::ui::PlaceMiniMap(map, view);
        map.DrawSymbolOpen();
        const auto anchor = gfx::CurrentUiAnchor();
        const auto &clip = mgPortGs().scissor;
        EXPECT_EQ(anchor.layer, gfx::UiLayer::ViewportHud);
        EXPECT_TRUE(anchor.scissor);
        EXPECT_EQ(clip[0], map.x - map.w / 2);
        EXPECT_EQ(clip[1], map.y - map.h / 2);
        EXPECT_EQ(clip[2], clip[0] + map.w - 1);
        EXPECT_EQ(clip[3], clip[1] + map.h - 1);
        EXPECT_EQ(anchor.right_from, -INFINITY);
        EXPECT_EQ(anchor.top_until, INFINITY);
        EXPECT_EQ(map.x + map.w / 2, -12);
        EXPECT_GT(map.y - map.h / 2, dc2::ui::HumanHud(1).charges.Bottom());
        if (view == dc2::ui::MiniMapView::Expanded) {
            EXPECT_EQ(map.w, 320);
            EXPECT_EQ(map.h, 280);
            EXPECT_LE(map.y + map.h / 2, 480);
        }
        map.DrawSymbolClose();
    }
}

TEST(DngStatus, RidepodGaugesFormOneHudCluster) {
    HumanHudRig rig(USER_CHARA_ROBO);
    DrawStatusBord();
    ASSERT_FALSE(rig.batches.empty());
    const auto board = dc2::ui::RidepodHud(1.0f);
    bool fuel = false, arm = false, experience = false;
    for (const auto &batch : rig.batches) {
        EXPECT_EQ(AnchorX(batch), -1);
        EXPECT_EQ(batch.anchor.layer, gfx::UiLayer::ViewportHud);
        EXPECT_TRUE(batch.anchor.scissor);
        for (const auto &vertex : batch.vertices) {
            EXPECT_LE(vertex.x, board.experience.x + board.experience.w + 1);
            fuel |= board.fuel.Contains(vertex.x, vertex.y);
            arm |= board.arm.Contains(vertex.x, vertex.y);
            experience |= board.experience.Contains(vertex.x, vertex.y);
        }
    }
    EXPECT_TRUE(fuel);
    EXPECT_TRUE(arm);
    EXPECT_TRUE(experience);

    rig.area.statusbar_rate = 0;
    rig.batches.clear();
    DrawStatusBord();
    for (const auto &batch : rig.batches) {
        for (const auto &vertex : batch.vertices) {
            EXPECT_LE(vertex.y, 0);
        }
    }
}

TEST(DngStatus, DurabilityBadgesTrackTheirOwnGaugeDuringSlide) {
    for (float visibility : {0.0f, 0.5f, 1.0f}) {
        const auto board = dc2::ui::HumanHud(visibility);
        for (int i : {1, 2}) {
            const auto gauge = i == 1 ? board.primary : board.secondary;
            const auto badge = board.warnings[i];
            EXPECT_EQ(badge.Right(), gauge.x - 6);
            EXPECT_EQ(badge.y * 2 + badge.h, gauge.y * 2 + gauge.h);
            EXPECT_GE(badge.y, gauge.y);
            EXPECT_LE(badge.Bottom(), gauge.Bottom());
        }
    }
}

TEST(DngStatus, WarningIconsFollowTheirPanel) {
    HumanHudRig   rig;
    CWarningGage2 warning{};
    warning.layout = WARNING_GAGE_LAYOUT_MAIN;
    warning.time = 20;
    for (int i = 0; i < 3; ++i) {
        rig.batches.clear();
        warning.warning[0] = warning.warning[1] = warning.warning[2] = 0;
        warning.warning[i] = 1;
        warning.rate[i] = 0.1f;
        warning.Draw();
        ASSERT_FALSE(rig.batches.empty());
        for (const auto &batch : rig.batches) {
            EXPECT_EQ(AnchorX(batch), i == 0 ? -1 : 1);
            EXPECT_EQ(batch.texture, 42u);
            const auto bounds = dc2::ui::HumanHud(1.0f).warnings[i];
            for (const auto &vertex : batch.vertices) {
                EXPECT_GE(vertex.x, bounds.x - 1);
                EXPECT_LE(vertex.x, bounds.x + bounds.w + 1);
                EXPECT_GE(vertex.y, bounds.y - 1);
                EXPECT_LE(vertex.y, bounds.y + bounds.h + 1);
            }
        }
    }
    warning.layout = WARNING_GAGE_LAYOUT_ROBO;
    const auto board = dc2::ui::RidepodHud(1.0f);
    for (int i = 0; i < 2; ++i) {
        rig.batches.clear();
        warning.warning[0] = warning.warning[1] = warning.warning[2] = 0;
        warning.warning[i] = 1;
        warning.rate[i] = 0.1f;
        warning.Draw();
        ASSERT_FALSE(rig.batches.empty());
        for (const auto &batch : rig.batches) {
            EXPECT_EQ(AnchorX(batch), -1);
            EXPECT_EQ(batch.anchor.top_until, INFINITY);
            EXPECT_TRUE(batch.anchor.scissor);
            const auto &bounds = i == 0 ? board.fuel_warning : board.arm_warning;
            for (const auto &vertex : batch.vertices) {
                EXPECT_GE(vertex.x, bounds.x - 1);
                EXPECT_LE(vertex.x, bounds.x + bounds.w + 1);
                EXPECT_GE(vertex.y, bounds.y - 1);
                EXPECT_LE(vertex.y, bounds.y + bounds.h + 1);
            }
        }
    }
}
