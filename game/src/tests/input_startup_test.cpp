#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <utility>

#include "platform/input.hpp"
#include "platform/input_script.hpp"
#include "platform/input_startup.hpp"
#include "platform/settings.hpp"

namespace {
/**
 * Supplies an isolated virtual gamepad for the game's input preferences.
 */
class InputStickSettings : public testing::Test {
protected:
    SDL_JoystickID joystick_id = 0;    /**< Virtual device identifier. */
    SDL_Joystick  *joystick = nullptr; /**< Open virtual controller. */

    void SetUp() override {
        InputShutdown();
        SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x1234/0x5678");
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        InputInitForRun(false);
        InputApplyGameConfig(HostSettings{});
        SDL_VirtualJoystickDesc description{};
        SDL_INIT_INTERFACE(&description);
        description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        description.vendor_id = 0x1234;
        description.product_id = 0x5678;
        description.naxes = SDL_GAMEPAD_AXIS_COUNT;
        description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        description.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
        description.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
        description.name = "Camera settings test";
        joystick_id = SDL_AttachVirtualJoystick(&description);
        ASSERT_NE(joystick_id, 0u) << SDL_GetError();
        joystick = SDL_OpenJoystick(joystick_id);
        ASSERT_NE(joystick, nullptr) << SDL_GetError();
    }

    void TearDown() override {
        SDL_CloseJoystick(joystick);
        if (joystick_id != 0) {
            SDL_DetachVirtualJoystick(joystick_id);
        }
        InputShutdown();
        SDL_ResetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT);
        SDL_ResetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS);
    }
};
} // namespace

TEST_F(InputStickSettings, DefaultsReverseRightStickWhileLeftStickStaysUninverted) {
    for (const auto axis : {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY,
                            SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY}) {
        ASSERT_TRUE(SDL_SetJoystickVirtualAxis(joystick, axis, 20000));
    }
    InputPoll();
    EXPECT_LT(InputGetPad(0).right_x, kInputAxisCentre);
    EXPECT_LT(InputGetPad(0).right_y, kInputAxisCentre);
    EXPECT_GT(InputGetPad(0).left_x, kInputAxisCentre);
    EXPECT_GT(InputGetPad(0).left_y, kInputAxisCentre);

    for (bool invert_x : {false, true}) {
        for (bool invert_y : {false, true}) {
            HostSettings settings;
            settings.stick_invert_x = invert_x;
            settings.stick_invert_y = invert_y;
            InputApplyGameConfig(settings);
            InputPoll();
            EXPECT_EQ(InputGetPad(0).right_x > kInputAxisCentre, invert_x);
            EXPECT_EQ(InputGetPad(0).right_y > kInputAxisCentre, invert_y);
            EXPECT_GT(InputGetPad(0).left_x, kInputAxisCentre);
            EXPECT_GT(InputGetPad(0).left_y, kInputAxisCentre);
            InputSetLookOnLeftStick(true);
            InputPoll();
            EXPECT_GT(InputGetPad(0).left_x, kInputAxisCentre);
            EXPECT_GT(InputGetPad(0).left_y, kInputAxisCentre);
            InputSetLookOnLeftStick(false);
        }
    }
}

TEST(InputStartup, HeadlessLeavesControllerSubsystemsOff) {
    ASSERT_EQ(SDL_WasInit(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK), 0u);
    InputInitForRun(true);
    EXPECT_EQ(SDL_WasInit(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK), 0u);
    InputShutdown();
}

TEST_F(InputStickSettings, LocomotionRetainsShallowAnglesAndSubByteTravelAcrossLatches) {
    ASSERT_TRUE(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 30000));
    ASSERT_TRUE(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, -4000));
    InputPoll();
    InputLatchPad(0);
    const auto first = InputGetMovementStick();
    EXPECT_NEAR(first.y / first.x, (-4000.0f / 32768.0f) / (30000.0f / 32767.0f), 1e-6f);
    EXPECT_LT(std::hypot(first.x, first.y), 0.95f);

    const auto legacy_x = InputGetPad(0).left_x;
    ASSERT_TRUE(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 30001));
    InputPoll();
    EXPECT_EQ(InputGetPad(0).left_x, legacy_x);
    EXPECT_EQ(InputGetMovementStick().x, first.x);
    InputLatchPad(0);
    EXPECT_GT(InputGetMovementStick().x, first.x);

    ASSERT_TRUE(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 32767));
    ASSERT_TRUE(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, 32767));
    InputPoll();
    InputLatchPad(0);
    const auto diagonal = InputGetMovementStick();
    EXPECT_FLOAT_EQ(diagonal.x, diagonal.y);
    EXPECT_NEAR(std::hypot(diagonal.x, diagonal.y), 1.0f, 1e-6f);

    ASSERT_TRUE(SDL_DetachVirtualJoystick(joystick_id));
    joystick_id = 0;
    InputPoll();
    EXPECT_EQ(InputGetMovementStick().x, 0.0f);
    EXPECT_EQ(InputGetMovementStick().y, 0.0f);
}

