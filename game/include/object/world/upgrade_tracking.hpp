#pragma once

#include <string>
#include <vector>

namespace upgrade_tracking {

struct Entry {
    int id;
    int item;
    std::string region;
    std::string location;
    int map;
    float x;
    float y;
    float z;
};

// Upgrade chests that the current save has unlocked and can still collect.
[[nodiscard]] std::vector<Entry> Available();

} // namespace upgrade_tracking
