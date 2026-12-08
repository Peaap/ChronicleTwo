#include <gtest/gtest.h>

#include <array>
#include <memory>

#include "dng_event.hpp"
#include "dng_hud.hpp"
#include "dngmenu.hpp"
#include "eventsprite.hpp"
#include "nd_meswin.hpp"
#include "platform/native_60.hpp"
#include "scenesnd.hpp"
#include "sphida.hpp"

namespace {

using SceneHandle = std::unique_ptr<CScene>;

SceneHandle EmptyScene() {
    return std::make_unique<CScene>();
}

} // namespace

TEST(DngDraw, EpisodeTitleFollowsItsAuthoredTimelineAtBothCadences) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    ClsMes message{};
    CStartupEpisodeTitle title{};
    title.Initialize();
    title.mes = &message;
    title.state = EPISODE_TITLE_FADE_IN;

    for (int field = fields_per_update; field <= 280; field += fields_per_update) {
        title.Step();
        if (field == 20) {
            EXPECT_FLOAT_EQ(title.reveal, 10.0f / 30.0f);
            EXPECT_FLOAT_EQ(title.slide, 5.0f / 40.0f);
        } else if (field == 92) {
            EXPECT_FLOAT_EQ(title.alpha, 1.0f);
            EXPECT_EQ(title.state, EPISODE_TITLE_HOLD);
        } else if (field == 212) {
            EXPECT_FLOAT_EQ(title.reveal, 0.95f);
            EXPECT_EQ(title.state, EPISODE_TITLE_FADE_OUT);
        } else if (field == 230) {
            EXPECT_FLOAT_EQ(title.alpha, 0.96f);
        } else if (field == 278) {
            EXPECT_EQ(title.state, EPISODE_TITLE_OFF);
        }
    }
    EXPECT_EQ(message.open, 0);
    native60::FieldsPerFrame(saved_fields);
}

TEST(DngDraw, EventMapMarkerAndSpriteAdvanceAtTheirAuthoredSpeed) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    DNGMAP_KOMA_POS last{80.0f, 40.0f, nullptr};
    DNGMAP_KOMA_POS first{40.0f, 20.0f, &last};
    DNGMAP_KOMA_POS head{0.0f, 0.0f, &first};
    CDngFreeMap map;
    map.active = 1;
    map.mode = DNGMAP_MODE_EVENT;
    map.koma_path = &head;
    map.FadeIn(4);
    map.SetKomaMove(1);

    CEventSprite moving;
    moving.SetPut(0, 8, 32, 16);
    moving.SetMove(80, 48, 3);
    CEventSprite fading;
    fading.SetFade(1, 3);
    for (int field = fields_per_update; field <= 8; field += fields_per_update) {
        const float elapsed = field * 0.5f;
        map.Step();
        moving.Step();
        fading.Step();
        EXPECT_FLOAT_EQ(map.marker_position[0], std::min(80.0f, 40.0f * elapsed));
        EXPECT_FLOAT_EQ(map.marker_position[1], std::min(40.0f, 20.0f * elapsed));
        EXPECT_FLOAT_EQ(map.alpha, 32.0f * elapsed);
        EXPECT_EQ(moving.put[0], static_cast<int>(20.0f * elapsed));
        EXPECT_EQ(moving.put[1], 8 + static_cast<int>(10.0f * elapsed));
        EXPECT_EQ(fading.color[3], static_cast<int>(32.0f * elapsed));
    }
    EXPECT_EQ(map.koma_now, nullptr);
    EXPECT_EQ(moving.anime[0], EVENT_SPRITE_ANIME_NONE);
    EXPECT_EQ(fading.anime[0], EVENT_SPRITE_ANIME_NONE);
    native60::FieldsPerFrame(saved_fields);
}

