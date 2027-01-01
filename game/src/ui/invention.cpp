#include <SDL3/SDL_stdinc.h>

#include <format>
#include <vector>

#include "mainloop.hpp"
#include "menu_mouse_make.hpp"
#include "menu_world.hpp"
#include "menuaqua.hpp"
#include "menucls1.hpp"
#include "menucommon.hpp"
#include "menudraw.hpp"
#include "menumain.hpp"
#include "menusys.hpp"
#include "mg_drawprim.hpp"
#include "mglib.hpp"
#include "object/menu/inventory_browser.hpp"
#include "options/rows.hpp"
#include "platform/config.hpp"
#include "platform/gameplay_balance.hpp"
#include "render/primitive_submission.hpp"
#include "render/renderer.hpp"
#include "stubs/inventmn.hpp"
#include "text/bounded.hpp"
#include "text/lettering.hpp"
#include "ui/idea_book.hpp"
#include "ui/item_picker.hpp"

namespace idea_book {
#ifdef KZ_PORT_RASTER_ONLY
namespace {
using dc2::ui::Rect;
// invention.png contains only the interface pieces, on two 1344 x 756
// sheets. All scroll positions, icons, values and names are live.
constexpr int book = 756;

void Sprite(Rect r, int x, int y, int w, int h) {
    if (r.w <= 0 || r.h <= 0) {
        return;
    }
    auto &p = *GetMenuPrim();
    SetSpriteEnv(&p, MENU_SPRITE_ENV_TEXTURE);
    p.Begin(MG_PRIM_SPRITE);
    p.Color(128, 128, 128, 128);
    uint8_t color[4];
    mgPortPrimColor(p, color);
    const auto v = [&](int a, int b, float u, float t) {
        return mgPortPrimVertex(p, a, b, 0, u, t, color);
    };
    const float      l = x + (w < 0 ? -.5f : .5f), t = y + .5f, u = x + w + (w < 0 ? .5f : -.5f), b = y + h - .5f;
    const std::array quad{v(r.x, r.y, l, t), v(r.Right(), r.y, u, t), v(r.Right(), r.Bottom(), u, b), v(r.x, r.Bottom(), l, b)};
    mgPortPrimSubmitTexture(p, quad, {.texture = dc2::ui::InventionTexture()});
    p.End();
}

// Clip irregular plaques and the thought bubble to their silhouettes. Each
// horizontal pair is a trapezoid in source pixels, submitted as one batch.
struct Slice {
    int y, left, right;
};

void Cutout(Rect dst, Rect src, std::initializer_list<Slice> edges) {
    auto &p = *GetMenuPrim();
    SetSpriteEnv(&p, MENU_SPRITE_ENV_TEXTURE);
    p.Begin(MG_PRIM_SPRITE);
    p.Color(128, 128, 128, 128);
    uint8_t color[4];
    mgPortPrimColor(p, color);
    auto vertex = [&](int x, int y) {
        return mgPortPrimVertex(p, dst.x + (x - src.x) * float(dst.w) / src.w, dst.y + (y - src.y) * float(dst.h) / src.h,
                                0, x, y, color);
    };
    std::array<gfx::Vertex2D, 128> quads;
    size_t                         count = 0;
    auto                           a = *edges.begin();
    for (auto b : edges) {
        if (a.y < b.y && count + 4 <= quads.size()) {
            quads[count++] = vertex(a.left, a.y);
            quads[count++] = vertex(a.right, a.y);
            quads[count++] = vertex(b.right, b.y);
            quads[count++] = vertex(b.left, b.y);
        }
        a = b;
    }
    mgPortPrimSubmitTexture(p, std::span(quads).first(count), {.texture = dc2::ui::InventionTexture()});
    p.End();
}

void Focus(Rect r) {
    const int trim = 10;
    Sprite({r.x, r.y, trim, r.h}, 607, book + 339, -20, 42);
    Sprite({r.x + trim, r.y, r.w - 2 * trim, r.h}, 508, book + 339, 64, 42);
    Sprite({r.Right() - trim, r.y, trim, r.h}, 587, book + 339, 20, 42);
}

enum Tone {
    Cream,
    Ink,
    Gold,
    Muted
};

void Text(std::string_view s, Rect r, int size = 14, Tone tone = Cream, bool center = false) {
    if (s.empty() || r.w <= 0) {
        return;
    }
    using namespace dc2::text;
    static constexpr LetteringStyle style{.typeface = dc2::font::Typeface::Message, .fill = 255.f};
    const float                     advance = LetteringAdvance(style.typeface, s);
    if (advance <= 0) {
        return;
    }
    auto &p = *GetMenuPrim();
    SetSpriteEnv(&p, MENU_SPRITE_ENV_TEXTURE);
    p.Begin(MG_PRIM_SPRITE);
    if (tone == Ink) {
        p.Color(23, 13, 8, 128);
    } else if (tone == Gold) {
        p.Color(128, 105, 63, 128);
    } else if (tone == Muted) {
        p.Color(103, 89, 73, 128);
    } else {
        p.Color(128, 120, 103, 128);
    }
    DrawLettering(p, style, s, center ? r.x + r.w * .5f : float(r.x), r.y + r.h * .5f + size * .34f,
                  std::min(size * .92f, r.w / advance), size, 1, 1, center ? LetteringAlign::InkCentre : LetteringAlign::Pen);
    p.End();
}

std::string Key(const char *id) {
    auto key = options::ButtonName(id, ConfigGet());
    if (key == "left") {
        return "Left";
    }
    if (key == "right") {
        return "Right";
    }
    return key;
}

const char *Confirm() { return LanguageCode > 0 ? "cross" : "circle"; }

const char *Back() { return LanguageCode > 0 ? "circle" : "cross"; }

struct Hint {
    std::string binding, label;
};

void Footer(std::vector<Hint> hints) {
    auto ext = mgPortVisibleUiExtent(gfx::kMainTarget);
    int  left = int(std::floor(ext.left)), right = int(std::ceil(ext.right));
    Sprite({left, 453, 76, 27}, 1, book + 712, 147, 43);
    Sprite({left + 76, 453, right - left - 152, 27}, 150, book + 712, 165, 43);
    Sprite({right - 76, 453, 76, 27}, 1193, book + 712, 150, 43);
    const auto width = [](const std::string &s) {
        return int(std::ceil(13.f * dc2::text::LetteringAdvance(dc2::font::Typeface::Message, s)));
    };
    int total = 0;
    for (const auto &h : hints) {
        total += width(h.binding) + width(h.label) + 30;
    }
    const float scale = std::min(1.f, float(right - left - 128) / std::max(1, total));
    int         x = 256 - int((total - 14) * scale / 2);
    for (const auto &h : hints) {
        int w = int((width(h.binding) + 11) * scale);
        int label = int((width(h.label) + 2) * scale);
        DrawMenuFillBox(x + 1, 458, w - 2, 18, 125, 98, 78, 53);
        DrawMenuFillBox(x, 459, w, 16, 125, 98, 78, 53);
        DrawMenuFillBox(x + 1, 460, w - 2, 14, 128, 19, 16, 14);
        DrawMenuFillBox(x + 2, 459, w - 4, 16, 128, 19, 16, 14);
        Text(h.binding, {x + 2, 458, w - 4, 18}, 12, Gold, true);
        x += w + int(3 * scale);
        Text(h.label, {x, 453, label, 27}, 14);
        x += label + int(14 * scale);
    }
}

void Scroll(Rect r, int first, int count, int visible) {
    if (count <= visible) {
        return;
    }
    const int len = std::max(13, r.h * visible / count);
    const int top = r.y + std::clamp(first, 0, count - visible) * (r.h - len) / (count - visible);
    Sprite(r, 615, book + 415, 15, 144);
    Sprite({r.x, top, r.w, len}, 615, book + 224, 15, 145);
}

void Marker(int x, int y) {
    Cutout({
               x - 7, y - 9, 15, 18
    },
           {208, book + 346, 29, 30}, {{book + 347, 218, 222}, {book + 359, 209, 236}, {book + 362, 209, 236}, {book + 374, 218, 222}});
}

void Pane(int x, bool bag) {
    Sprite({x, 79, 238, 365}, 186, 586, 412, 60);
    if (bag) {
        Sprite({x, 79, 238, 40}, 683, 123, 500, 63);
    } else {
        Sprite({x, 79, 183, 40}, 161, 123, 385, 63);
        Sprite({x + 183, 79, 45, 40}, 532, 123, 18, 63);
        Sprite({x + 228, 79, 10, 40}, 640, 123, 21, 63);
    }
    Sprite({x, 119, 10, 294}, 161, 232, 22, 165);
    Sprite({x + 227, 119, 11, 294}, 637, 232, 24, 358);
    Sprite({x, 413, 32, 32}, 161, 650, 68, 52);
    Sprite({x + 32, 413, 174, 32}, 231, 650, 300, 52);
    Sprite({x + 206, 413, 32, 32}, 593, 650, 68, 52);
    Sprite({x + 222, 410, 5, 18}, 479, 593, 10, 24);
}

// Reuse the game's message substitutions, including weapon and item-specific values.
// The first line normally quotes the name, which is already shown on the plaque.
void Description(std::string_view title) {
    auto *msg = MenuDCMsg[0];
    if (!msg || !GetYoyakuTblTop()) {
        return;
    }
    msg->StepMsg();
    const int                      count = std::clamp(GetYoyakuTblNum(), 0, int(sizeof(FONT_TBL_BIN::yoyaku_tbl) / 2));
    const std::span<const uint8_t> font(GetYoyakuTblTop(), size_t(count) * 2);
    std::array<std::string, 4>     lines;
    int                            line = 0;
    for (int i = 0; i < std::min(int(msg->tbl_num), int(std::size(msg->tbl))) && line < 4; i++) {
        const int code = msg->tbl[i].code;
        if (code == 0xff01) {
            break;
        }
        if (code == 0xff00) {
            ++line;
            continue;
        }
        if (code == FONT_NO_HALF_SPACE) {
            lines[line] += ' ';
            continue;
        }
        const auto ch = dc2::font::Character(LanguageCode, code, font);
        if (ch) {
            char bytes[5]{};
            SDL_UCS4ToUTF8(ch, bytes);
            lines[line] += bytes;
        }
    }
    int start = (!title.empty() && lines[0].find(title) != std::string::npos) || lines[0].starts_with('"');
    for (int i = 0; i < 2; ++i) {
        Text(lines[start + i], {332, 378 + i * 15, 150, 15}, 13);
    }
}

void Preview(int id, std::string_view name, bool cards) {
    Sprite({270, 351, 219, 83}, 261, book + 608, 58, 37);
    Sprite({268, 343, 222, 13}, 712, 543, 445, 19);
    Sprite({276, 359, 52, 69}, 457, 195, 140, 53);
    // Parchment inset, with its four original corner stamps.
    Sprite({276, 359, 52, 9}, 712, 565, 110, 13);
    Sprite({276, 419, 52, 9}, 712, 664, 110, 11);
    Sprite({276, 368, 8, 51}, 712, 578, 11, 86);
    Sprite({320, 368, 8, 51}, 812, 578, 10, 86);
    if (id > 0) {
        inventory_browser::ItemIcon(id, {281, 366, 42, 54});
    } else {
        Text("?", {276, 359, 52, 69}, 30, Gold, true);
    }
    Text(name, {332, 357, 150, 21}, 16, Gold);
    if (id > 0) {
        Description(name);
    } else if (cards) {
        Text("Combine three ideas to invent.", {332, 381, 150, 18}, 13);
    }
    Text(Key(Confirm()) + (cards ? (id > 0 ? "  Make" : "  New Invention") : "  Item commands"), {332, 410, 150, 23}, 13, Cream, true);
}

void Recipes(CMenuInvent &menu) {
    const bool cards = menu.key_arg_no == INVENT_MODE_CARD_LIST;
    const auto recipes = Cards(), bag = Materials();
    Cutout({
               168, 9, 176, 62
    },
           {488, 14, 369, 98}, {{15, 580, 761}, {24, 561, 780}, {26, 530, 814}, {39, 519, 825}, {49, 515, 829}, {61, 488, 856}, {74, 509, 835}, {96, 526, 816}, {99, 568, 776}, {111, 582, 764}});
    Pane(13, false);
    Pane(261, true);
    const int learned = InventUserDataPtr->GetHatsumeiNum();
    const int count = menu.EnableSelectMaxCardList();
    Text(std::format("{} recipe{}", learned, learned == 1 ? "" : "s"), {196, 88, 43, 21}, 12, Muted, true);
    int         selected = 0;
    std::string title;
    for (int i = 0; i < menumouse::kCardRows && i + menu.card_top < count; ++i) {
        const int  slot = i + menu.card_top;
        const int  id = InventUserDataPtr->GetCreateItemID(slot);
        const bool focus = cards && slot == menu.card_cursor;
        const auto r = picker::Row(recipes, i, menumouse::kCardRows);
        const int  y = r.y + 1;
        const auto label = slot == 0 ? "New Invention" : id > 0 ? GetItemMessage(id)
                                                                : "???";
        const auto name = dc2::text::View(label);
        Sprite({r.x, y, 13, r.h - 3}, 184, focus ? 478 : 189, 26, focus ? 69 : 67);
        Sprite({r.x + 13, y, r.w - 23, r.h - 3}, focus ? 531 : 446, focus ? 478 : 189, focus ? 62 : 136, focus ? 69 : 67);
        Sprite({r.Right() - 10, y, 10, r.h - 3}, focus ? 598 : 595, focus ? 478 : 189, 21, focus ? 69 : 67);
        Text(std::to_string(slot + 1), {r.x + 6, r.y, 22, r.h}, 17, Ink, true);
        if (id > 0) {
            inventory_browser::ItemIcon(id, {r.x + 29, y + 3, 29, 36});
        }
        Text(name, {r.x + 62, r.y, r.w - 68, r.h}, 18, Ink);
        if (focus) {
            Marker(r.x, r.y + r.h / 2);
            selected = id;
            title = name;
        }
    }
    Scroll({234, 121, 7, 303}, menu.card_top, count, menumouse::kCardRows);

    const auto &list = picker::board;
    for (int i = 0; i < picker::rows && i + list.top < list.count; ++i) {
        const int  index = i + list.top;
        const auto r = picker::Row(bag, i);
        const bool focus = !cards && index == list.selected;
        auto      *item = MenuDrawItemInfo[list.At(index)];
        const int  id = item ? item->item_no : 0;
        auto       name = id > 0 ? dc2::text::View(item->GetName(ITEM_NAME_TYPE_LEVEL)) : std::string_view("Empty slot");
        if (focus) {
            Focus(r);
            Marker(r.x, r.y + r.h / 2);
            selected = id;
            title = name;
        } else {
            DrawMenuFillBox(r.x + 4, r.Bottom() - 1, r.w - 9, 1, 64, 100, 74, 47);
        }
        if (id > 0) {
            const auto icon = picker::Icon(r);
            inventory_browser::StoredIcon(*item, mgRect<float>(icon.x, icon.y, icon.w, icon.h), 128);
            const int quantity = id == ITEM_ID_MEDAL_HOLDER ? GetUserDataMan()->yarikomi_medal : item->GetNum();
            if (quantity > 1) {
                Text(std::format("x{}", quantity), {r.Right() - 29, r.y, 28, r.h}, 13, Cream, true);
            }
        }
        Text(name, {r.x + 28, r.y, r.w - 59, r.h}, 15);
    }
    Scroll({484, 120, 6, 215}, list.top, list.count, picker::rows);
    Preview(selected, title, cards);
    Footer({
        {Key("l1") + " / " + Key("r1"), "Page"                                                                 },
        {Key(cards ? "right" : "left"), cards ? "Bag" : "Recipes"                                              },
        {Key(Confirm()),                cards ? (menu.card_cursor ? "Make" : "New Invention") : "Item commands"},
        {Key(Back()),                   "Back"                                                                 }
    });
}

void BrassButton(Rect r, std::string text, bool album = false) {
    Sprite({r.x, r.y, 8, r.h}, 326, book + 603, 16, 43);
    Sprite({r.x + 8, r.y, r.w - 16, r.h}, 259, book + 612, 49, 27);
    Sprite({r.x + 8, r.y, r.w - 16, 4}, 264, book + 588, 54, 8);
    Sprite({r.x + 8, r.Bottom() - 5, r.w - 16, 5}, 264, book + 651, 54, 9);
    Sprite({r.Right() - 8, r.y, 8, r.h}, 504, book + 603, 18, 43);
    if (album) {
        Sprite({r.x + 4, r.y + 3, 15, r.h - 6}, 484, book + 164, 31, 31);
    }
    const int inset = album ? 19 : 10;
    Text(text, {r.x + inset, r.y, r.w - inset - 10, r.h}, 14, Cream, true);
}

void IdeasPage(CMenuInvent &menu, bool canFill) {
    const bool list = menu.key_arg_no == INVENT_MODE_MEMO_LIST;
    Cutout({
               52, 10, 174, 71
    },
           {243, book + 16, 366, 112}, {{book + 17, 411, 445}, {book + 30, 356, 494}, {book + 32, 286, 565}, {book + 40, 270, 581}, {book + 48, 253, 599}, {book + 64, 245, 608}, {book + 79, 247, 605}, {book + 97, 269, 584}, {book + 108, 309, 543}, {book + 126, 320, 530}});
    // Brass notebook frame, title bar and foot rail.
    DrawMenuFillBox(38, 94, 206, 322, 128, 43, 38, 33);
    Sprite({34, 86, 126, 50}, 205, book + 136, 265, 78);
    Sprite({160, 86, 77, 50}, 427, book + 136, 38, 78);
    Sprite({237, 86, 12, 50}, 634, book + 136, 24, 78);
    Sprite({34, 136, 12, 238}, 205, book + 392, 24, 175);
    Sprite({238, 136, 11, 238}, 635, book + 221, 23, 342);
    Sprite({34, 374, 57, 52}, 205, book + 588, 120, 82);
    Sprite({91, 374, 108, 52}, 265, book + 588, 55, 82);
    Sprite({199, 374, 50, 52}, 530, book + 588, 128, 82);
    if (!list) {
        Marker(46, 113);
    }
    if (ShowAlbum(menu)) {
        BrassButton(AlbumButton(menu), Key("l1") + "  Album", true);
    }
    const auto area = Ideas();
    for (int i = 0; i < 9 && i + menu.memo_top < pic_name_info_num; ++i) {
        const int  slot = i + menu.memo_top;
        const auto r = picker::Row(area, i, 9);
        bool       focus = list && menu.memo_cursor == slot;
        bool       known = NetaMemoStr[slot] && NetaMemoID[slot] > 0;
        if (focus) {
            Focus(r);
        } else {
            Sprite({r.x, r.y, 8, r.h}, 235, book + 216, 10, 42);
            Sprite({r.x + 8, r.y, r.w - 16, r.h}, 462, book + 216, 128, 42);
            Sprite({r.Right() - 8, r.y, 8, r.h}, 590, book + 216, 16, 42);
        }
        if (known) {
            Sprite({r.x + 4, r.y + 3, 13, 20}, 245, book + 220, 28, 33);
        }
        Text(known ? dc2::text::View(NetaMemoStr[slot]) : "???", {r.x + 21, r.y, r.w - 26, r.h}, 16, known ? Cream : Muted);
        if (focus) {
            Marker(r.x - 4, r.y + 13);
        }
    }
    Scroll({229, 139, 7, 231}, menu.memo_top, pic_name_info_num, 9);
    const std::string action = balance::Get().fill_ideas ? "Fill Idea Book" : "Complete scoops";
    if (canFill) {
        BrassButton(Action(), Key("select") + "  " + action);
    }

    // The actor stays on the live 3D layer. Draw the empty window before him.
    Sprite({263, 36, 138, 44}, 686, book + 56, 292, 70);
    Sprite({401, 36, 58, 44}, 936, book + 56, 38, 70);
    Sprite({459, 36, 20, 44}, 1108, book + 56, 31, 70);
    Text(std::format("{} remaining", 3 - menu.neta_select_num), {402, 47, 64, 24}, 14, Gold, true);
    Sprite({263, 80, 216, 69}, 686, book + 126, 453, 109);
    Sprite({263, 149, 10, 277}, 686, book + 235, 20, 435);
    Sprite({469, 149, 10, 266}, 1119, book + 235, 20, 135);
    Sprite({273, 410, 206, 16}, 754, book + 646, 130, 24);
    for (int i = 0; i < menu.neta_select_num && i < 3; ++i) {
        auto *form = menu.neta_form[i];
        if (!form) {
            continue;
        }
        const int  x = 304 + 49 * i;
        const auto oldX = form->x, oldY = form->y;
        form->x = x + 2;
        form->y = 91;
        int texture = -1;
        form->MenuFormDraw(texture);
        form->x = oldX;
        form->y = oldY;
    }
    Cutout({
               277, 165, 123, 116
    },
           {711, book + 258, 257, 183}, {{book + 265, 821, 853}, {book + 269, 811, 864}, {book + 279, 793, 885}, {book + 291, 778, 896}, {book + 293, 757, 899}, {book + 302, 741, 902}, {book + 307, 738, 923}, {book + 316, 736, 944}, {book + 322, 738, 951}, {book + 326, 729, 956}, {book + 340, 718, 962}, {book + 356, 716, 961}, {book + 366, 721, 955}, {book + 375, 729, 944}, {book + 390, 729, 943}, {book + 404, 738, 936}, {book + 418, 749, 921}, {book + 427, 764, 899}, {book + 429, 768, 869}, {book + 437, 785, 852}, {book + 440, 798, 831}});
    Sprite({368, 274, 11, 12}, 906, book + 429, 23, 20);
    Sprite({380, 285, 8, 9}, 926, book + 448, 18, 15);
    if (list && menu.memo_cursor >= 0 && menu.memo_cursor < 512 && NetaMemoStr[menu.memo_cursor]) {
        Text(dc2::text::View(NetaMemoStr[menu.memo_cursor]), {290, 204, 91, 30}, 15, Ink, true);
    }
    int texture = -1;
    for (auto *actor : menu.poly_chr_form) {
        if (actor && actor->draw_flag) {
            actor->MenuFormDraw(texture);
        }
    }
    std::vector<Hint> hints{
        {Key(Confirm()), list ? "Select Idea" : "Close book"}
    };
    if (list && menu.neta_select_num > 0 && menu.neta_select_num < 3) {
        hints.push_back({Key("square"), "Clear"});
    }
    if (list && menu.neta_select_num == 3) {
        hints.push_back({Key("square"), "Invent"});
    }
    if (ShowAlbum(menu)) {
        hints.push_back({Key("l1"), "Album"});
    }
    if (canFill) {
        hints.push_back({Key("select"), action});
    }
    hints.push_back({Key(Back()), menu.neta_select_num ? "Undo" : "Back"});
    Footer(std::move(hints));
}
} // namespace
#endif

void DrawWorkshop(CMenuInvent &menu, bool canFill) {
#ifdef KZ_PORT_RASTER_ONLY
    int texture = -1;
    for (auto *form = MenuPosData->GetDrawTopList(); form; form = form->next) {
        if (form == menu.bg_form || form->dtype == MENUFORM_DTYPE_MAINIMG || form->dtype == MENUFORM_DTYPE_MAINFRM) {
            form->MenuFormDraw(texture);
        }
    }
    const gfx::UiAnchorScope anchor({.layer = menuworld::PointerLayer()});
    ResetMenuScissor();
    if (Notebook(menu.key_arg_no)) {
        IdeasPage(menu, canFill);
    } else {
        Recipes(menu);
    }
    if (MenuCommonInfo->have_item.item_no > 0 && MenuCommonInfo->cursor_form) {
        texture = -1;
        MenuCommonInfo->cursor_form->MenuFormDraw(texture);
    }
#endif
}
} // namespace idea_book
