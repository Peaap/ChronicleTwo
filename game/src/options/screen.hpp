#pragma once

#include <array>
#include <cstdint>

#include "desktop_ui_state.hpp"
#include "ui/layout.hpp"
#include "ui/pointer.hpp"
#include "gfx/gfx.hpp"

struct Config;

namespace options {

constexpr int kVisibleRows = 8;
constexpr int kRowY = 120;
constexpr int kRowStep = 24;
constexpr int kLeft = 82;
constexpr int kRight = 434;
constexpr int kValueX = 288;
constexpr int kPages = 6;
// The keyboard's and the controller's bindings, two sets apart.
constexpr int kBindingsPage = kPages - 2;
constexpr int kPadBindingsPage = kPages - 1;
using Box = dc2::ui::Rect;
constexpr Box CategoryBox(int index) { return {20, 120 + index * 28, 84, 25}; }
constexpr int kListLeft = 116;
constexpr int kGraphicsPage = 0;
constexpr int kActionY = 343;
constexpr int kActionHeight = 27;
constexpr int kApplyX = 194;
constexpr int kRestartX = 318;
constexpr int kGraphicsActionWidth = 116;
constexpr int kConfirmY = 252;
constexpr int kConfirmCancelX = 127;
constexpr int kConfirmRestartX = 265;
constexpr int kConfirmWidth = 120;
constexpr Box kEntryButton{284, 51, 160, 25};
constexpr Box kBackButton{kLeft, kActionY, 105, kActionHeight};
constexpr Box kResetButton{272, kActionY, kRight - 272, kActionHeight};
constexpr Box kApplyButton{kApplyX, kActionY, kGraphicsActionWidth, kActionHeight};
constexpr Box kRestartButton{kRestartX, kActionY, kGraphicsActionWidth, kActionHeight};
constexpr Box kConfirmCancel{kConfirmCancelX, kConfirmY, kConfirmWidth, kActionHeight};
constexpr Box kConfirmRestart{kConfirmRestartX, kConfirmY, kConfirmWidth, kActionHeight};
constexpr Box kRows{kListLeft, kRowY, kRight - kListLeft, kVisibleRows * kRowStep};

constexpr Box RowBox(int slot, int visible_rows) {
    return dc2::ui::Cell(kRows, 0, slot, 1, visible_rows);
}

inline constexpr bool kGameRestart = true;

/**
 * Reports whether a page edits keyboard or controller bindings.
 */
constexpr bool BindingPage(int page) { return page == kBindingsPage || page == kPadBindingsPage; }

struct State {
    bool                    open = false;
    int                     page = 0;
    std::array<int, kPages> row{};
    std::array<int, kPages> first{};
    int                     binding = -1;
    int                     visible_rows = kVisibleRows;
    bool                    save_failed = false;
    bool                    graphics_saved = false;
    bool                    graphics_restart_needed = false;
    desktop_ui::QuitDialog  restart_dialog;
};

enum class HitKind {
    None,
    Entry,
    Tab,
    Row,
    Previous,
    Next,
    Back,
    ResetBinding,
    ApplyGraphics,
    Restart,
    CancelRestart,
    ConfirmRestart
};

struct Hit {
    HitKind kind = HitKind::None;
    int     index = -1;
    int     direction = 0;
};

using Point = dc2::ui::Point;

// The PC SETTINGS entry and page, in UI units with a 4-unit margin.
constexpr gfx::LogicalRect kEntryBounds{.x = 280, .y = 47, .w = 168, .h = 33};
constexpr gfx::LogicalRect kPageBounds{.x = 8, .y = 45, .w = 496, .h = 409};

// Places the page's coordinates in UI space: scaled by scale about the logical frame's centre, which
// is also where the UI scale scales from.
struct View {
    float centre_x = 0;
    float centre_y = 0;
    float scale = 1;

    [[nodiscard]] Point ToUi(Point page) const;
    [[nodiscard]] Point ToPage(Point ui) const;
};

Point PointerToUi(float x, float y, int window_width, int window_height, const gfx::LogicalMapping &mapping);
// The largest view, up to the UI's own size, that keeps bounds inside visible (logical units) at
// ui_scale, so every UI scale leaves this page whole and reachable.
View FitView(const gfx::LogicalRect &bounds, const gfx::LogicalRect &visible, const gfx::LogicalRect &frame,
             float ui_scale);
// The view for the entry or the open page on the main target's current layout.
View CurrentView(const State &state);
// The pointer in page coordinates.
Point PointerPosition();
bool  Pointing();
// Handles PC options input and forwards retail Options cancel to the pad edge.
bool Run();
/**
 * Reports whether binding capture or release of a newly bound input is pending.
 */
bool Capturing();
bool HasPendingGraphics();
Config GraphicsConfig();
Hit  HitTest(const State &state, float x, float y);
// Shows a tab, wrapping at either end; a change of tab plays the retail cursor sound and returns true.
bool SelectPage(State &state, int page);
void MoveRow(State &state, int direction);
void NavigatePointer(State &state, Point point, bool moved, float wheel);

// Raw held-button repeat is independent of the retail menu's repeat bookkeeping.
class Repeat {
public:
    std::uint16_t Step(std::uint16_t held);
    void          Reset(std::uint16_t held = 0);

private:
    std::array<int, 16> frames_{};
};

extern State g_screen;
void         Draw();
void         OpenFromPause();
void         OpenFromHome();
bool         FromHome();
bool         RunFromHome();
bool         FromPauseMenu();

} // namespace options
