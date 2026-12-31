#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <utility>

#include "font.hpp"
#include "object/menu/menu_panel.hpp"
#include "text/menu_label.hpp"
#include "title.hpp"
#include "mainloop.hpp"
#include "menudraw.hpp"
#include "menumain.hpp"
#include "mg_drawprim.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "options/rows.hpp"
#include "options/screen.hpp"
#include "platform/display.hpp"

namespace options {
namespace {

// The fitted view this frame's entry or page draws through. Layout and text measurement stay in
// page units; DrawScaledText and DrawScaledFill apply the view, once, as they draw.
View g_view;

// Font sizes round down, so scaled text stays inside the width it was measured against.
int FontSize(int size) { return std::max(1, static_cast<int>(size * g_view.scale)); }

void DrawScaledText(CFont &font, std::string &text, int x, int y, int size) {
    font.SetDrawSize(FontSize(size), FontSize(size + 4));
    font.SetClearance(FontSize(size), FontSize(size + 5));
    const Point at = g_view.ToUi({.x = static_cast<float>(x), .y = static_cast<float>(y)});
    font.DrawDirect(text.data(), static_cast<int>(std::lround(at.x)), static_cast<int>(std::lround(at.y)));
}

void DrawScaledFill(int x, int y, int w, int h, int alpha, int r, int g, int b) {
    const Point at = g_view.ToUi({.x = static_cast<float>(x), .y = static_cast<float>(y)});
    DrawMenuFillBox(at.x, at.y, w * g_view.scale, h * g_view.scale, alpha, r, g, b);
}

void Text(std::string text, int x, int y, int width, bool gold = false, int size = 16) {
    CFont font;
    font.SetDrawSize(size, size + 4);
    font.SetClearance(size, size + 5);
    font.SetFuchi(FUCHI_SHADOW_BLACK);
    font.SetColor(gold ? 128 : 118, gold ? 108 : 118, gold ? 64 : 118, 128);
    int w = 0;
    int h = 0;
    font.CalcDrawWH(text.data(), &w, &h);
    // Keep both custom values and lists of key bindings inside their own column.
    if (w > width) {
        while (text.size() > 3 && w > width) {
            text.pop_back();
            std::string shortened = text + "...";
            font.CalcDrawWH(shortened.data(), &w, &h);
        }
        text += "...";
    }
    DrawScaledText(font, text, x, y, size);
}

void Fill(int x, int y, int w, int h, int r, int g, int b) { DrawScaledFill(x, y, w, h, 128, r, g, b); }

void Plate(int x, int y, int width, int height, bool selected) {
    Fill(x, y, width, height, selected ? 108 : 65, selected ? 83 : 48, selected ? 38 : 28);
    Fill(x + 1, y + 1, width - 2, height - 2, selected ? 55 : 36, selected ? 42 : 27, selected ? 28 : 20);
    if (selected) {
        Fill(x + 2, y + height - 2, width - 4, 1, 124, 106, 66);
    }
}

void Plate(Box box, bool selected) { Plate(box.x, box.y, box.w, box.h, selected); }

void GameWindow(Box box) {
    const auto at = g_view.ToUi({float(box.x), float(box.y)});
    DrawMenuPanel(at.x, at.y, box.w * g_view.scale, box.h * g_view.scale, g_view.scale, 128);
}

// Full-bleed artwork uses the target bounds. Widgets keep the independently fitted page view.
void DrawPageSurface() {
    const auto mapping = gfx::GetUiMapping(gfx::kMainTarget);
    if (mapping.scale_x <= 0 || mapping.scale_y <= 0) return;
    const float x = -mapping.offset_x / mapping.scale_x;
    const float y = -mapping.offset_y / mapping.scale_y;
    const float w = mapping.pixel_width / mapping.scale_x;
    const float h = mapping.pixel_height / mapping.scale_y;
    if (!FromHome()) DrawMenuFillBox(x, y, w, h, 128, 34, 25, 19);
    if (auto *texture = mgTexManager.GetTexture("bg16", -1); !FromHome() && texture) {
        auto *prim = GetMenuPrim();
        SetSpriteEnv(prim, MENU_SPRITE_ENV_TEXTURE);
        prim->Bilinear(1);
        prim->Begin(MG_PRIM_SPRITE);
        prim->Texture(texture);
        prim->Color(90, 86, 80, 128);
        prim->TextureCrd(0, 0);
        prim->Vertex(x, y, 0.0f);
        prim->TextureCrd(704, 416);
        prim->Vertex(x + w, y + h, 0.0f);
        prim->End();
    }
    GameWindow({10, 103, 103, 205});
    GameWindow({112, 102, 350, 231});
    GameWindow({38, 377, 436, 81});
}

void Help(const std::string &help) {
    auto split = help.find('\n');
    Text(help.substr(0, split), 53, 389, 404, false, 14);
    if (split != std::string::npos) {
        Text(help.substr(split + 1), 53, 410, 404, false, 14);
    }
}

void DrawRestartDialog(const Hit &hit) {
    const bool restart = g_screen.restart_dialog.quit_selected;
    Plate(99, 169, 314, 122, true);
    Text("Restart Game?", 116, 179, 280, true, 17);
    Text("Graphics settings will be saved.", 116, 207, 280, false, 13);
    Text("Progress since your last game save will be lost.", 116, 225, 280, false, 12);
    Plate(kConfirmCancel, !restart || hit.kind == HitKind::CancelRestart);
    Plate(kConfirmRestart, restart || hit.kind == HitKind::ConfirmRestart);
    Text("Cancel", kConfirmCancelX + 7, kConfirmY + 4, kConfirmWidth - 14, false, 14);
    Text("Restart Game", kConfirmRestartX + 7, kConfirmY + 4, kConfirmWidth - 14, false, 14);
}

} // namespace

void Draw() {
    ResetMenuScissor();
    if (FromPauseMenu() && !g_screen.open) {
        return;
    }
    const auto &config = ConfigGet();
    const auto  point = PointerPosition();
    const auto  hit = Pointing() ? HitTest(g_screen, point.x, point.y) : Hit{};
    std::optional<gfx::UiAnchorScope> page_layer;
    if (g_screen.open) page_layer.emplace(gfx::UiAnchor{.layer = gfx::UiLayer::Backdrop});
    g_view = CurrentView(g_screen);
    if (!g_screen.open) {
        Plate(kEntryButton, hit.kind == HitKind::Entry);
        Text(ButtonName("select", config) + ": " + kPageTitle, 291, 54, 147, true, 13);
    } else {
        DrawPageSurface();
        Fill(446, kRowY, 4, kVisibleRows * kRowStep, 16, 13, 9);
        const auto &page = Pages()[g_screen.page];
        const bool graphics = !kAppPage && g_screen.page == kGraphicsPage;
        std::optional<Config> pending;
        if (graphics && HasPendingGraphics()) {
            pending = GraphicsConfig();
        }
        const int   count = static_cast<int>(page.rows.size());
        const int   first = g_screen.first[g_screen.page];
        const int shown = std::min(g_screen.visible_rows, count);
        const int track_h = kVisibleRows * kRowStep;
        const int thumb_h = track_h * shown / count;
        const int   thumb_y = kRowY + (count > shown ? (track_h - thumb_h) * first / (count - shown) : 0);
        Fill(447, thumb_y, 3, thumb_h, 95, 67, 35);
        const auto title = g_view.ToUi({20, 84});
        const std::string_view heading = kAppPage ? kPageTitle : "PC Settings";
        if (!dc2::text::DrawPauseMenuLabel(*GetMenuPrim(), heading, title.x, title.y, 180 * g_view.scale)) {
            Text(kPageTitle, 23, 57, 190, true, 18);
        }
        Text(std::format("{} / {}", g_screen.page + 1, Pages().size()), 385, 56, 60, false, 14);
        for (int p = 0; p < kPages; ++p) {
            const Box box = CategoryBox(p);
            const bool selected = p == g_screen.page;
            if (selected || (hit.kind == HitKind::Tab && hit.index == p)) {
                Plate(box.x, box.y, box.w, box.h, true);
            }
            Text(Pages()[p].name, box.x + 5, box.y + 3, box.w - 10, selected, 13);
        }
        for (int row = first; row < std::min(count, first + shown); ++row) {
            const Box bounds = RowBox(row - first, g_screen.visible_rows);
            const int y = bounds.y;
            const int row_step = bounds.h;
            const int row_font = std::clamp(row_step - 9, 12, 19);
            const auto &item = page.rows[row];
            const bool  selected = g_screen.row[g_screen.page] == row;
            if (selected) {
                Fill(kListLeft, y, kRight - kListLeft, row_step - 1, 42, 33, 23);
                const auto tip = g_view.ToUi({float(kListLeft - 6), float(y + 1)});
                float pos[] = {tip.x, tip.y};
                if (FromHome()) DrawTitleCursor(int(tip.x), tip.y + row_step * g_view.scale / 2 - 24);
                else MenuCursorDraw(mgTexManager.GetTexture("mnmain", -1), pos, 0, 0, 128, 0.43f * g_view.scale);
            }
            Text(item.label, kListLeft + 12, y + 1, kValueX - kListLeft - 17, false, row_font);
            if (selected) {
                Plate(kValueX, y + 1, kRight - kValueX, row_step - 3, true);
            }
            std::string value;
            if (g_screen.binding == row) {
                value = item.pad ? "Press a button..." : "Press a key...";
            } else {
                value = item.value(pending ? *pending : config);
            }
            Text(value, kValueX + 15, y + 2, kRight - kValueX - 29, selected, row_font - 1);
            if (selected && item.step) {
                Text("<", kValueX + 3, y + 2, 10, true, 14);
                Text(">", kRight - 11, y + 2, 10, true, 14);
            }
        }
        Text(std::format("{}-{} of {}", first + 1, std::min(first + shown, count), count),
             332, 314, 103, false, 12);
        Plate(kBackButton, hit.kind == HitKind::Back);
        Text(g_screen.binding >= 0 ? "Cancel capture" : FromHome() ? "Back to Home" :
             FromPauseMenu() ? "Back to Pause" : "Back to Options",
             kLeft + 5, 348, 96, false, 12);
        if (graphics) {
            Plate(kApplyButton, hit.kind == HitKind::ApplyGraphics);
            Text(ButtonName("square", config) + ": Save & Apply", kApplyX + 5, kActionY + 5,
                 kGraphicsActionWidth - 10, false, 11);
            if (kGameRestart && g_screen.graphics_restart_needed) {
                Plate(kRestartButton, hit.kind == HitKind::Restart);
                Text(ButtonName("triangle", config) + ": Restart Game", kRestartX + 5, kActionY + 5,
                     kGraphicsActionWidth - 10, false, 11);
            }
            if (pending) {
                Text("Unsaved graphics changes", kLeft, 315, 240, true, 12);
            } else if (g_screen.graphics_saved) {
                Text(g_screen.graphics_restart_needed ? "Settings saved. Restart to apply." : "Settings saved.",
                     kLeft, 315, 240, true, 12);
            }
        }
        if (BindingPage(g_screen.page) && g_screen.binding < 0) {
            Plate(kResetButton, hit.kind == HitKind::ResetBinding);
            Text(ButtonName("square", config) + ": Restore binding", 278, 348, kRight - 284, false, 12);
        }
        if (g_screen.save_failed) {
            Help("Could not save config.json.\nCheck the folder above the saves and try again.");
        } else if (DisplayGetWarning() != DisplayWarning::None) {
            Help("The display could not apply that mode.\nThe setting shows the mode the window kept.");
        } else if (g_screen.binding >= 0 && g_screen.page == kPadBindingsPage) {
            Help("Press a button or trigger. Esc clears the binding.\nRight-click or wait five seconds to cancel.");
        } else if (g_screen.binding >= 0) {
            Help("Press a key or mouse button. Escape cancels.\nEscape is reserved and cannot be bound.");
        } else {
            Help(page.rows[g_screen.row[g_screen.page]].help);
        }
        const auto *const confirm = LanguageCode > 0 ? "cross" : "circle";
        const auto *const cancel = LanguageCode > 0 ? "circle" : "cross";
        const std::string shortcuts = g_screen.binding >= 0 ? (g_screen.page == kPadBindingsPage ? "Esc: Clear gamepad binding" : "Escape: Cancel capture") : ButtonName("l1", config) + "/" + ButtonName("r1", config) + ": Page   " + ButtonName(confirm, config) + ": Change   " + ButtonName(cancel, config) + ": Back";
        Text(shortcuts, 53, 432, 404, true, 12);
        if (g_screen.restart_dialog.open) {
            DrawRestartDialog(hit);
        }
    }
}

} // namespace options