TEST(DngDraw, RainTrailsAndSplashesUseElapsedTime) {
    const int saved_fields = native60::authored_fields;
    const int fields_per_update = native60::FieldsPerFrame(2);
    CRainDrop drop;
    drop.active = 1;
    drop.pos[0][1] = 100.0f;
    drop.speed[1] = -15.0f;
    CParticle splash;
    float position[4]{0.0f, 5.0f, 0.0f, 1.0f};
    float velocity[4]{2.0f, 4.0f, 3.0f, 1.0f};
    splash.Birth(position, velocity);
    CRipple ripple;
    ripple.active = 1;
    ripple.life = 4;
    for (int field = fields_per_update; field <= 8; field += fields_per_update) {
        const float elapsed = field * 0.5f;
        EXPECT_EQ(drop.Step(), 1);
        EXPECT_FLOAT_EQ(drop.pos[0][1], 100.0f - 15.0f * elapsed);
        EXPECT_FLOAT_EQ(drop.pos[1][1], 100.0f - 15.0f * std::max(0.0f, elapsed - 1.0f));
        EXPECT_FLOAT_EQ(drop.pos[7][1], 100.0f);
        EXPECT_EQ(splash.Step(), 1);
        EXPECT_FLOAT_EQ(splash.pos[0], 2.0f * elapsed);
        EXPECT_FLOAT_EQ(splash.pos[1], 5.0f + 4.0f * elapsed - 0.25f * elapsed * (elapsed + 1.0f));
        EXPECT_EQ(ripple.Step(), field == 8 ? -1 : 1);
        EXPECT_FLOAT_EQ(ripple.count, elapsed);
    }
    native60::FieldsPerFrame(saved_fields);
}

TEST(DngDraw, PoisonedSphidaConstructionStartsWithAnIdleGaugeAndEmptyOptionalState) {
    alignas(CSphida) std::array<std::byte, sizeof(CSphida)> storage{};
    storage.fill(std::byte{0xA5});
    auto *game = ::new (storage.data()) CSphida;
    EXPECT_EQ(game->play_flag, 0);
    EXPECT_EQ(game->col_model, nullptr);
    EXPECT_EQ(game->mini_level, 0);
    EXPECT_EQ(game->club_no, 0);
    EXPECT_FLOAT_EQ(game->carry, 0.0f);
    EXPECT_FLOAT_EQ(game->spin_mark_pos_x, 0.0f);
    EXPECT_FLOAT_EQ(game->spin_mark_pos_y, 0.0f);
    EXPECT_EQ(game->pow_gage.count, 0);
    EXPECT_EQ(game->pow_gage.state, -1);
    EXPECT_EQ(game->pow_gage.code, -10);
    EXPECT_EQ(game->pow_gage.safe_level, 2);
    EXPECT_EQ(game->red_mark.draw_request, 0);
    EXPECT_FLOAT_EQ(game->red_mark.angle, 0.0f);
    EXPECT_EQ(game->unk_198[0], 0x80);
    std::destroy_at(game);
}

TEST(DngDraw, RedMarkDrawsOnlyWhenRequested) {
    CRedMarkModel model{};
    model.frame = nullptr;
    model.angle = 0.5f;

    float start[4] = {1.0f, 2.0f, 3.0f, 0.0f};
    model.SetPosition(start);

    model.draw_request = 0;
    EXPECT_EQ(model.Draw(), 0);

    float unrequested[4];
    model.GetPosition(unrequested);
    EXPECT_FLOAT_EQ(unrequested[0], 1.0f);
    EXPECT_FLOAT_EQ(unrequested[1], 2.0f);
    EXPECT_FLOAT_EQ(unrequested[2], 3.0f);

    model.draw_request = 1;
    EXPECT_EQ(model.Draw(), 0);
    EXPECT_EQ(model.draw_request, 0);

    float restored[4];
    model.GetPosition(restored);
    EXPECT_FLOAT_EQ(restored[0], 1.0f);
    EXPECT_FLOAT_EQ(restored[1], 2.0f);
    EXPECT_FLOAT_EQ(restored[2], 3.0f);
}

TEST(DngDraw, LockOnWithoutPlayerDrawsNothing) {
    SceneHandle scene = EmptyScene();
    ASSERT_TRUE(scene);

    CLockOnModel model{};
    model.scene = scene.get();

    char marker[] = "marker";
    model.name = marker;

    EXPECT_EQ(model.Draw(), 0);
    EXPECT_EQ(model.name, marker);
}
