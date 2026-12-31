#pragma once

#include <cstring>

namespace dc2::world {
// One-based save counter 1, in map.jump_to_station order. The door side
// matches train.is_door_usable in the passenger car scripts.
struct TrainStation {
    const char *map;
    int flag;
    int area;
    bool frontDoor;
};
inline constexpr TrainStation trainStations[] = {
    {"i02h01", 207, 1, false},
    {"s02",    207, 2, true},
    {"s04",    300, 3, true},
    {"s09",    400, 4, false},
    {"s10",    500, 5, false},
    {"s11",    616, 6, false},
    {"s12",    648, 7, true},
    {"s31",    600, 8, false},
    {"s34",    700, 7, true},
};
inline constexpr int trainStationCount = sizeof(trainStations) / sizeof(trainStations[0]);

inline int TrainStationId(const char *map) {
    if (map) {
        for (int i = 0; i < trainStationCount; ++i) {
            if (std::strcmp(map, trainStations[i].map) == 0) return i + 1;
        }
    }
    return 0;
}
} // namespace dc2::world
