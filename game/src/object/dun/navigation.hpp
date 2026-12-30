#pragma once

#include "automap.hpp"
#include <vector>

namespace dc2::navigation {

// The map and the back-room route check must agree even for one-sided doors.
template <class Wall, class Visit>
void Neighbors(int at, int width, int count, Wall wall, Visit visit) {
    auto edge = [&](int next, unsigned out, unsigned in) {
        if (next >= 0 && next < count && !(wall(at) & out) && !(wall(next) & in)) visit(next);
    };
    if (at % width) edge(at - 1, AUTOMAP_WALL_NEG_X, AUTOMAP_WALL_POS_X);
    if (at % width != width - 1) edge(at + 1, AUTOMAP_WALL_POS_X, AUTOMAP_WALL_NEG_X);
    edge(at - width, AUTOMAP_WALL_NEG_Z, AUTOMAP_WALL_POS_Z);
    edge(at + width, AUTOMAP_WALL_POS_Z, AUTOMAP_WALL_NEG_Z);
}

inline unsigned Walls(const CAutoMapParts &cell) {
    return cell.parts_no < 0 ? 15u : cell.wall;
}

// Only positive remaining depth is reachable. The player cell uniquely holds
// the full depth, so the cache key lives in this grid and expires with it.
inline void Flood(std::span<CAutoMapParts> cells, int width, int start, int depth) {
    std::vector<int> queue;
    queue.reserve(cells.size());
    for (auto &cell : cells) cell.navi = cell.parts_no < 0 ? -1 : 0;
    if (depth <= 0 || cells[start].parts_no < 0) return;
    cells[start].navi = static_cast<s8>(depth);
    queue.push_back(start);
    for (size_t i = 0; i < queue.size(); ++i) {
        const int at = queue[i];
        const int remaining = cells[at].navi - 1;
        if (!remaining) continue;
        Neighbors(at, width, int(cells.size()), [&](int n) { return Walls(cells[n]); }, [&](int n) {
            if (cells[n].navi != 0) return;
            cells[n].navi = static_cast<s8>(remaining);
            queue.push_back(n);
        });
    }
}

// Only redirect a blocked approach. Preserve direct motion through open space.
// Returns a horizontal waypoint, leaving height and stairs to MoveCheck.
bool GroundWaypoint(CAutoMapGen &map, const float *from, float *goal);

} // namespace dc2::navigation
