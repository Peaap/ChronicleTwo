#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <memory>

#include "character.hpp"
#include "event.hpp"
#include "event_func.hpp"
#include "gamedata.hpp"
#include "mainloop.hpp"
#include "menuaqua.hpp"
#include "menucls1.hpp"
#include "native_script_program.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/event_clock.hpp"
#include "platform/native_60.hpp"
#include "runscript.hpp"
#include "savedata.hpp"
#include "scene.hpp"
#include "sceneseq.hpp"
#include "stubs/event.hpp"
#include "stubs/gamedata.hpp"

namespace {
RS_STACKDATA Integer(int value) {
    RS_STACKDATA result{};
    result.type = RS_INT;
    result.val.i = value;
    return result;
}

RS_STACKDATA Reference(RS_STACKDATA &value) {
    RS_STACKDATA result{};
    result.type = RS_PTR;
    result.val.p = &value;
    return result;
}

class GameplayTimingSites : public testing::Test {
protected:
    std::unique_ptr<CSaveData> save = std::make_unique<CSaveData>();
    CSaveData                 *previous_save = PortActiveSaveData;
    CScene                    *previous_event_scene = EventScene;
    int                        previous_fields = native60::authored_fields;
    int                        update_fields = 0;
    NativeScriptProgram        program;
    alignas(64) u_long128 storage[512]{};
    mgCMemory memory;

    void SetUp() override {
        PortActiveSaveData = save.get();
        update_fields = native60::FieldsPerFrame(2);
        EventScene = GetMainScene();
        memory.stSetBuffer(storage, 512);
        SetEventScript(program.Bytes(), &memory);
    }

    void TearDown() override {
        SetEventScript({}, nullptr);
        EventScene = previous_event_scene;
        PortActiveSaveData = previous_save;
        native60::FieldsPerFrame(previous_fields);
    }
};
} // namespace

TEST_F(GameplayTimingSites, EventCountdownExpiresAfterItsNumberOfSixtyHertzFields) {
    const auto saved_start = EdEventInfo.stopwatch_start;
    const auto saved_limit = EdEventInfo.stopwatch_limit;
    const auto saved_style = EdEventInfo.stopwatch_style;
    EdEventInfo.stopwatch_start = 1;
    EdEventInfo.stopwatch_limit = 5;
    EdEventInfo.stopwatch_style = EVENT_STOPWATCH_STYLE_COUNTDOWN;
    for (int fields = update_fields; fields <= 8; fields += update_fields) {
        EventTimeStep();
        EXPECT_EQ(EdEventInfo.stopwatch_limit, std::max(0, 5 - fields));
    }
    EdEventInfo.stopwatch_start = 0;
    EdEventInfo.stopwatch_limit = 4;
    EventTimeStep();
    EXPECT_EQ(EdEventInfo.stopwatch_limit, 4);
    EdEventInfo.stopwatch_start = saved_start;
    EdEventInfo.stopwatch_limit = saved_limit;
    EdEventInfo.stopwatch_style = saved_style;
}

TEST_F(GameplayTimingSites, EventMotionDoesNotRoundAcrossEndCue) {
    CCharacter2 character;
    CHRINFO_KEY_SET key{};
    key.start_frame = 363;
    key.end_frame = 409;
    character.now_key = character.next_key = character.posed_key = &key;
    character.motion[0].motion_list = nullptr;
    character.event_motion = true;
    character.now_flags = character.next_flags = CHARA_MOTION_HOLD;
    character.frame = 363;
    character.step = 0.4f;
    float expected = character.frame;
    for (int field = update_fields; field <= 228; field += update_fields) {
        const float previous = character.frame;
        character.NormalDrive();
        EXPECT_GT(character.frame, previous);
        if (field % 2 == 0) {
            expected += 0.4f;
            EXPECT_EQ(character.frame, expected);
        }
        EXPECT_EQ(bool(character.CheckMotionEnd()), field == 228) << field;
    }
    character.ResetMotion();
    EXPECT_FALSE(character.event_motion);
}

