#pragma once

#include <span>
#include <string_view>

#include "mg_tanime.hpp"

class mgCDrawPrim;
class CMenuPosDataForm;

namespace dc2::text {

/**
 *
 * Names the menu atlas's two letterings.
 *
 */
enum class MenuLettering {
    Words, /**< The pause menu's words. */
    Board, /**< The time board's words and figures. */
};

bool DrawMenuFormLabel(mgCDrawPrim &prim, mgRect<float> put, mgRect<int> art, const char *form, const char *part);
bool DrawInventoryFormLabel(mgCDrawPrim &prim, mgRect<float> put, const char *form, const char *part);
bool DrawCharacterFormLabel(mgCDrawPrim &prim, mgRect<float> put, const char *form, const char *part);
bool DrawInventionFormLabel(mgCDrawPrim &prim, mgRect<float> put, const char *form, const char *part);
bool DrawGeoramaFormLabel(mgCDrawPrim &prim, mgRect<float> put, const char *form, const char *part);

enum class MenuValueStyle { Default = 0, Price, ItemCount, Quantity, Gauge };
enum class MenuTextAlign { Centre, Right, Left };

void SetMenuValue(CMenuPosDataForm &form, char *field, int value, MenuValueStyle style);

// Draws a value at the menu's layout anchor. Returns false when bitmap text is selected.
bool DrawMenuValue(mgCDrawPrim &prim, int value, int x, int y, MenuValueStyle style, MenuTextAlign align);
bool DrawMenuValue(mgCDrawPrim &prim, int value, int x, int y, MenuValueStyle style, MenuTextAlign align,
                   int width, int height, int spacing, int vertical_spacing);
bool DrawMenuCurrency(mgCDrawPrim &prim, mgRect<float> area, std::string_view text);
enum class CraftingLabel { RequiredItem, Yes, No };
bool DrawCraftingLabel(mgCDrawPrim &prim, mgRect<float> area, CraftingLabel label);
bool DrawQuantityMark(mgCDrawPrim &prim, mgRect<float> area, bool shortage);
enum class MapLabel { FloorInfo, Entrance, Exit, Boss, Next, Seal };
bool DrawMapLabel(mgCDrawPrim &prim, mgRect<float> area, mgRect<int> art, MapLabel label);
bool DrawMapTitle(mgCDrawPrim &prim, mgRect<float> area, int dungeon);
bool DrawWorldMapTitle(mgCDrawPrim &prim, mgRect<float> area);

// Draws a digit or slash into a gauge's original cell so its spacing and tint are preserved.
bool DrawGaugeGlyph(mgCDrawPrim &prim, mgRect<float> put, char glyph);
bool DrawMenuDigit(mgCDrawPrim &prim, mgRect<int> put, int digit);
bool DrawMenuDigit(mgCDrawPrim &prim, mgRect<int> put, int digit, MenuValueStyle style);
bool DrawClockDigit(mgCDrawPrim &prim, mgRect<int> put, int digit);
bool UsesSharpClockText();

// The replacement clock lettering already draws one shadow for each cell.
bool MenuLetteringHasClockShadow(const char *form, const char *part);

// Sets an additional pause menu word in the same lettering as its atlas words.
bool DrawPauseMenuLabel(mgCDrawPrim &prim, std::string_view text, float x, float baseline, float max_width);

/**
 *
 * Places a lettering's font in its cells, in texels.
 *
 */
struct MenuLabelGeometry {
    float em;       /**< Em of the font in texels. */
    float start;    /**< Texels from the cell's left edge to the pen. */
    float baseline; /**< Texels from the cell's top to the baseline. */
};

/**
 *
 * Returns where a lettering's font sets its words.
 *
 */
MenuLabelGeometry MenuLabelGeometryOf(MenuLettering lettering);

/**
 *
 * Describes a word the English menu atlas paints.
 *
 */
struct MenuLabelWord {
    const char      *cell; /**< Name of the word's cell in the menu layout, in Shift-JIS. */
    std::string_view text; /**< Text of the word. */
    float            dx;   /**< Texels the word sits right of its lettering's pen. */
    float            dy;   /**< Texels the word sits below its lettering's baseline. */
};

/**
 *
 * Returns the words of a lettering.
 *
 */
std::span<const MenuLabelWord> MenuLabelWords(MenuLettering lettering);

} // namespace dc2::text