TEST_F(InputStickSettings, FullCircleUsesTheSameRadialResponseAtEveryHeading) {
    for (float radius : {0.149f, 0.151f, 0.35f, 0.70f, 1.0f}) {
        for (int degree = 0; degree < 360; ++degree) {
            SCOPED_TRACE(::testing::Message() << "radius=" << radius << " degree=" << degree);
            const float angle = degree * (std::numbers::pi_v<float> / 180.0f);
            const float x = std::cos(angle), y = std::sin(angle);
            const auto raw = [radius](float axis) {
                return static_cast<Sint16>(std::lround(axis * radius * (axis < 0 ? 32768.0f : 32767.0f)));
            };
            ASSERT_TRUE(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, raw(x)));
            ASSERT_TRUE(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, raw(y)));
            InputPoll();
            InputLatchPad(0);
            const auto stick = InputGetMovementStick();
            const float expected = radius <= 0.15f ? 0.0f : (radius - 0.15f) / 0.85f;
            // Allow for rounding the ideal circle to SDL's two 16-bit axis samples.
            EXPECT_NEAR(stick.x, x * expected, 0.00004f);
            EXPECT_NEAR(stick.y, y * expected, 0.00004f);
        }
    }
}

TEST(InputStartup, ScriptedLocomotionUsesRadialStickBeforeKeyboardWalk) {
    InputShutdown();
    InputInitForRun(true);
    InputApplyGameConfig(HostSettings{});
    InputScript script;
    std::string error;
    ASSERT_TRUE(InputScriptParse("0 key:w key:left_shift 134 135 255 128\n1 key:w 224 144 255 128\n", script, error)) << error;
    InputScriptInstall(std::move(script));
    InputLatchPad(0);
    EXPECT_FLOAT_EQ(InputGetMovementStick().x, 0.0f);
    EXPECT_FLOAT_EQ(InputGetMovementStick().y, -0.5f);
    InputScriptApply(1);
    InputLatchPad(0);
    const auto stick = InputGetMovementStick();
    EXPECT_GT(stick.x, 0.0f);
    EXPECT_NEAR(stick.y / stick.x, 16.0f / 96.0f, 1e-6f);
    EXPECT_EQ(InputGetLookPad(0).left_y, 144);
    InputSetMovementLocked(true);
    EXPECT_EQ(InputGetMovementStick().x, 0.0f);
    InputSetMovementLocked(false);
    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    InputHandleEvent(focus);
    EXPECT_EQ(InputGetMovementStick().x, 0.0f);
    InputScriptInstall({});
    InputShutdown();
}

TEST(InputStartup, RepeatedInitializationReleasesExactlyItsOwnControllerSubsystemReference) {
    ASSERT_EQ(SDL_WasInit(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK), 0u);
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_GAMEPAD)) << SDL_GetError();
    InputInitForRun(false);
    InputInitForRun(false);
    InputShutdown();
    EXPECT_NE(SDL_WasInit(SDL_INIT_GAMEPAD), 0u);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    EXPECT_EQ(SDL_WasInit(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK), 0u);
}

TEST(InputStartup, ShutdownRetiresScriptedControllerSnapshotsBeforeTheNextSession) {
    const InputPadState scripted{.buttons = kInputCross, .left_x = 255, .right_y = 0, .connected = true};
    for (int pad = 0; pad < kInputPadCount; ++pad) {
        InputSetOverride(pad, &scripted);
        ASSERT_EQ(InputGetPad(pad).buttons, kInputCross);
    }
    InputShutdown();
    InputInitForRun(true);
    for (int pad = 0; pad < kInputPadCount; ++pad) {
        const auto &state = InputGetPad(pad);
        EXPECT_EQ(state.buttons, 0u);
        EXPECT_EQ(state.left_x, kInputAxisCentre);
        EXPECT_EQ(state.right_y, kInputAxisCentre);
        EXPECT_FALSE(state.connected);
    }
    InputShutdown();
}

TEST(InputStartup, HeadlessKeepsScriptedFirstPad) {
    InputScript script;
    std::string error;
    ASSERT_TRUE(InputScriptParse("0 cross start 255 128 128 128\n", script, error)) << error;
    InputInitForRun(true);
    InputScriptInstall(std::move(script));
    InputPoll();
    InputScriptApply(0);
    const InputPadState &actual = InputGetPad(0);
    EXPECT_TRUE(actual.connected);
    EXPECT_EQ(actual.buttons, kInputCross | kInputStart);
    EXPECT_EQ(actual.left_x, 255);
    InputScriptInstall({});
    InputShutdown();
}

TEST(InputStartup, HeadlessKeepsScriptedKeyboard) {
    InputScript script;
    std::string error;
    ASSERT_TRUE(InputScriptParse("0 key:Space\n", script, error)) << error;
    InputInitForRun(true);
    InputScriptInstall(std::move(script));
    InputPoll();
    InputScriptApply(0);
    EXPECT_NE(InputGetPad(0).buttons & kInputCross, 0u);
    InputScriptInstall({});
    InputShutdown();
}

TEST(InputStartup, WindowedStillInitializesControllers) {
    InputInitForRun(false);
    EXPECT_EQ(SDL_WasInit(SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK), SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK);
    InputShutdown();
}