TEST_F(GameplayTimingSites, EventBlendAdvancesEveryFieldAndEndsOnItsAuthoredBoundary) {
    CCharacter2 character;
    CHRINFO_KEY_SET key{}, previous{};
    key.start_frame = 100;
    key.end_frame = 200;
    character.now_key = character.next_key = &key;
    character.posed_key = &previous;
    character.motion[0].motion_list = nullptr;
    character.event_motion = true;
    character.blend = 0.1f;
    character.blend_speed = 0.2f;
    for (int field = update_fields; field <= 10; field += update_fields) {
        character.NormalDrive();
        EXPECT_NEAR(character.blend, 0.1f + field * 0.1f, 0.00001f);
        EXPECT_EQ(character.posed_key == &key, field == 10);
    }
    EXPECT_EQ(character.frame, 100.0f);
}

TEST_F(GameplayTimingSites, CharacterNormalDriveUsesNtscMotionSpeed) {
    CCharacter2     character;
    CHRINFO_KEY_SET key{};
    key.start_frame = 0;
    key.end_frame = 100;
    character.now_key = character.next_key = character.posed_key = &key;
    character.now_set = 0;
    character.now_flags = character.next_flags = 0;
    character.motion[0].motion_list = nullptr;
    character.frame = 10;
    character.step = 2;
    for (int fields = update_fields; fields <= 2; fields += update_fields) {
        character.NormalDrive();
        EXPECT_FLOAT_EQ(character.frame, 10.0f + fields);
    }
}

TEST_F(GameplayTimingSites, DungeonWaterRipplesUseTheSameIntervalAtBothCadences) {
    DNG_BATTLE_AREA area{};
    for (int fields = update_fields; fields <= 40; fields += update_fields) {
        const float elapsed = event_clock::StepFraction();
        EXPECT_EQ(DNG_BATTLE_AREA::WaterRippleDue(area.monster_ripple_time, elapsed), fields % 20 == 0);
        if (fields <= 12 || fields > 20) {
            EXPECT_EQ(DNG_BATTLE_AREA::WaterRippleDue(area.player_ripple_time, elapsed), fields == 28);
        }
    }
}

TEST_F(GameplayTimingSites, SustainedFootEffectsEmitOncePerAuthoredStep) {
    CCharacter2 character;
    character.sound_info.foot_sound_id = 8;
    character.now_set = 0;
    character.frame = 0.0f;
    character.step = 0.0f;
    for (int fields = update_fields; fields <= 12; fields += update_fields) {
        character.sound_info.foot_effect_wait = 2.0f;
        character.SePlay();
        const int expected = fields % 2 == 0 ? 8 : -1;
        EXPECT_EQ(character.CheckFootEffect(), expected);
        EXPECT_EQ(character.CheckFootEffect(), expected);
    }
    for (int fields = update_fields; fields <= 4; fields += update_fields) {
        character.SePlay();
        EXPECT_EQ(character.CheckFootEffect(), -1);
    }
}

TEST_F(GameplayTimingSites, FootstepCueEmitsOnItsUpdateWithoutRepeating) {
    CCharacter2 character;
    CHRINFO_SE cue{};
    cue.kind = CHRINFO_SE_FOOT_0;
    cue.frame = 12.0f;
    character.se_list[0] = &cue;
    character.se_num[0] = 1;
    character.now_set = 0;
    character.frame = cue.frame;
    character.step = 1.0f;
    character.sound_info.foot_sound_id = -1;
    character.sound_info.foot_sound_enable = 1;

    character.SePlay();
    character.sound_info.foot_sound_id = 8;
    EXPECT_EQ(character.CheckFootEffect(), 8);

    character.SePlay();
    EXPECT_EQ(character.CheckFootEffect(), -1);
}

