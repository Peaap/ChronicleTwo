#include "text/menu_label.hpp"

#include <algorithm>
#include <charconv>

#include "mainloop.hpp"
#include "menudraw.hpp"
#include "mg_drawprim.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "platform/config.hpp"
#include "text/lettering.hpp"

namespace dc2::text {
namespace {

// The words the English atlas paints, by the name of their cell (Shift-JIS, as the menu's layout holds it), each
// offset from its lettering's pen and baseline where its painting has it. From scripts/font/menu_font.json's and
// board_font.json's "words", which fit_menu_font.py measured. The board's figures share one strip cell.
constexpr char kFigures[] = "\x8e\x9e\x8a\xd4\x90\x94"; // 時間数

constexpr MenuLabelWord kWords[] = {
    {.cell = "mi_item_ic",   .text = "Item",      .dx = 0.0f,    .dy = -0.25f },
    {.cell = "mi_chr_ic",    .text = "Character", .dx = 0.0f,    .dy = 0.312f },
    {.cell = "mi_invent_ic", .text = "Make",      .dx = -0.251f, .dy = -0.188f},
    {.cell = "mi_move_ic",   .text = "Move",      .dx = 0.188f,  .dy = -0.189f},
    {.cell = "mi_op_ic",     .text = "Options",   .dx = 0.0f,    .dy = 0.312f },
    {.cell = "mi_mn_ic",     .text = "Help",      .dx = -0.062f, .dy = -0.25f },
    {.cell = "mi_hatena_ic", .text = "???",       .dx = -0.562f, .dy = -0.625f},
};

constexpr MenuLabelWord kBoard[] = {
    {.cell = "\x93\xfa\x96\xda", .text = "Day",    .dx = 1.438f,  .dy = -0.625f},
    {.cell = "\x96\xa2\x97\x88", .text = "Future", .dx = 0.125f,  .dy = 0.125f },
    {.cell = "AM",               .text = "AM",     .dx = -1.312f, .dy = -2.875f},
    {.cell = "PM",               .text = "PM",     .dx = 0.188f,  .dy = -2.875f},
    {.cell = "::",               .text = ":",      .dx = -0.562f, .dy = -0.75f },
    {.cell = kFigures,           .text = "0",      .dx = 0.312f,  .dy = 0.938f },
    {.cell = kFigures,           .text = "1",      .dx = 0.0f,    .dy = 1.0f   },
    {.cell = kFigures,           .text = "2",      .dx = 0.125f,  .dy = 1.125f },
    {.cell = kFigures,           .text = "3",      .dx = 0.0f,    .dy = 1.0f   },
    {.cell = kFigures,           .text = "4",      .dx = -0.188f, .dy = 1.125f },
    {.cell = kFigures,           .text = "5",      .dx = -0.688f, .dy = 0.938f },
    {.cell = kFigures,           .text = "6",      .dx = -0.062f, .dy = 1.125f },
    {.cell = kFigures,           .text = "7",      .dx = 0.188f,  .dy = 0.938f },
    {.cell = kFigures,           .text = "8",      .dx = -0.438f, .dy = 1.0f   },
    {.cell = kFigures,           .text = "9",      .dx = 0.5f,    .dy = 0.938f },
};

// How each lettering is painted. The words are lit grey on a dark violet rim a texel and a third wide, with the
// rimmed letters again a texel and a half right and down as their shadow, fading to 75% of its strength as it
// leaves them; set by eye in the game over the painting's measured rim of a texel and a half and shadow of 1.25
// texels across. The time board has a small outline and one short shadow.
constexpr LetteringStyle kStyles[] = {
    {.typeface = dc2::font::Typeface::Menu,  .rim = 1.3f, .shadow_x = 1.55f, .shadow_y = 1.5f, .shadow_floor = 0.75f, .fill = 217.0f, .dark = {29.0f, 24.0f, 34.0f}},
    {.typeface = dc2::font::Typeface::Board, .rim = 0.25f, .shadow_x = 0.5f, .shadow_y = 0.65f, .shadow_floor = 0.72f, .fill = 236.0f, .dark = {20.0f, 15.0f, 12.0f}},
};

constexpr LetteringStyle kItemCountStyle = {
    .typeface = dc2::font::Typeface::Board, .rim = 0.85f, .shadow_x = 0.6f, .shadow_y = 0.75f,
    .shadow_floor = 1.0f, .fill = 245.0f, .dark = {12.0f, 12.0f, 16.0f},
};

bool UsesNamedMenuText() {
    return ConfigGet().font_sharp && LanguageCode >= LANG_JAPANESE && LanguageCode <= LANG_SPANISH;
}

using LocalizedLabel = std::string_view[6];

// The original wording transcribed from each locale's in-game atlas.
constexpr LocalizedLabel kPauseText[] = {
    {"アイテム", "Item", "Objets", "Gegenstand", "Oggetto", "Objetos"},
    {"キャラクター", "Character", "Personnages", "Charakter", "Personaggio", "Personajes"},
    {"つくる", "Make", "Fabriquer", "Bauen", "Crea", "Hacer"},
    {"いどう", "Move", "Voyager", "Bewegen", "Vai", "Viajar"},
    {"オプション", "Options", "Options", "Optionen", "Opzioni", "Opciones"},
    {"ヘルプ", "Help", "Aide", "Hilfe", "Guida", "Ayuda"},
    {"???", "???", "???", "???", "???", "???"},
};
constexpr LocalizedLabel kClockDay = {"日目", "Day", "Jour", "Tag", "Giorno", ""};
constexpr LocalizedLabel kClockFuture = {"未来", "Future", "futur", "Zukunft", "Futuro", "Futuro"};
constexpr LocalizedLabel kCurrencyGilda = {"ギルダ", "Gilda", "Gilda", "Gilda", "Gilda", "Gildas"};
constexpr LocalizedLabel kCurrencyExp = {"EXP", "EXP", "PEx", "EP", "ESP", "EXP."};
constexpr LocalizedLabel kCurrencyMedals = {"枚", "Medals", "Médailles", "Orden", "Medaglie", "Medallas"};
constexpr LocalizedLabel kCurrencyEach = {"", "each", "l'objet", "je", "l'uno", ""};
constexpr LocalizedLabel kShopBuyable = {"買えるもの", "Buyable Items", "Objets en vente", "Zum Verkauf", "Oggetti Acquistabili", "Objetos"};
constexpr LocalizedLabel kShopAvailable = {"もらえるもの", "Available", "Disponible", "Verfügbar", "Disponibile", "Disponibles"};
constexpr LocalizedLabel kShopInventory = {"所持数", "Inventory", "Inventaire", "Inventar", "Inventario", "Inventario"};
constexpr LocalizedLabel kShopQuit = {"やめる", "Quit", "Quitter", "Abbrechen", "Annulla", "Salir"};
constexpr LocalizedLabel kCraftingLabels[] = {
    {"消費アイテム", "Required Item", "Objet nécessaire", "Benötigt", "Oggetto Necessario", "Objeto necesario"},
    {"はい", "YES", "OUI", "JA", "SÌ", "SÍ"},
    {"いいえ", "NO", "NON", "NEIN", "NO", "NO"},
};
constexpr LocalizedLabel kOptionOn = {"ON", "ON", "ON", "AN", "ON", "SÍ"};
constexpr LocalizedLabel kOptionOff = {"OFF", "OFF", "OFF", "AUS", "OFF", "NO"};
constexpr LocalizedLabel kOptionNormalSpeed = {"ふつう", "NORMAL", "NORMAL", "NORMAL", "NORMALE", "NORMAL"};
constexpr LocalizedLabel kOptionFast = {"はやい", "FAST", "RAPIDE", "SCHNELL", "VELOCE", "RÁPIDO"};
constexpr LocalizedLabel kOptionStereo = {"ステレオ", "STEREO", "STÉRÉO", "STEREO", "STEREO", "ESTÉREO"};
constexpr LocalizedLabel kOptionMono = {"モノラル", "MONO", "MONO", "MONO", "MONO", "MONO"};
constexpr LocalizedLabel kOptionNormalDirection = {"正", "NORMAL", "NORMAL", "NORMAL", "NORMALE", "NORMAL"};
constexpr LocalizedLabel kOptionReverse = {"逆", "REVERSE", "INVERSÉ", "UMGEKEHRT", "INVERTITA", "ATRÁS"};
constexpr LocalizedLabel kDungeonNames[] = {
    {"地下水道", "Underground Channel", "Canal souterrain", "Unterirdischer Kanal", "Canale Sotterraneo", "Canal Subterráneo"},
    {"七色蝶の森", "Rainbow Butterfly Wood", "Bois du Papillon arc-en-ciel", "Regenbogen-Schmetterling-Wald", "Bosco Farfalla Arcobaleno", "Bosque Mariposa Arco Iris"},
    {"ステラ渓谷", "Starlight Canyon", "Cañon astral", "Sternenlicht-Canyon", "Canyon Stellare", "Cañón Starlight"},
    {"潮騒の洞窟", "Ocean's Roar Cave", "Caverne grondante", "Höhle des Meeresdonners", "Caverna Ruggente", "Cueva Boca de Mar"},
    {"ガンドール火山", "Mount Gundor", "Mont Gundor", "Gundorberg", "Monte Gundor", "Monte Gundor"},
    {"月花宮殿", "Moon Flower Palace", "Palais de fleur-lune", "Mondblumen-Palast", "Palazzo Fiordiluna", "Palacio Moon Flower"},
    {"ゼルマイト鉱山洞", "Zelmite Mine", "Mine de zelmite", "Zelmite-Mine", "Miniera di Zelmite", "Mina de Zelmite"},
};
constexpr LocalizedLabel kWorldMap = {"大陸マップ", "World Map", "Carte du monde", "Weltkarte", "Mappa del Mondo", "Mapa del mundo"};
constexpr LocalizedLabel kMapLabels[] = {
    {"フロア情報", "Floor Info", "Infos niveau", "Ebenen-Info", "Info Piano", "Info Mazmorra"},
    {"ENTER", "ENTER", "Entrée", "Betreten", "ENTRATA", "ENTRAR"},
    {"EXIT", "EXIT", "Sortie", "Beenden", "USCITA", "SALIR"},
    {"BOSS", "BOSS", "Boss", "Boss", "BOSS", "JEFE"},
    {"NEXT", "NEXT", "Suivant", "Weiter", "SUCCESSIVO", "PRÓXIMO"},
    {"封", "Seal", "Scellé", "Siegel", "Sigillo", "Sello"},
};

constexpr LetteringStyle kShopStyle = {
    .typeface = dc2::font::Typeface::Board, .rim = 0.45f, .shadow_x = 0.5f, .shadow_y = 0.75f,
    .shadow_floor = 0.72f, .fill = 240.0f, .dark = {19.0f, 14.0f, 11.0f},
};

constexpr LetteringStyle kShopHeadingStyle = {
    .typeface = dc2::font::Typeface::Menu, .rim = 0.45f, .shadow_x = 0.5f, .shadow_y = 0.75f,
    .shadow_floor = 0.72f, .fill = 240.0f, .dark = {19.0f, 14.0f, 11.0f},
};

constexpr LetteringStyle kGaugeStyle = {
    .typeface = dc2::font::Typeface::Board, .rim = 0.65f, .shadow_x = 0.4f, .shadow_y = 0.6f,
    .shadow_floor = 0.85f, .fill = 248.0f, .dark = {34.0f, 64.0f, 97.0f},
};

const LetteringStyle &ValueLetteringStyle(MenuValueStyle style) {
    switch (style) {
        case MenuValueStyle::Gauge:
            return kGaugeStyle;
        case MenuValueStyle::Price:
        case MenuValueStyle::ItemCount:
            return kShopStyle;
        default:
            return kItemCountStyle;
    }
}

struct LetteredPlate {
    mgRect<int> cell;
    mgRect<int> lettering;
    int clean_texel_x;
    std::string_view text;
    float em;
    float baseline;
};

// The plate art is flat behind these words. A clean column in the same plate preserves its vertical shading.
const LetteredPlate kShopPlates[] = {
    {{0, 0, 218, 53}, {37, 14, 112, 16}, 153, "Buyable Items", 15.5f, 12.5f},
    {{294, 128, 218, 53}, {358, 142, 74, 16}, 436, "Available", 15.5f, 12.5f},
    {{110, 148, 60, 26}, {121, 153, 39, 17}, 161, "Quit", 18.0f, 13.5f},
};

const mgRect<int> kInventoryBadge(0, 148, 64, 48);

bool DrawCentered(mgCDrawPrim &prim, mgRect<float> put, std::string_view text, float baseline,
                  float em, float width, float height, const LetteringStyle &style) {
    if (text.empty() || put.right <= 0 || put.bottom <= 0) {
        return false;
    }
    const float advance = em * LetteringAdvance(style.typeface, text);
    const float scale_x = put.right / width;
    const float scale_y = put.bottom / height;
    const float fit_x = advance > 0 ? std::min(1.0f, (width - 1.0f) / advance) : 1.0f;
    return DrawLettering(prim, style, text, put.left + put.right * 0.5f, put.top + baseline * scale_y,
                         em * fit_x, em, scale_x, scale_y, LetteringAlign::InkCentre);
}

mgRect<float> AtlasSection(mgRect<float> put, mgRect<int> cell, mgRect<int> area) {
    const float scale_x = put.right / cell.right;
    const float scale_y = put.bottom / cell.bottom;
    return {put.left + (area.left - cell.left) * scale_x, put.top + (area.top - cell.top) * scale_y,
            area.right * scale_x, area.bottom * scale_y};
}

void DrawAtlasSection(mgCDrawPrim &prim, mgRect<float> put, mgRect<int> cell, mgRect<int> area, mgRect<int> source) {
    const auto dest = AtlasSection(put, cell, area);
    PrimQuad_f_(&prim, {dest.left, dest.top, dest.right, dest.bottom},
                {source.left, source.top, source.right, source.bottom});
}

bool DrawInventoryBadge(mgCDrawPrim &prim, mgRect<float> put, mgRect<int> uv, std::string_view label = "Inventory") {
    if (!HasLetteringGlyphs(kShopHeadingStyle.typeface, label)) {
        return false;
    }

    const mgRect<int> top(0, 148, uv.right, 10);
    const mgRect<int> bottom(0, 173, uv.right, 23);
    DrawAtlasSection(prim, put, uv, top, top);
    DrawAtlasSection(prim, put, uv, bottom, bottom);

    // The English word overlaps the rim. Use the unlettered outline extents from the shorter Japanese label
    // and reuse the English sprite's neighboring edge colors in just the obscured rows.
    struct BadgeBand {
        int y, height, left, right;
    };
    constexpr BadgeBand bands[] = {
        {158, 2, 4, 55}, {160, 2, 3, 56}, {162, 4, 2, 57},
        {166, 4, 2, 57}, {170, 2, 3, 56}, {172, 1, 4, 55},
    };
    constexpr int edge = 9;
    for (const auto &band : bands) {
        const mgRect<int> left(band.left, band.y, edge, band.height);
        const mgRect<int> right(band.right - edge, band.y, edge, band.height);
        const mgRect<int> middle(left.left + edge, band.y, right.left - left.left - edge, band.height);
        const bool upper = band.y < 166;
        const int sample_y = upper ? 157 : 173;
        DrawAtlasSection(prim, put, uv, left, {upper ? 5 : 4, sample_y, edge, 1});
        DrawAtlasSection(prim, put, uv, middle, {30, sample_y, 1, 1});
        DrawAtlasSection(prim, put, uv, right, {upper ? 45 : 46, sample_y, edge, 1});
    }

    const mgRect<int> ink(1, 157, 57, 17);
    DrawCentered(prim, AtlasSection(put, uv, ink), label, 13.0f, 13.0f, ink.right, ink.bottom, kShopHeadingStyle);
    return true;
}

bool DrawLetteredPlate(mgCDrawPrim &prim, mgRect<float> put, const LetteredPlate &plate, int fill_row = -1,
                      const LetteringStyle &style = kShopHeadingStyle) {
    if (!HasLetteringGlyphs(style.typeface, plate.text)) {
        return false;
    }
    const auto &uv = plate.cell;

    const auto &ink = plate.lettering;
    const int right = uv.left + uv.right;
    const int bottom = uv.top + uv.bottom;
    const int ink_right = ink.left + ink.right;
    const int ink_bottom = ink.top + ink.bottom;

    // Draw disjoint slices so the original plate alpha is applied exactly once.
    for (const auto &rect : {mgRect<int>(uv.left, uv.top, uv.right, ink.top - uv.top),
                             mgRect<int>(uv.left, ink_bottom, uv.right, bottom - ink_bottom),
                             mgRect<int>(uv.left, ink.top, ink.left - uv.left, ink.bottom),
                             mgRect<int>(ink_right, ink.top, right - ink_right, ink.bottom)}) {
        DrawAtlasSection(prim, put, uv, rect, rect);
    }
    const mgRect<int> fill(plate.clean_texel_x, fill_row >= 0 ? uv.top + fill_row : ink.top, 1, fill_row >= 0 ? 1 : ink.bottom);
    DrawAtlasSection(prim, put, uv, ink, fill);
    DrawCentered(prim, AtlasSection(put, uv, ink), plate.text, plate.baseline, plate.em, ink.right, ink.bottom,
                 style);
    return true;
}

bool DrawLocalizedShopPlate(mgCDrawPrim &prim, mgRect<float> put, int index) {
    auto plate = kShopPlates[index];
    if (LanguageCode == LANG_ENGLISH) {
        return DrawLetteredPlate(prim, put, plate);
    }
    if (index == 2) {
        if (LanguageCode == LANG_JAPANESE) {
            plate.cell.left = 106;
        }
        plate.text = kShopQuit[LanguageCode];
        plate.lettering.Set(plate.cell.left + 2, plate.cell.top + 4, 56, 19);
        plate.clean_texel_x = plate.cell.left + 30;
        return DrawLetteredPlate(prim, put, plate, 23);
    }
    plate.text = index == 0 ? kShopBuyable[LanguageCode] : kShopAvailable[LanguageCode];
    plate.lettering.Set(plate.cell.left + 30, plate.cell.top + 13, 155, 19);
    plate.clean_texel_x = plate.cell.left + 195;
    return DrawLetteredPlate(prim, put, plate);
}

bool DrawOptionChoice(mgCDrawPrim &prim, mgRect<float> put, mgRect<int> art, std::string_view part) {
    if (part.size() != 8 || !part.starts_with("INDEX") || part[5] < '0' || part[5] > '1' ||
        part[6] < '0' || part[6] > '9' || part[7] < '0' || part[7] > '2' || art.right < 12 || art.bottom < 12) {
        return false;
    }
    const int row = (part[5] - '0') * 10 + part[6] - '0';
    const int choice = part[7] - '0';
    std::string_view label;
    if (row == 5) {
        constexpr std::string_view modes[] = {"1", "2", "3"};
        label = modes[choice];
    } else if (row == 2 || row == 4) {
        label = (choice == 0 ? kOptionNormalSpeed : kOptionFast)[LanguageCode];
    } else if (row == 3) {
        label = (choice == 0 ? kOptionStereo : kOptionMono)[LanguageCode];
    } else if (row == 14 || row == 15) {
        label = (choice == 0 ? kOptionNormalDirection : kOptionReverse)[LanguageCode];
    } else {
        label = ((choice == 0) != (row == 11) ? kOptionOn : kOptionOff)[LanguageCode];
    }
    const mgRect<int> ink(art.left + 3, art.top + 3, art.right - 6, art.bottom - 6);
    return DrawLetteredPlate(prim, put, {art, ink, art.left + art.right / 2, label, 18.0f, 15.0f}, art.bottom - 4);
}

bool DrawDigit(mgCDrawPrim &prim, mgRect<int> put, int digit, const LetteringStyle &style) {
    const char text = static_cast<char>('0' + digit);
    const float height = static_cast<float>(put.bottom);
    return DrawCentered(prim, mgRect<float>(put.left, put.top, put.right, put.bottom), {&text, 1}, height * 0.80f,
                        height * 0.94f, put.right, height, style);
}

// Draws `word` in its lettering into the cell the prim was about to draw into `put`, a cell of `cell_w` by
// `cell_h` texels; false where it cannot.
bool Draw(mgCDrawPrim &prim, mgRect<float> put, int cell_w, int cell_h, const MenuLabelWord &word, MenuLettering lettering) {
    if (cell_w <= 0 || cell_h <= 0) {
        return false;
    }
    // Logical pixels a texel: retail stretches the cell over put.
    const float             texel_x = put.right / static_cast<float>(cell_w);
    const float             texel_y = put.bottom / static_cast<float>(cell_h);
    const MenuLabelGeometry geometry = MenuLabelGeometryOf(lettering);
    return DrawLettering(prim, kStyles[static_cast<int>(lettering)], word.text, put.left + (geometry.start + word.dx) * texel_x,
                         put.top + (geometry.baseline + word.dy) * texel_y, geometry.em, geometry.em, texel_x, texel_y);
}

} // namespace

// From scripts/font/menu_font.json's and board_font.json's "global", which fit_menu_font.py measured; the em is
// the font's units per em over 64.
MenuLabelGeometry MenuLabelGeometryOf(MenuLettering lettering) {
    return lettering == MenuLettering::Words ? MenuLabelGeometry{.em = 18.0625f, .start = 0.812f, .baseline = 17.649f}
                                             : MenuLabelGeometry{.em = 17.90625f, .start = 1.125f, .baseline = 16.5f};
}

std::span<const MenuLabelWord> MenuLabelWords(MenuLettering lettering) {
    if (lettering == MenuLettering::Words) {
        return kWords;
    }
    return kBoard;
}

bool DrawPauseMenuLabel(mgCDrawPrim &prim, std::string_view text, float x, float baseline, float max_width) {
    const auto &style = kStyles[static_cast<int>(MenuLettering::Words)];
    const float em = MenuLabelGeometryOf(MenuLettering::Words).em;
    const float width = em * LetteringAdvance(style.typeface, text);
    const float scale_x = width > 0 ? std::min(1.0f, max_width / width) : 1.0f;
    return DrawLettering(prim, style, text, x, baseline, em, em, scale_x, 1.0f);
}

bool DrawMenuCurrency(mgCDrawPrim &prim, mgRect<float> area, std::string_view text) {
    if (!UsesNamedMenuText()) {
        return false;
    }
    if (text == "Gilda") {
        text = kCurrencyGilda[LanguageCode];
    } else if (text == "EXP") {
        text = kCurrencyExp[LanguageCode];
    } else if (text == "Medals") {
        text = kCurrencyMedals[LanguageCode];
    } else if (text == "each") {
        text = kCurrencyEach[LanguageCode];
    }
    if (!HasLetteringGlyphs(kShopStyle.typeface, text)) {
        return false;
    }
    return DrawCentered(prim, area, text, area.bottom * 0.8125f, area.bottom, area.right, area.bottom, kShopStyle);
}

bool DrawCraftingLabel(mgCDrawPrim &prim, mgRect<float> area, CraftingLabel label) {
    if (!UsesNamedMenuText()) {
        return false;
    }
    const auto text = kCraftingLabels[static_cast<int>(label)][LanguageCode];
    if (label == CraftingLabel::RequiredItem) {
        return DrawLetteredPlate(prim, area, {{48, 0, 80, 20}, {50, 3, 76, 14}, 126, text, 14.0f, 11.0f});
    }
    const int y = label == CraftingLabel::Yes ? 20 : 46;
    return DrawLetteredPlate(prim, area, {{68, y, 60, 26}, {73, y + 4, 50, 18}, 72, text, 18.0f, 14.0f});
}

bool DrawQuantityMark(mgCDrawPrim &prim, mgRect<float> area, bool shortage) {
    if (!ConfigGet().font_sharp) {
        return false;
    }
    const auto text = shortage ? std::string_view("-") : std::string_view("×");
    return DrawCentered(prim, area, text, area.bottom * 0.80f, area.bottom * 0.94f,
                        area.right, area.bottom, kItemCountStyle);
}

bool DrawMapTitle(mgCDrawPrim &prim, mgRect<float> area, int dungeon) {
    if (!UsesNamedMenuText() || dungeon < 0 || dungeon >= static_cast<int>(std::size(kDungeonNames))) {
        return false;
    }
    // The seven plates have different borders. Sample a clean interior pixel from each original plate.
    struct MapPlateInterior {
        int x, y, width, height, sample_x, sample_y;
    };
    constexpr MapPlateInterior interiors[] = {
        {45, 34, 181, 30, 69, 41}, {39, 31, 187, 34, 145, 40}, {44, 32, 168, 33, 84, 37},
        {43, 34, 170, 30, 117, 40}, {45, 33, 169, 32, 119, 55}, {44, 32, 172, 32, 63, 42},
        {44, 34, 168, 30, 53, 66},
    };
    const auto &ink = interiors[dungeon];
    return DrawLetteredPlate(prim, area, {{0, 0, 256, 96}, {ink.x, ink.y, ink.width, ink.height}, ink.sample_x,
                                       kDungeonNames[dungeon][LanguageCode], 24.0f, 24.0f}, ink.sample_y, kShopStyle);
}

bool DrawWorldMapTitle(mgCDrawPrim &prim, mgRect<float> area) {
    return UsesNamedMenuText() && DrawLetteredPlate(prim, area, {{0, 0, 256, 96}, {56, 35, 144, 27}, 58,
                                                             kWorldMap[LanguageCode], 21.0f, 22.0f}, 52);
}

bool DrawMapLabel(mgCDrawPrim &prim, mgRect<float> area, mgRect<int> art, MapLabel label) {
    if (!UsesNamedMenuText()) {
        return false;
    }
    const auto word = kMapLabels[static_cast<int>(label)][LanguageCode];
    if (label == MapLabel::FloorInfo) {
        return DrawCentered(prim, area, word, 14.0f, 18.0f, art.right, art.bottom, kShopHeadingStyle);
    }
    if (label == MapLabel::Seal) {
        const mgRect<int> ink(art.left + 2, art.top + 3, art.right - 4, art.bottom - 6);
        return DrawLetteredPlate(prim, area, {art, ink, art.left + 2, word, 16.0f, 14.0f}, art.bottom - 3);
    }
    constexpr LetteringStyle dark_label = {.typeface = dc2::font::Typeface::Message, .rim = 0.25f,
                                          .fill = 24.0f, .dark = {24.0f, 24.0f, 24.0f}};
    const bool next = label == MapLabel::Next;
    const mgRect<int> ink(art.left + 6, art.top + 4, art.right - 12, next ? 15 : 14);
    return DrawLetteredPlate(prim, area, {.cell = art, .lettering = ink, .clean_texel_x = art.left + 7, .text = word,
                                         .em = 15.0f, .baseline = next ? 13.0f : 12.0f},
                             next ? 12 : 10, dark_label);
}

void SetMenuValue(CMenuPosDataForm &form, char *field, int value, MenuValueStyle style) {
    if (auto *part = form.GetPartInfo(field); part != nullptr &&
        (part->dtype == MENUFORMPARTS_DTYPE_NUMBER1 || part->dtype == MENUFORMPARTS_DTYPE_NUMBER2)) {
        part->etc_info[1] = value;
        // The fourth number parameter is reserved for the port's semantic lettering style.
        part->etc_info[3] = static_cast<int>(style);
    } else {
        form.SetNumber(field, value);
    }
}

bool DrawMenuValue(mgCDrawPrim &prim, int value, int x, int y, MenuValueStyle style, MenuTextAlign align) {
    return DrawMenuValue(prim, value, x, y, style, align, 11, style == MenuValueStyle::ItemCount ? 20 : 23, 0, 0);
}

bool DrawMenuValue(mgCDrawPrim &prim, int value, int x, int y, MenuValueStyle style, MenuTextAlign align,
                   int width, int height, int spacing, int vertical_spacing) {
    const auto &lettering = ValueLetteringStyle(style);
    if (!ConfigGet().font_sharp || !dc2::font::FaceOf(lettering.typeface)) {
        return false;
    }
    char buffer[16];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc{}) {
        return false;
    }
    const int length = static_cast<int>(result.ptr - buffer);
    const int step = width + spacing;
    // Keep the original tabular spacing and anchor so the text stays aligned with currency and count badges.
    if (align == MenuTextAlign::Centre) {
        x = static_cast<int>(x + 0.5f * step * (length - 1));
    } else if (align == MenuTextAlign::Left) {
        x += (length - 1) * step;
    }
    for (int i = length - 1; i >= 0; --i) {
        x -= step;
        if (!DrawCentered(prim, mgRect<float>(x, y, width, height), {buffer + i, 1},
                          height * 0.80f, height * 0.94f, width, height, lettering)) {
            return false;
        }
        y -= vertical_spacing;
    }
    return true;
}

