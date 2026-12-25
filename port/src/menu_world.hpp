#pragma once

#include <optional>
#include <unordered_set>

#include "gfx/gfx.hpp"
#include "ui/menu_layout.hpp"

class CMenuPosDataForm;
struct MENU_INIT_ARG;

namespace gfx {
struct DisplayList;
}

// Layout helpers for the Items page inside the town and dungeon pause menus.
namespace menuworld {

// The form animation remains in its original coordinates. Drawing, targeting
// and hit testing add this translation to the current animation sample.
dc2::ui::MenuTranslation ItemFormOffset(const CMenuPosDataForm &form);
dc2::ui::MenuTranslation ItemModelOffset();
enum class ItemRegion { Bag, Equipment, Preview };
// Horizontal spread applied after layout, in logical UI units.
float ItemRegionShift(ItemRegion region);
bool ItemLensOnRight();

/**
 * Interpolation key that tags the 2D draws of the player's effects on the dungeon pause frame.
 */
inline constexpr gfx::InterpKey kPlayerEffectKey = 0x504C415945464643;

/**
 * What the playerless picture leaves out of the recorded frame.
 */
struct PlayerlessFilter {
    std::unordered_set<gfx::InterpKey> keys;                               /**< Meshes of the player, its shadows, outlines and effect scripts. */
    std::unordered_set<gfx::InterpKey> trailing_run_keys;                  /**< Meshes left out only as the last contiguous run they form. */
    gfx::TextureHandle                 outline_target = gfx::kNullTexture; /**< Render target the outline composites sample, or none. */
};

/**
 * Builds both pause pictures in one replay. It draws the filtered world, copies it to clean, then draws the full
 * world. The replay has its own mesh indices and omits the gameplay scene boundary.
 */
void BuildPlayerlessReplay(const gfx::DisplayList &source, const PlayerlessFilter &filter, gfx::TextureHandle clean,
                           gfx::DisplayList &replay);

// Tracks the field menu for widescreen Item panel placement.
void MenuOpening(const MENU_INIT_ARG *arg);
void MenuClosed();
gfx::UiLayer PointerLayer();

bool ItemPage();

/**
 * While alive, an Item page draw spreads its panels.
 */
class ItemDrawScope {
public:
    ItemDrawScope();
    ItemDrawScope(const ItemDrawScope &) = delete;
    ItemDrawScope &operator=(const ItemDrawScope &) = delete;

private:
    std::optional<gfx::UiAnchorScope> anchor;
};

/**
 * True while a cursor form draws, whose pieces are not clipped to the logical frame.
 */
bool CursorDrawing();

/**
 * While alive, the Item page's cursor forms draw, so their selection frame keeps the cursor's shift rather than its side.
 */
class CursorDrawScope {
public:
    CursorDrawScope();
    ~CursorDrawScope();
    CursorDrawScope(const CursorDrawScope &) = delete;
    CursorDrawScope &operator=(const CursorDrawScope &) = delete;
};

/**
 * The fixed split between the Item page's character and bag panels.
 */
float ItemPanelSplit(const CMenuPosDataForm *board);

/**
 * True when one of a form's drawn parts spans the whole screen width, which no panel side can hold.
 */
bool ScreenWideForm(const CMenuPosDataForm &form);

/**
 * The side a form occupies at its inward action's resting position.
 */
int ItemPanelSide(const CMenuPosDataForm &form, float split);

/**
 * True for common menu forms that retain their own coordinates as the Item page closes.
 */
bool RootChromeUnanchored(const CMenuPosDataForm &form);

/**
 * The anchor an Item page form is drawn with, or none outside the spread Item page.
 */
std::optional<gfx::UiAnchor> FormAnchor(const CMenuPosDataForm &form);

/**
 * The anchor of the Item page's selection frame, which moves whole with the panel it is on; none within a cursor form.
 */
std::optional<gfx::UiAnchor> SelectionAnchor();

/**
 * True for the Item page's cursor forms, which move with the cursor across the spread.
 */
bool CursorForm(const CMenuPosDataForm &form);

/**
 * False while the Item frame or its panels are still moving.
 */
bool CursorShown();

/**
 * The x shift the Item page's cursor forms are drawn with at retail x, easing from the left panels' shift to the right's.
 */
float CursorShift(float x);

/**
 * The x shift every cursor piece is drawn with, taken from the selection frame so the hand and frame move as one.
 */
float CursorFrameShift();

/**
 * The retail layout's x under a pointer at logical x on the spread Item page.
 */
float RetailPointerX(float x);


/**
 * Maps a pointer x on the spread Item page, with the left panels moved by shift (zero or negative) and the
 * right ones by -shift about split, back to the retail layout; the gap between them is off the layout, or the
 * bag's first column while an item is held.
 */
float SpreadPointerX(float x, float shift, float split, bool holding);

/**
 * Where a retail layout x of the Item page is shown once its panels spread.
 */
float SpreadX(float retail_x);

} // namespace menuworld
