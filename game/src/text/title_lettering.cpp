#include "text/title_lettering.hpp"

#include <algorithm>

#include "font.hpp"
#include "mainloop.hpp"
#include "mg_drawprim.hpp"
#include "platform/config.hpp"
#include "text/lettering.hpp"

namespace dc2::text {
namespace {

// Every plate is 208 by 52 texels inside a 210 by 54 cell, and every plate of one atlas has the same frame; only
// the lettering differs. The blank is cut from the plate whose lettering is shortest in every language (Extras on
// the title atlas, Italiano on the language atlas): its ends left of column 64 and from column 140, and its rows
// above 12 and from 36, hold no lettering in any of them, and its middle is a flat fill, so column 60 drawn across
// stands in for it. Outside the lettering the blank matches every painted plate of all five languages to within
// 0.0003 of full scale per channel. It is cut as the whole cell, the empty texel round the plate with it, so the
// plate's edge texels (the knob at its foot on the right) are inside the sprite as retail draws them, and a
// filtered draw does not soften them against the next cell.
constexpr int kCellW = 210, kCellH = 54;
constexpr int kLeft = 65, kRight = 69, kTop = 13, kBottom = 17, kFillColumn = 61;

constexpr TitleLabel kLanguage[] = {
    {.x = 0, .y = 0,   .w = 210, .h = 54, .plate_dy = 1, .text = {"English"} },
    {.x = 0, .y = 54,  .w = 210, .h = 54, .plate_dy = 1, .text = {"Français"}},
    {.x = 0, .y = 108, .w = 210, .h = 54, .plate_dy = 1, .text = {"Deutsch"} },
    {.x = 0, .y = 162, .w = 210, .h = 54, .plate_dy = 1, .text = {"Italiano"}},
    {.x = 0, .y = 216, .w = 210, .h = 54, .plate_dy = 1, .text = {"Español"} },
};

// The title atlas's buttons in English, French, German, Italian and Spanish, as title1..5.img paint them. The
// Options cell starts a texel into its plate (and takes a row of the Extras plate's rim below it); the plate is
// drawn where it is.
constexpr TitleLabel kMenu[] = {
    {.x = 302, .y = 40,  .w = 210, .h = 54, .plate_dy = 1,  .text = {"New Game", "Nouvelle partie", "Neues Spiel", "Nuova Partita", "Nueva partida"}                                   },
    {.x = 302, .y = 94,  .w = 210, .h = 54, .plate_dy = 1,  .text = {"Continue", "Continuer", "Fortsetzen", "Continua", "Continuar"}                                                   },
    {.x = 302, .y = 148, .w = 210, .h = 54, .plate_dy = 1,  .text = {"Install", "Installer", "Installieren", "Installa", "Instalar"}                                                   },
    {.x = 302, .y = 204, .w = 210, .h = 54, .plate_dy = -1, .text = {"Options", "Options", "Optionen", "Opzioni", "Opciones"}                                                          },
    {.x = 302, .y = 256, .w = 210, .h = 54, .plate_dy = 1,  .text = {"Extras", "Bonus", "Extras", "Extra", "Extras"}                                                                   },
    {.x = 92,  .y = 202, .w = 210, .h = 54, .plate_dy = 1,  .text = {"Free Race", "Compétition libre", "Freies Rennen", "Gara Aperta", "Carrera extra"}                                },
    {.x = 92,  .y = 256, .w = 210, .h = 54, .plate_dy = 1,  .text = {"Spheda Practice Area", "Terrain de spheda", "Spheda-Training", "Area Allenamento Spheda", "Entrenamiento Esfeda"}},
};

constexpr std::string_view kJapaneseButtons[] = {
    "最初から", "つづきから", "インストール", "オプション", "おまけ", "フリーギョレース", "スフィーダ練習場",
};
// The extracted title6 atlas is Korean, despite the legacy enum's LANG_CHINESE name.
constexpr std::string_view kKoreanButtons[] = {
    "처음부터", "이어서", "인스톨", "옵션", "보너스", "피시 레이스(프리)", "스피다 연습장",
};

// TitleModeDraw's start_button_tbl: each language's Push START is a 196-texel strip ending at row 40.
constexpr TitleLabel kPushStart[] = {
    {.x = 0, .y = 22, .w = 196, .h = 18, .plate_dy = 0, .text = {"Push START button"}                                                                },
    {.x = 0, .y = 18, .w = 196, .h = 22, .plate_dy = 0, .text = {"", "Appuie sur la touche START", "START-Taste drücken", "", "Pulsa el botón START"}},
    {.x = 0, .y = 20, .w = 196, .h = 20, .plate_dy = 0, .text = {"", "", "", "Premi il tasto START"}                                                 },
};

// The lettering is ChronicleTwoTitle, ChronicleTwoMessage fitted to the English title atlas's buttons
// (scripts/font/title_font.json), lit grey (217, 85% white, by eye). The buttons' has a fine near-black (13, 95%
// black) stroke half a texel wide, about a pixel at 1080p, and that shape's shadow cast a texel and a half right
// and three quarters down, as the painting's dark lies mostly right of and below its strokes, shading off to 65% as
// it leaves them. The Push START line's is outlined a texel wide with the outline cast a texel right and down as
// well.
constexpr LetteringStyle kButton = {
    .typeface = dc2::font::Typeface::Title, .rim = 0.5f, .shadow_x = 1.5f, .shadow_y = 0.75f, .shadow_floor = 0.65f, .fill = 217.0f, .dark = {13.0f, 13.0f, 13.0f}
};
constexpr LetteringStyle kPrompt = {
    .typeface = dc2::font::Typeface::Title, .rim = 1.0f, .shadow_x = 1.0f, .shadow_y = 1.0f, .shadow_floor = 1.0f, .fill = 217.0f, .dark = {13.0f, 13.0f, 13.0f}
};
constexpr LetteringStyle kNotice = {
    .typeface = dc2::font::Typeface::Message, .rim = 0.65f, .shadow_x = 0.5f, .shadow_y = 0.75f,
    .shadow_floor = 0.85f, .fill = 232.0f, .dark = {13.0f, 13.0f, 13.0f},
};

// Exact strings from the localized title plates in the extracted game assets.
constexpr std::string_view kTrademark[] = {
    "Dark Chronicle is a registered trademark of Sony Computer Entertainment Inc.",
    "Dark Chronicle est une marque d\xc3\xa9pos\xc3\xa9" "e de Sony Computer Europe",
    "Dark Chronicle ist ein eingetragenes Warenzeichen von Sony Computer Entertainment Inc.",
    "Dark Chronicle \xc3\xa8 un marchio registrato Sony Computer Entertainment Europe",
    "Dark Chronicle es una marca comercial registrada de Sony Computer Entertainment Inc.",
};
constexpr std::string_view kPresents[] = {"PRESENTS", "PR\xc3\x89SENTE", "PR\xc3\x84SENTIERT", "PRESENTA", "PRESENTA"};

bool DrawNoticeLine(mgCDrawPrim &prim, std::string_view text, float x, float y, float width, float height) {
    const float advance = LetteringAdvance(kNotice.typeface, text);
    return advance > 0.0f && DrawLettering(prim, kNotice, text, x, y, width / advance, height, 1.0f, 1.0f,
                                           LetteringAlign::InkCentre);
}

// Measured on the painted plates: the lettering's ink is centred half a texel left of the plate's middle, on the
// fitted baseline lowered by a pixel at 1080p (0.444 of a texel) by eye, at the fitted em (the font's units over 64; its narrowness is in the font). The language atlas
// paints its names an eighth wider. A label too long for the plate's flat middle is narrowed to fit, as the
// painting narrows it.
constexpr float kEm = 1971.0f / 64.0f, kBaseline = 33.688f + 0.444f, kLanguageWiden = 25.0f / 22.2f, kWidest = 166.0f;
// Push START: a 13-texel cap, as wide as ChronicleTwoMessage's at an em of 20 across, centred where the painted
// lines are, on row 37 of the atlas.
constexpr float kPromptEmY = 23.4f, kPromptEmX = 27.9f, kPromptWidest = 190.0f, kPromptCentre = 98.0f;
constexpr int   kPromptBaseline = 37;

float Fitted(std::string_view text, float em_x, float widest) {
    const float advance = LetteringAdvance(dc2::font::Typeface::Title, text);
    return advance * em_x > widest ? widest / advance : em_x;
}

// The blank plate's cell at (x, y), from the cell at (cell_x, cell_y) in the prim's texture.
void DrawPlate(mgCDrawPrim &prim, float x, float y, int cell_x, int cell_y, float w = kCellW, float h = kCellH) {
    for (const TitlePlatePiece &piece : TitlePlatePieces(cell_x, cell_y, w, h)) {
        prim.TextureCrd(static_cast<int>(piece.src_x), static_cast<int>(piece.src_y));
        prim.Vertex(x + piece.dst_x, y + piece.dst_y, 0.0f);
        prim.TextureCrd(static_cast<int>(piece.src_x + piece.src_w), static_cast<int>(piece.src_y + piece.src_h));
        prim.Vertex(x + piece.dst_x + piece.dst_w, y + piece.dst_y + piece.dst_h, 0.0f);
    }
}

bool DrawButton(mgCDrawPrim &prim, float x, float y, const TitleLabel &label, std::string_view text, int blank_x,
                int blank_y, float em_x) {
    if (!prim.prim.TME || prim.texture.tex0_bits == 0 || text.empty() || !dc2::font::FaceOf(dc2::font::Typeface::Title)) {
        return false;
    }
    // The plate's cell: a texel round the plate, where the plate lies.
    const float cell_y = y + static_cast<float>(label.plate_dy - 1);
    DrawPlate(prim, x, cell_y, blank_x, blank_y);
    DrawLettering(prim, kButton, text, x + kCellW / 2.0f - 0.5f, cell_y + 1.0f + kBaseline,
                  Fitted(text, em_x, kWidest), kEm, 1.0f, 1.0f, LetteringAlign::InkCentre);
    return true;
}

} // namespace

std::array<TitlePlatePiece, 9> TitlePlatePieces(int cell_x, int cell_y, float w, float h) {
    const float left = std::min<float>(kLeft, w * kLeft / (kLeft + kRight));
    const float right = std::min<float>(kRight, w - left);
    const float top = std::min<float>(kTop, h * kTop / (kTop + kBottom));
    const float bottom = std::min<float>(kBottom, h - top);
    const float middle_w = w - left - right;
    const float middle_h = h - top - bottom;
    const auto  x = static_cast<float>(cell_x);
    const auto  y = static_cast<float>(cell_y);
    const float edge_w = kCellW - kLeft - kRight;
    const float edge_h = kCellH - kTop - kBottom;
    const float right_x = kCellW - kRight;
    const float bottom_y = kCellH - kBottom;
    return {
        {
         {.src_x = x, .src_y = y, .src_w = kLeft, .src_h = kTop, .dst_x = 0, .dst_y = 0, .dst_w = left, .dst_h = top},
         {.src_x = x + kLeft, .src_y = y, .src_w = edge_w, .src_h = kTop, .dst_x = left, .dst_y = 0, .dst_w = middle_w, .dst_h = top},
         {.src_x = x + right_x, .src_y = y, .src_w = kRight, .src_h = kTop, .dst_x = w - right, .dst_y = 0, .dst_w = right, .dst_h = top},
         {.src_x = x, .src_y = y + kTop, .src_w = kLeft, .src_h = edge_h, .dst_x = 0, .dst_y = top, .dst_w = left, .dst_h = middle_h},
         {.src_x = x + kFillColumn, .src_y = y + kTop, .src_w = 1, .src_h = edge_h, .dst_x = left, .dst_y = top, .dst_w = middle_w, .dst_h = middle_h},
         {.src_x = x + right_x, .src_y = y + kTop, .src_w = kRight, .src_h = edge_h, .dst_x = w - right, .dst_y = top, .dst_w = right, .dst_h = middle_h},
         {.src_x = x, .src_y = y + bottom_y, .src_w = kLeft, .src_h = kBottom, .dst_x = 0, .dst_y = h - bottom, .dst_w = left, .dst_h = bottom},
         {.src_x = x + kLeft, .src_y = y + bottom_y, .src_w = edge_w, .src_h = kBottom, .dst_x = left, .dst_y = h - bottom, .dst_w = middle_w, .dst_h = bottom},
         {.src_x = x + right_x, .src_y = y + bottom_y, .src_w = kRight, .src_h = kBottom, .dst_x = w - right, .dst_y = h - bottom, .dst_w = right, .dst_h = bottom},
         }
    };
}

std::span<const TitleLabel> TitleLanguageLabels() { return kLanguage; }

std::span<const TitleLabel> TitleMenuLabels() { return kMenu; }

std::span<const TitleLabel> TitlePushStartLabels() { return kPushStart; }

bool DrawTitlePlate(mgCDrawPrim &prim, float x, float y, float w, float h, std::string_view label) {
    const auto &blank = kMenu[static_cast<int>(TitleButton::Extras)];
    DrawPlate(prim, x, y, blank.x, blank.y, w, h);
    if (label.empty()) return true;
    const float scale = std::min(1.0f, h / kCellH);
    const float em = kEm * scale;
    return DrawLettering(prim, kButton, label, x + w / 2 - 0.5f, y + h / 2 + (1 + kBaseline - kCellH / 2) * scale,
                         Fitted(label, em, w - 34), em, 1.0f, 1.0f, LetteringAlign::InkCentre);
}

std::string_view TitleQuitText() {
    constexpr std::string_view quit[] = {
        "Quit to Desktop", "Quitter le jeu", "Spiel beenden", "Esci dal gioco", "Salir del juego",
    };
    const int language = LanguageCode >= LANG_ENGLISH && LanguageCode <= LANG_SPANISH ? LanguageCode - LANG_ENGLISH : 0;
    return quit[language];
}

bool DrawTitleQuitButton(mgCDrawPrim &prim, float x, float y) {
    const auto &blank = kMenu[4];
    if (DrawButton(prim, x, y, blank, TitleQuitText(), blank.x, blank.y, kEm)) {
        return true;
    }
    DrawPlate(prim, x, y, blank.x, blank.y);
    return false;
}

std::string_view TitleButtonText(TitleButton button) {
    const int index = static_cast<int>(button);
    const auto &label = kMenu[index];
    std::string_view text = label.text[0];
    if (LanguageCode == LANG_JAPANESE) {
        text = kJapaneseButtons[index];
    } else if (LanguageCode == LANG_CHINESE) {
        text = kKoreanButtons[index];
    } else if (LanguageCode >= LANG_ENGLISH && LanguageCode <= LANG_SPANISH) {
        text = label.text[LanguageCode - LANG_ENGLISH];
    }
    return text;
}

bool DrawTitleButton(mgCDrawPrim &prim, float x, float y, TitleButton button) {
    const auto &label = kMenu[static_cast<int>(button)];
    const auto &blank = kMenu[static_cast<int>(TitleButton::Extras)];
    const auto text = TitleButtonText(button);
    if (!ConfigGet().font_sharp || !HasLetteringGlyphs(kButton.typeface, text)) {
        return false;
    }
    return DrawButton(prim, x, y, label, text,
                      blank.x, blank.y + blank.plate_dy - 1, kEm);
}

bool DrawTitleLanguage(mgCDrawPrim &prim, float x, float y, int language_index) {
    if (!ConfigGet().font_sharp || language_index < 0 || language_index >= 5) {
        return false;
    }
    const auto &label = kLanguage[language_index];
    return DrawButton(prim, x, y, label, label.text[0], kLanguage[3].x, kLanguage[3].y, kEm * kLanguageWiden);
}

bool DrawTitleStartPrompt(mgCDrawPrim &prim, float x, float y) {
    if (!ConfigGet().font_sharp) {
        return false;
    }
    if (LanguageCode == LANG_JAPANESE || LanguageCode == LANG_CHINESE) {
        const auto &label = kPushStart[0];
        return DrawLettering(prim, kPrompt, label.text[0], x + kPromptCentre,
                             y + static_cast<float>(kPromptBaseline - label.y),
                             Fitted(label.text[0], kPromptEmX, kPromptWidest), kPromptEmY, 1.0f, 1.0f,
                             LetteringAlign::InkCentre);
    }
    if (LanguageCode < LANG_ENGLISH || LanguageCode > LANG_SPANISH) {
        return false;
    }
    for (const auto &label : kPushStart) {
        const auto text = label.text[LanguageCode - LANG_ENGLISH];
        if (!text.empty()) {
            return DrawLettering(prim, kPrompt, text, x + kPromptCentre, y + static_cast<float>(kPromptBaseline - label.y),
                                 Fitted(text, kPromptEmX, kPromptWidest), kPromptEmY, 1.0f, 1.0f, LetteringAlign::InkCentre);
        }
    }
    return false;
}

bool DrawTitleLegalNotice(mgCDrawPrim &prim, float x, float y) {
    if (!ConfigGet().font_sharp || !dc2::font::FaceOf(kNotice.typeface)) {
        return false;
    }
    constexpr std::string_view copyright_2002 = "\xc2\xa9 2002 Sony Computer Entertainment Inc.";
    constexpr std::string_view copyright_2003 = "\xc2\xa9 2003 Sony Computer Entertainment Inc.";
    if (LanguageCode == LANG_JAPANESE) {
        return DrawNoticeLine(prim, copyright_2002, x + 178.0f, y + 18.0f, 354.0f, 23.0f);
    }
    if (LanguageCode == LANG_CHINESE) {
        return DrawNoticeLine(prim, copyright_2003, x + 256.0f, y + 30.0f, 320.0f, 24.0f);
    }
    if (LanguageCode < LANG_ENGLISH || LanguageCode > LANG_SPANISH) {
        return false;
    }
    constexpr float trademark_widths[] = {486.0f, 442.0f, 485.0f, 476.0f, 482.0f};
    constexpr float copyright_widths[] = {324.0f, 326.0f, 372.0f, 325.0f, 325.0f};
    const int language = LanguageCode - LANG_ENGLISH;
    const bool trademark = DrawNoticeLine(prim, kTrademark[language], x + 256.0f, y + 18.0f,
                                          trademark_widths[language], 18.0f);
    return DrawNoticeLine(prim, copyright_2003, x + 256.0f, y + 38.0f, copyright_widths[language], 24.0f) && trademark;
}

bool DrawTitlePublisher(mgCDrawPrim &prim, float x, float y) {
    if (!ConfigGet().font_sharp || !dc2::font::FaceOf(kNotice.typeface)) {
        return false;
    }
    if (LanguageCode == LANG_JAPANESE || LanguageCode == LANG_CHINESE) {
        const bool japanese = LanguageCode == LANG_JAPANESE;
        const auto publisher = japanese ? "Sony Computer Entertainment Inc." : "Sony Computer Entertainment Korea";
        const bool named = DrawNoticeLine(prim, publisher, x + 256.0f, y + 22.0f, japanese ? 313.0f : 421.0f, 23.0f);
        return DrawNoticeLine(prim, "Presents", x + 256.0f, y + 52.0f, japanese ? 83.0f : 104.0f, 23.0f) && named;
    }
    if (LanguageCode < LANG_ENGLISH || LanguageCode > LANG_SPANISH) {
        return false;
    }
    const int language = LanguageCode - LANG_ENGLISH;
    constexpr float presents_widths[] = {82.0f, 82.0f, 106.0f, 82.0f, 82.0f};
    prim.Color(0x80, 0x61, 0x29, 0x80);
    const bool named = DrawNoticeLine(prim, "SONY COMPUTER ENTERTAINMENT EUROPE", x + 256.0f, y + 22.0f, 370.0f, 24.0f);
    return DrawNoticeLine(prim, kPresents[language], x + 256.0f, y + 48.0f, presents_widths[language], 24.0f) && named;
}

bool DrawTitleTrialWarning(mgCDrawPrim &prim) {
    if (!ConfigGet().font_sharp || LanguageCode != LANG_JAPANESE) {
        return false;
    }
    struct WarningLine {
        std::string_view text;
        float baseline;
        float width;
        float height;
    };
    constexpr WarningLine lines[] = {
        {"－ご注意－", 142.0f, 98.0f, 24.0f},
        {"このソフトは、現在開発中のため正常に動作しないなど、", 184.0f, 402.0f, 20.0f},
        {"予期できない不具合が発見される場合が考えられます。", 214.0f, 394.0f, 20.0f},
        {"万一、誤動作等起きた場合でも", 244.0f, 220.0f, 20.0f},
        {"ディスクのお取り替えはできませんのでご了承ください。", 274.0f, 408.0f, 20.0f},
    };
    for (const auto &line : lines) {
        if (!HasLetteringGlyphs(kNotice.typeface, line.text)) {
            return false;
        }
    }
    for (const auto &line : lines) {
        if (!DrawNoticeLine(prim, line.text, 256.0f, line.baseline, line.width, line.height)) {
            return false;
        }
    }
    return true;
}

} // namespace dc2::text