bool DrawGaugeGlyph(mgCDrawPrim &prim, mgRect<float> put, char glyph) {
    return ConfigGet().font_sharp && DrawCentered(prim, put, {&glyph, 1}, put.bottom * 0.80f,
                                                  put.bottom * 0.94f, put.right, put.bottom, kGaugeStyle);
}

bool DrawMenuDigit(mgCDrawPrim &prim, mgRect<int> put, int digit) {
    return DrawMenuDigit(prim, put, digit, MenuValueStyle::Default);
}

bool DrawMenuDigit(mgCDrawPrim &prim, mgRect<int> put, int digit, MenuValueStyle style) {
    const auto &lettering = ValueLetteringStyle(style);
    return ConfigGet().font_sharp && digit >= 0 && digit <= 9 && DrawDigit(prim, put, digit, lettering);
}

bool UsesSharpClockText() {
    return UsesNamedMenuText() && dc2::font::FaceOf(dc2::font::Typeface::Board) != nullptr;
}

bool DrawClockDigit(mgCDrawPrim &prim, mgRect<int> put, int digit) {
    if (!UsesSharpClockText() || digit < 0 || digit > 9) {
        return false;
    }
    constexpr int first_digit = 5;
    return Draw(prim, mgRect<float>(put.left, put.top, put.right, put.bottom), put.right, put.bottom,
                kBoard[first_digit + digit], MenuLettering::Board);
}