TEST_F(GameplayTimingSites, CameraDelayAndFadeCommandsConvertFrames) {
    _SEN_CMR_SEQ nodes[6]{};
    CSceneCmrSeq sequence;
    sequence.Initialize(nodes, 6);
    sequence.PRDelay(60);
    sequence.FadeIn(60, 0, 0, 0);
    ASSERT_NE(sequence.pr_last, nullptr);
    ASSERT_NE(sequence.fade_last, nullptr);
    const int motion_units = 2 / update_fields;
    EXPECT_EQ(sequence.pr_last->frame, 60 * motion_units);
    EXPECT_EQ(sequence.fade_last->frame, 60);
    sequence.PRDelay(1);
    EXPECT_EQ(sequence.pr_last->frame, motion_units);
    sequence.FadeDelay(12);
    sequence.QuakeDelay(12);
    sequence.CharaAttach(0, 1.0f, 12);
    EXPECT_EQ(sequence.fade_last->frame, 12 * motion_units);
    EXPECT_EQ(sequence.quake_last->frame, 12 * motion_units);
    EXPECT_EQ(sequence.chara_last->attach_frame, 12 * motion_units);
}

namespace {
class GameplayTimingCamera : public GameplayTimingSites {
protected:
    mgCCamera               camera{1.0f};
    std::unique_ptr<CScene> scene = std::make_unique<CScene>();
    _SEN_CMR_SEQ            nodes[3]{};
    CSceneCmrSeq            sequence;

    void SetUp() override {
        GameplayTimingSites::SetUp();
        camera.SetPos(0.0f, 0.0f, 100.0f);
        camera.SetRef(0.0f, 0.0f, 0.0f);
        ASSERT_EQ(scene->AssignCamera(0, &camera, nullptr), 0);
        scene->active_camera = 0;
        EventScene = scene.get();
        ASSERT_EQ(GetActiveCamera(), &camera);
        sequence.Initialize(nodes, 3);
    }
};
} // namespace

TEST_F(GameplayTimingCamera, OrbitEaseOutRoundsInAuthoredFramesBeforeChaining) {
    // m08's 48 * 0.4 gives 19 easing samples, adding 9 frames to the move.
    sequence.MoveAHD2(0.0f, 48.0f, 100.0f, 48, SCENE_SEQ_EASE_OUT, 0.4f);
    sequence.AHDDelay(1);
    ASSERT_NE(sequence.ahd_seq, sequence.ahd_last);
    auto *const delay = sequence.ahd_last;
    float height = 0.0f;
    for (int frame = 0; frame < 57; ++frame) {
        sequence.Play();
        ASSERT_NE(sequence.ahd_seq, delay) << frame;
        EXPECT_NEAR(sequence.pos[1], height, 0.001f) << frame;
        const float advance = frame < 38 ? 1.0f : (56 - frame) / 19.0f;
        if (update_fields == 1) {
            sequence.Play();
            ASSERT_NE(sequence.ahd_seq, delay) << frame;
            EXPECT_NEAR(sequence.pos[1], height + advance * 0.5f, 0.001f) << frame;
        }
        height += advance;
    }
    sequence.Play();
    EXPECT_EQ(sequence.ahd_seq, delay);
    EXPECT_NEAR(sequence.pos[1], 47.0f, 0.001f);
}

TEST_F(GameplayTimingCamera, EyeAndTargetCoastPreservesDistanceAndLastHold) {
    // d01e01 moves for 300 frames before slowing at 0.96 for 60 frames.
    float eye[4]{300.0f, 0.0f, 100.0f, 1.0f};
    float target[4]{0.0f, -300.0f, 0.0f, 1.0f};
    sequence.Move(eye, target, 300);
    sequence.PRSlowing(0.96f, 60);
    sequence.PRDelay(1);
    ASSERT_NE(sequence.pr_seq, nullptr);
    auto *const coast = sequence.pr_seq->next;
    auto *const delay = sequence.pr_last;
    ASSERT_NE(delay, nullptr);
    ASSERT_NE(coast, nullptr);
    for (int tick = 0; tick < 300 * (2 / update_fields); ++tick) {
        sequence.Play();
    }
    float position = 300.0f;
    float speed = 1.0f;
    for (int frame = 0; frame < 60; ++frame) {
        sequence.Play();
        ASSERT_EQ(sequence.pr_seq, coast) << frame;
        EXPECT_NEAR(sequence.pos[0], position, 0.001f) << frame;
        EXPECT_NEAR(sequence.ref[1], -position, 0.001f) << frame;
        speed = frame < 59 ? speed * 0.96f : 0.0f;
        if (update_fields == 1) {
            sequence.Play();
            ASSERT_EQ(sequence.pr_seq, coast) << frame;
            EXPECT_NEAR(sequence.pos[0], position + speed * 0.5f, 0.001f) << frame;
            EXPECT_NEAR(sequence.ref[1], -position - speed * 0.5f, 0.001f) << frame;
        }
        position += speed;
    }
    sequence.Play();
    EXPECT_EQ(sequence.pr_seq, delay);
    EXPECT_NEAR(sequence.pos[0], position, 0.001f);
    EXPECT_FLOAT_EQ(sequence.pos_vel[0], 0.0f);
    EXPECT_FLOAT_EQ(sequence.ref_vel[1], 0.0f);
}

