#pragma once

#include <algorithm>
#include <array>
#include <span>
#include "inventmn.hpp"
#include "ui/menu_layout.hpp"

namespace idea_book {
enum class State { Ready, Cancel, Fill, NoSpace };
constexpr dc2::ui::Rect action{36, 376, 185, 29};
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