static bool DrawPauseFormWord(mgCDrawPrim &prim, mgRect<float> put, mgRect<int> art, int index) {
    auto word = kWords[index];
    word.text = kPauseText[index][LanguageCode];
    if (art.right <= 0 || art.bottom <= 0 || !HasLetteringGlyphs(dc2::font::Typeface::Menu, word.text)) {
        return false;
    }
    if (LanguageCode == LANG_ENGLISH) {
        return Draw(prim, put, art.right, art.bottom, word, MenuLettering::Words);
    }
    const auto &style = kStyles[static_cast<int>(MenuLettering::Words)];
    const auto geometry = MenuLabelGeometryOf(MenuLettering::Words);
    const float scale_x = put.right / art.right;
    const float scale_y = put.bottom / art.bottom;
    const float advance = geometry.em * LetteringAdvance(style.typeface, word.text);
    const float fit = advance > 0 ? std::min(1.0f, (art.right - 1.0f) / advance) : 1.0f;
    return DrawLettering(prim, style, word.text, put.left + scale_x, put.top + geometry.baseline * scale_y,
                         geometry.em * fit, geometry.em, scale_x, scale_y);
}

bool DrawMenuFormLabel(mgCDrawPrim &prim, mgRect<float> put, mgRect<int> art, const char *form_name, const char *part_name) {
    if (form_name == nullptr || part_name == nullptr || !ConfigGet().font_sharp) {
        return false;
    }
    if (DrawInventoryFormLabel(prim, put, form_name, part_name) || DrawCharacterFormLabel(prim, put, form_name, part_name) ||
        DrawInventionFormLabel(prim, put, form_name, part_name) || DrawGeoramaFormLabel(prim, put, form_name, part_name)) {
        return true;
    }
    if (!UsesNamedMenuText()) {
        return false;
    }
    const std::string_view form(form_name), part(part_name);
    if (form == "Op_Switch") {
        return DrawOptionChoice(prim, put, art, part);
    }
    if (form == "sp_op" && part == "op_ic") {
        return DrawPauseFormWord(prim, put, art, 4);
    }
    if (form == "moneybrd" && part == "gilda") {
        return DrawMenuCurrency(prim, put, "Gilda");
    }
    if (form == "\x94\x84\x94\x83\x83\x7b\x81\x5b\x83\x68") { // Purchase dialog
        if (part == "\x83\x4d\x83\x8b\x83\x5f\x82\x50" || part == "\x83\x4d\x83\x8b\x83\x5f\x82\x51") {
            return DrawMenuCurrency(prim, put, "Gilda");
        }
        if (part == "EXP1" || part == "EXP2") {
            return DrawMenuCurrency(prim, put, "EXP");
        }
        if (part == "\x96\x87\x31" || part == "\x96\x87\x32") {
            return DrawMenuCurrency(prim, put, "Medals");
        }
        if (part == "each") {
            return DrawMenuCurrency(prim, put, "each");
        }
        if (part == "NO") {
            return DrawLocalizedShopPlate(prim, put, 2);
        }
    } else if (form == "timeboard") {
        const auto cell_name = part == ";" ? std::string_view("::") : part;
        for (const auto &word : kBoard) {
            if (word.cell != kFigures && cell_name == word.cell) {
                auto localized = word;
                if (word.text == "Day") {
                    localized.text = kClockDay[LanguageCode];
                } else if (word.text == "Future") {
                    localized.text = kClockFuture[LanguageCode];
                }
                return HasLetteringGlyphs(dc2::font::Typeface::Board, localized.text) &&
                       Draw(prim, put, art.right, art.bottom, localized, MenuLettering::Board);
            }
        }
    } else if (part == "mi0" || part == "mi1") {
        constexpr std::string_view pause_forms[] = {"mi0", "mi2", "mi3", "mi4", "mi5", "mi6"};
        const auto match = std::ranges::find(pause_forms, form == "mi9" ? std::string_view("mi4") : form);
        if (match != std::end(pause_forms)) {
            const auto index = part == "mi1" ? 6 : match - std::begin(pause_forms);
            return DrawPauseFormWord(prim, put, art, static_cast<int>(index));
        }
    } else if (form == "\x95\x69\x95\xa8\x83\x7b\x81\x5b\x83\x68") { // Goods board
        if (part == "\x8f\x8a\x8e\x9d\x90\x94") {
            auto cell = kInventoryBadge;
            if (LanguageCode == LANG_JAPANESE) {
                cell.right = 57;
            }
            return DrawInventoryBadge(prim, put, cell, kShopInventory[LanguageCode]);
        }
        if (part == "SP" || part == "\x8f\xe3") {
            return DrawLocalizedShopPlate(prim, put, part == "SP" ? 1 : 0);
        }
    }
    return false;
}

bool MenuLetteringHasClockShadow(const char *form_name, const char *part_name) {
    if (!UsesSharpClockText() || form_name == nullptr || part_name == nullptr || std::string_view(form_name) != "timeboard") {
        return false;
    }
    const std::string_view part(part_name);
    return part == "AM" || part == "PM" || part == ";" ||
           (part == "\x93\xfa\x96\xda" && HasLetteringGlyphs(dc2::font::Typeface::Board, kClockDay[LanguageCode])) ||
           (part == "\x96\xa2\x97\x88" && HasLetteringGlyphs(dc2::font::Typeface::Board, kClockFuture[LanguageCode]));
}

} // namespace dc2::text