TEST_F(GameplayTimingSites, QueuedMotionReservesOneAuthoredFrame) {
    _SEN_OBJ_SEQ nodes[3]{};
    CSceneObjSeq sequence;
    sequence.Initialize(nodes, 3);
    auto character = std::make_unique<CCharacter2>();
    auto saved = EventObjHandleMother.eoh[0];
    ASSERT_TRUE(EventObjHandleMother.Set(0, EOH_TYPE_CHARA, 0, character.get()));
    sequence.SetEohNo(0);
    char name[] = "idle";
    sequence.SetMotion(name, 0, -1.0f);
    sequence.NextMotion(name, 0, -1.0f);
    auto *second = sequence.mot_last;
    for (int i = 0; i < 2 / update_fields; ++i) {
        sequence.Play();
        EXPECT_NE(sequence.mot_seq, second);
    }
    for (int i = 0; i < 2 / update_fields; ++i) {
        sequence.Play();
        EXPECT_EQ(sequence.mot_seq, second);
    }
    sequence.Play();
    EXPECT_EQ(sequence.mot_seq, nullptr);
    EventObjHandleMother.eoh[0] = saved;
}

TEST_F(GameplayTimingSites, ObjectSequenceDelayTracksKeepTheirRealTimeDuration) {
    _SEN_OBJ_SEQ nodes[3]{};
    CSceneObjSeq sequence;
    sequence.Initialize(nodes, 3);
    sequence.MotionDelay(12);
    sequence.TexAnimeDelay(12);
    sequence.SeDelay(12);
    ASSERT_NE(sequence.mot_last, nullptr);
    ASSERT_NE(sequence.anm_last, nullptr);
    ASSERT_NE(sequence.se_last, nullptr);
    const int fields_per_authored_frame = 2 / update_fields;
    EXPECT_EQ(sequence.mot_last->frame, 12 * fields_per_authored_frame);
    EXPECT_EQ(sequence.anm_last->frame, 12 * fields_per_authored_frame);
    EXPECT_EQ(sequence.se_last->frame, 12 * fields_per_authored_frame);
}

TEST_F(GameplayTimingSites, EventFadeInConvertsFramesAndClampsZero) {
    auto frames = Integer(60);
    ASSERT_EQ(InvokeNativeExternal(EventScript.ext_func_table[EVENT_EXT_SET_FADE_IN], std::span(&frames, 1)), 1);
    EXPECT_FLOAT_EQ(EventScene->fade.speed, 128.0f / 60);
    frames = Integer(0);
    ASSERT_EQ(InvokeNativeExternal(EventScript.ext_func_table[EVENT_EXT_SET_FADE_IN], std::span(&frames, 1)), 1);
    EXPECT_FLOAT_EQ(EventScene->fade.speed, 128.0f);
}

TEST_F(GameplayTimingSites, FractionalDungeonTimerKeepsTheIntegerScriptContract) {
    const float previous_timer = EventScene->battle_area.timer;
    EventScene->battle_area.timer = 12.5f;
    RS_STACKDATA output = Integer(-1);
    auto ref = Reference(output);
    EXPECT_EQ(InvokeNativeExternal(EventScript.ext_func_table[EVENT_EXT_DNG_GET_TIMER], std::span(&ref, 1), std::span(&output, 1)), 1);
    EXPECT_EQ(output.val.i, 12);
    EventScene->battle_area.timer = previous_timer;
}

