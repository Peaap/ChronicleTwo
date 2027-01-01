#pragma once

#include <algorithm>
#include <array>
#include <span>
#include "inventmn.hpp"
#include "ui/menu_layout.hpp"
#include "ui/menu_backdrop.hpp"

namespace idea_book {
enum class State { Ready, Cancel, Fill, NoSpace };
inline bool Skinned() {
#ifdef KZ_PORT_RASTER_ONLY
    return dc2::ui::InventionTexture() != gfx::kNullTexture;
#else
    return false;
#endif
}
inline dc2::ui::Rect Area(const char *id, dc2::ui::Rect fallback) {
    const auto r = dc2::ui::MenuBounds("invention", id);
    return r.w > 0 && r.h > 0 ? r : fallback;
}
inline dc2::ui::Rect Cards() { return Area("cards", {25,120,205,230}); }
inline dc2::ui::Rect Materials() { return Area("materials", {271,118,211,220}); }
inline dc2::ui::Rect Ideas() { return Area("ideas", {48,138,176,234}); }
inline dc2::ui::Rect Action() {
    return Skinned() ? dc2::ui::Rect{86,384,106,26} : dc2::ui::Rect{42,394,168,28};
}
void DrawWorkshop(CMenuInvent &menu, bool canFill);
inline bool Notebook(int page) {
    return page == INVENT_MODE_MEMO_CORK || page == INVENT_MODE_MEMO_LIST;
}
inline bool Board(int page) {
    return page == INVENT_MODE_THINK || page == INVENT_MODE_THINK_ALBUM_BUTTON ||
           page == INVENT_MODE_MEMO_ARROW || page == INVENT_MODE_MEMO_BUTTON;
}
inline bool ShowAlbum(const CMenuInvent &menu) {
    return menu.album_enable && !menu.album_open && !menu.photo_only &&
           (Board(menu.key_arg_no) || Notebook(menu.key_arg_no));
}
inline dc2::ui::Rect AlbumButton(const CMenuInvent &menu) {
    auto r = dc2::ui::MenuBounds("invention", "album_button");
    if (r.w < 50 || r.h < 18) r = {158,81,76,29};
    if (!Notebook(menu.key_arg_no)) r = {177,36,76,29};
    else if (!Skinned()) r = {158,81,76,29};
    return r;
}
void DrawPage(const CMenuInvent &menu, bool canFill);
constexpr dc2::ui::Rect accept{136, 242, 112, 30};
constexpr dc2::ui::Rect cancel{264, 242, 112, 30};
void Draw(State state, int missing);
bool FillAndCompleteScoops(std::span<const PIC_NAME_INFO> catalog);

// Stage only the learnt IDs. Never grant photos, scoop rewards or invented items.
inline int Fill(short (&known)[512], std::span<const PIC_NAME_INFO> catalog, int limit = INVENT_NETA_ID_DUMMY) {
    auto result = std::to_array(known);
    int added = 0;
    auto free = result.begin();
    for (const auto &entry : catalog) {
        if (!entry.name || !*entry.name || entry.neta_id <= 0 || entry.neta_id >= limit ||
            std::find(result.begin(), result.end(), entry.neta_id) != result.end()) continue;
        free = std::find(free, result.end(), 0);
        if (free == result.end()) return -1;
        *free++ = entry.neta_id;
        ++added;
    }
    std::copy(result.begin(), result.end(), known);
    return added;
}
} // namespace idea_book
