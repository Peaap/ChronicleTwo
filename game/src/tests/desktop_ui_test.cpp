#include "desktop_ui_state.hpp"

#ifdef CT_DESKTOP_UI_STANDALONE
#include <cassert>
#define EXPECT_EQ(a, b) assert((a) == (b))
#define EXPECT_TRUE(a) assert(a)
#define EXPECT_FALSE(a) assert(!(a))
#define TEST(suite, name) void name()
#else
#include <gtest/gtest.h>
#endif

using namespace desktop_ui;

TEST(DesktopUi, HomeIdleHidesOnlyAtRestAndConsumesWakeUntilRelease) {
    HomeIdle idle;
    for (int i = 0; i < HomeIdle::wait; ++i) idle.Step(true, false, false);
    EXPECT_EQ(idle.Visibility(), 1.f);
    idle.Step(true, false, false);
    EXPECT_TRUE(idle.Visibility() < 1.f && idle.Visibility() > 0.f);
    for (int i = 0; i < 600; ++i) idle.Step(true, false, false);
    EXPECT_EQ(idle.Visibility(), 0.f);
    EXPECT_TRUE(idle.Step(true, true, false));
    EXPECT_EQ(idle.Visibility(), 1.f);
    EXPECT_TRUE(idle.Step(true, true, false));
    EXPECT_FALSE(idle.Step(true, false, false));
    EXPECT_FALSE(idle.Step(true, true, false));
    for (int i = 0; i < 600; ++i) idle.Step(true, false, false);
    EXPECT_TRUE(idle.Step(true, false, true));
    EXPECT_FALSE(idle.Step(true, true, false));
    for (int i = 0; i < 600; ++i) idle.Step(false, false, false);
    EXPECT_EQ(idle.Visibility(), 1.f);
}

TEST(DesktopUi, HomeCreditFadesOncePerTrackWhileTheMenuStaysAsleep) {
    HomeIdle idle;
    HomeMusicCredit credit;
    for (int i = 0; i < 600; ++i) {
        idle.Step(true, false, false);
        credit.Step("first");
    }
    EXPECT_EQ(credit.Visibility(), 0.f);
    for (int frame = 0; frame <= 360; ++frame) {
        idle.Step(true, false, false);
        credit.Step("second");
        EXPECT_EQ(idle.Visibility(), 0.f);
        if (frame == 0 || frame >= 270) EXPECT_EQ(credit.Visibility(), 0.f);
        if (frame == 15 || frame == 240) EXPECT_EQ(credit.Visibility(), .5f);
        if (frame >= 30 && frame <= 210) EXPECT_EQ(credit.Visibility(), 1.f);
    }
    EXPECT_TRUE(idle.Step(true, true, false));
}

TEST(DesktopUi, HomeWaitsForNeutralAndScrollsThroughBackRow) {
    HomeFocus focus;
    EXPECT_FALSE(focus.Released(false));
    EXPECT_FALSE(focus.Released(true));
    EXPECT_TRUE(focus.Released(false));
    focus.Move(99, 12);
    EXPECT_EQ(focus.row, 11);
    EXPECT_EQ(focus.first, 6);
    focus.Move(-1, 12);
    EXPECT_EQ(focus.first, 0);
    EXPECT_EQ(focus.row, 0);
}

TEST(DesktopUi, OpeningAndConfirmingDefaultsToCancel) {
    QuitDialog dialog;
    EXPECT_EQ(dialog.Step(true, false, true, true, false), QuitResult::Consumed);
    EXPECT_TRUE(dialog.open);
    EXPECT_FALSE(dialog.quit_selected);
    EXPECT_EQ(dialog.Step(true, false, false, true, false), QuitResult::Consumed);
    EXPECT_FALSE(dialog.open);
    EXPECT_TRUE(dialog.draining);
}