TEST_F(GameplayTimingSites, ItemPowerStatusUsesNtscDuration) {
    const CGameData previous_data = GameItemDataManage;
    const auto      previous_index = local_itemdatano_converttable;
    GameItemDataManage.Initialize();
    local_itemdatano_converttable[1] = 0;
    CDataCommon *common = GetCommonItemData(1);
    ASSERT_NE(common, nullptr);
    const CDataCommon previous_common = *common;
    CDataItem         effect;
    effect.use_flags = ITEM_USE_FLAG_ADD_POWER;
    effect.target_flags = 6;
    effect.action_flags = 0;
    auto *const previous_items = GameItemDataManage.item_data;
    const auto  previous_count = GameItemDataManage.item_num;
    common->type = ITEM_DATA_RECOVERY;
    common->list_no = 0;
    GameItemDataManage.item_data = &effect;
    GameItemDataManage.item_num = 1;
    const int previous_loop = PortLoopNo;
    PortLoopNo = LOOP_DUNGEON;
    auto &chara = save->user_data.chara_data[USER_CHARA_MAX];
    chara.hp.max = chara.hp.now = 100;
    chara.status_attr = 0;
    CGameDataUsed item;
    item.item_no = 1;
    item.used_type = USED_ITEM_TYPE_ITEM;
    item.data.item.num = 2;
    CItemUseTarget target;
    target.SetPtr(ITEM_USE_TARGET_CHARA, &chara);
    EXPECT_EQ(MenuUseItemCheckFunc(&item, &target, 1), 1);
    EXPECT_EQ(chara.status_time[0], 900);
    PortLoopNo = previous_loop;
    *common = previous_common;
    GameItemDataManage.item_data = previous_items;
    GameItemDataManage.item_num = previous_count;
    local_itemdatano_converttable = previous_index;
    GameItemDataManage = previous_data;
}

TEST_F(GameplayTimingSites, AquariumMessageUsesNtscDuration) {
    CAquaMes      messages;
    ClsMes        window;
    CGameDataUsed data;
    data.used_type = USED_ITEM_TYPE_NONE;
    data.data.fish.sex = 2; // No gender-change text is needed to check the message lifetime.
    CAquaFish fish;
    fish.data = &data;
    messages.fish_mes = &window;
    messages.ChangeManMessage(&fish);
    EXPECT_EQ(messages.fish_mes_time, 300);
}

TEST_F(GameplayTimingSites, StopwatchAndItemTimeCheckConvertSavedDelta) {
    save->play_time = 1;
    auto start = Integer(EVENT_STOPWATCH_START);
    ASSERT_EQ(InvokeNativeExternal(EventScript.ext_func_table[EVENT_EXT_STOPWATCH], std::span(&start, 1)), 1);
    save->play_time = 51;
    RS_STACKDATA output[] = {Integer(-1), Integer(-1), Integer(-1), Integer(-1)};
    RS_STACKDATA stop[] = {Integer(EVENT_STOPWATCH_STOP), Reference(output[0]), Reference(output[1]),
                           Reference(output[2]), Reference(output[3])};
    ASSERT_EQ(InvokeNativeExternal(EventScript.ext_func_table[EVENT_EXT_STOPWATCH], std::span(stop).first(5), output), 1);
    EXPECT_EQ(output[0].val.i, 0);
    EXPECT_EQ(output[1].val.i, 1);
    EXPECT_EQ(output[2].val.i, 0);
    EXPECT_EQ(output[3].val.i, 1);
    auto &user = save->user_data;
    user.last_refresh_time = 1;
    user.aquarium.last_time = 51;
    user.used_data[0].used_type = USED_ITEM_TYPE_FISH;
    user.used_data[0].data.fish.timer = 100;
    user.RefreshParam();
    EXPECT_EQ(user.used_data[0].data.fish.timer, 40);
    EXPECT_EQ(user.last_refresh_time, 51);
}