TEST(DesktopUi, QuitRequiresAnExplicitChoiceAndConfirmation) {
    QuitDialog dialog;
    dialog.Step(true, false, true, false, false);
    EXPECT_EQ(dialog.Step(true, true, false, false, false, 1), QuitResult::Consumed);
    EXPECT_TRUE(dialog.open);
    EXPECT_EQ(dialog.Step(true, false, false, true, false), QuitResult::Quit);
}

TEST(DesktopUi, CancelCannotCloseTheUnderlyingMenuWhileItsButtonIsHeld) {
    QuitDialog dialog;
    dialog.Step(true, false, true, false, false);
    EXPECT_EQ(dialog.Step(true, false, false, false, true), QuitResult::Consumed);
    EXPECT_EQ(dialog.Step(true, false, false, false, true), QuitResult::Consumed);
    EXPECT_EQ(dialog.Step(true, true, false, false, false), QuitResult::Consumed);
    EXPECT_EQ(dialog.Step(true, true, false, false, false), QuitResult::Pass);
}

TEST(DesktopUi, HiddenMenusCannotQuitAndClearOldSelection) {
    QuitDialog dialog;
    dialog.Step(true, false, true, false, false);
    EXPECT_EQ(dialog.Step(false, false, true, true, false, 1, 1), QuitResult::Pass);
    EXPECT_FALSE(dialog.open);
    EXPECT_FALSE(dialog.visible);
}

TEST(DesktopUi, MouseCancelAndQuitRequireTheirOwnButtonHit) {
    QuitDialog dialog;
    dialog.Step(true, false, true, false, false);
    EXPECT_EQ(dialog.Step(true, false, false, false, false, 0, 0), QuitResult::Consumed);
    EXPECT_FALSE(dialog.open);
    dialog.Step(true, true, false, false, false);
    dialog.Step(true, false, true, false, false);
    EXPECT_EQ(dialog.Step(true, false, false, false, false, 0, 1), QuitResult::Quit);
}

TEST(DesktopUi, DungeonPlayDoesNotConsumeOrRestartTheUpdateNotice) {
    UpdateNotice notice;
    EXPECT_EQ(notice.Step(false, 0), 0);
    EXPECT_EQ(notice.Step(false, 1000), 0);
    EXPECT_EQ(notice.Step(true, 1001), 0);
    EXPECT_EQ(notice.Step(true, 1002), 1);
    EXPECT_EQ(notice.Step(false, 1003), 0);
    EXPECT_EQ(notice.Step(true, 5000), 1);
    EXPECT_EQ(notice.Step(true, 5006), 0);
    EXPECT_EQ(notice.Step(false, 5010), 0);
    EXPECT_EQ(notice.Step(true, 5020), 0);
}

TEST(DesktopUi, AutosaveNoticeReportsActualOutcomeAndExpiresByTime) {
    SaveNotice notice;
    EXPECT_EQ(notice.At(1), SaveResult::None);
    notice.Complete(true, 10);
    EXPECT_EQ(notice.At(12.99), SaveResult::Saved);
    EXPECT_EQ(notice.At(13), SaveResult::None);
    notice.Complete(false, 20);
    EXPECT_EQ(notice.At(27.99), SaveResult::Failed);
    EXPECT_EQ(notice.At(28), SaveResult::None);
    notice.Complete(true, 29);
    EXPECT_EQ(notice.At(29), SaveResult::Saved);
}

#ifdef CT_DESKTOP_UI_STANDALONE
int main() {
    HomeCreditFadesOncePerTrackWhileTheMenuStaysAsleep();
    HomeIdleHidesOnlyAtRestAndConsumesWakeUntilRelease();
    OpeningAndConfirmingDefaultsToCancel();
    QuitRequiresAnExplicitChoiceAndConfirmation();
    CancelCannotCloseTheUnderlyingMenuWhileItsButtonIsHeld();
    HiddenMenusCannotQuitAndClearOldSelection();
    MouseCancelAndQuitRequireTheirOwnButtonHit();
    DungeonPlayDoesNotConsumeOrRestartTheUpdateNotice();
    AutosaveNoticeReportsActualOutcomeAndExpiresByTime();
}
#endif
