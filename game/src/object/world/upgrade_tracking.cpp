#include "common.h"

#include <array>
#include <format>
#include <string_view>

#include "editdata.hpp"
#include "gamedata.hpp"
#include "mainloop.hpp"
#include "map.hpp"
#include "mapselect.hpp"
#include "object/world/upgrade_tracking.hpp"
#include "savedata.hpp"
#include "vlgr_info.hpp"

namespace upgrade_tracking {
namespace {

struct Chest {
    int map;
    int region;
    int flag;
    int floor;
    int georama; // Analysis entry in the owning region, or -1 for ordinary terrain.
    int item;
    const char *hint;
    std::array<float, 3> position;
};

// PAL map function points (t_box), paired with their owning part placements and the
// corresponding show rules in geo1.cfg.json. Save IDs come from the map-name table.
// Repeated placements using the same flag are one collectible, including the three
// Starlight suspension bridges. item11 uses the port's corrected flag 9.
constexpr Chest chests[] = {
    // Channel Entrance (d01e01).
    { 22, 10,  1, 102, -1, ITEM_ID_FRUIT_OF_EDEN, "Beside Donny", {-40.06f, 103.95f, -25.71f}},
    // Palm Brinks (m01).
    { 10, 10,  1, 105, -1, ITEM_ID_POTATO_PIE, "Outside Cedric's workshop", {354.93f, 4.00f, 98.09f}},
    { 10, 10,  2, 106, -1, ITEM_ID_FRUIT_OF_EDEN, "By the cart toward City Hall", {838.95f, 4.00f, 308.87f}},
    // Jurak Mall (f01).
    { 25,  0,  1, 202, -1, ITEM_ID_FRUIT_OF_EDEN, "Just right of the Time Gate", {259.89f, 0.00f, 976.96f}},
    { 25,  0,  2, 203, -1, ITEM_ID_POTATO_PIE, "By the large tree left of the entrance", {-249.25f, 13.80f, 1187.52f}},
    { 25,  0,  3, 204, -1, ITEM_ID_FRUIT_OF_EDEN, "Beyond the entrance, facing Jurak", {9.82f, 16.80f, 513.77f}},
    { 25,  0,  4, 205, -1, ITEM_ID_WITCH_PARFAIT, "Between the tree and glowing mushrooms", {251.32f, 15.60f, 1227.16f}},
    { 25,  0,  5, 207, -1, ITEM_ID_FRUIT_OF_EDEN, "Left of the entrance by the withered tree", {-109.56f, 23.75f, 1427.08f}},
    { 25,  0,  6, 201, -1, ITEM_ID_POTATO_PIE, "Along the right side of Jurak's face", {372.90f, -8.20f, 383.16f}},
    { 25,  0,  7, 213, -1, ITEM_ID_FRUIT_OF_EDEN, "Beyond the entrance on the right, near Jurak's branch", {444.61f, -4.70f, 903.07f}},
    { 25,  0,  8, 214, -1, ITEM_ID_WITCH_PARFAIT, "Past the branch on the right", {452.83f, -12.45f, 819.39f}},
    { 25,  0,  9, 209, -1, ITEM_ID_FRUIT_OF_EDEN, "On the path beside Jurak's branch", {407.63f, 2.12f, 991.11f}},
    { 25,  0, 10, 210,  4, ITEM_ID_POTATO_PIE, "Outside the Tailor Shop", {86.30f, 2.50f, 377.77f}},
    { 25,  0, 11, 209,  4, ITEM_ID_FRUIT_OF_EDEN, "Outside the Tailor Shop, farther along the path", {118.23f, 2.73f, 351.38f}},
    { 25,  0, 12, 211,  4, ITEM_ID_WITCH_PARFAIT, "Inside the Tailor Shop", {164.25f, 2.73f, 282.03f}},
    // Starlight Temple (f02).
    { 26,  1,  1, 301,  0, ITEM_ID_FRUIT_OF_EDEN, "On the middle platform behind the torch", {23.31f, 167.93f, 0.00f}},
    { 26,  1,  2, 302,  0, ITEM_ID_POTATO_PIE, "On the middle platform in front of the torch", {0.00f, 167.93f, -20.44f}},
    { 26,  1,  3, 303,  1, ITEM_ID_FRUIT_OF_EDEN, "On a restored suspension bridge", {-486.74f, 92.48f, 529.97f}},
    { 26,  1,  4, 304,  1, ITEM_ID_WITCH_PARFAIT, "Opposite the entrance, on the Items bridge", {527.03f, 73.77f, 577.76f}},
    { 26,  1,  5, 306, -1, ITEM_ID_FRUIT_OF_EDEN, "Right of the arrival spot", {-1168.61f, 150.00f, -516.93f}},
    { 26,  1,  6, 307, -1, ITEM_ID_POTATO_PIE, "Between the ramps on the Items platform", {789.03f, 100.00f, 789.88f}},
    { 26,  1,  7, 309, -1, ITEM_ID_FRUIT_OF_EDEN, "Corner of the Weapons platform", {891.73f, 150.00f, -344.75f}},
    { 26,  1,  8, 310,  4, ITEM_ID_WITCH_PARFAIT, "At the top of the Moon Crystal ramp", {267.50f, 453.82f, 267.49f}},
    { 26,  1,  9, 312,  7, ITEM_ID_FRUIT_OF_EDEN, "Near the entrance to Starlight Items", {793.09f, 214.48f, 888.59f}},
    { 26,  1, 10, 317,  4, ITEM_ID_POTATO_PIE, "At the Moon Crystal, by the right post", {388.26f, 453.84f, -0.11f}},
    { 26,  1, 11, 319,  5, ITEM_ID_FRUIT_OF_EDEN, "Behind the Time Gate near the Sacred Gate", {-721.38f, 150.30f, -943.70f}},
    { 26,  1, 12, 320,  6, ITEM_ID_WITCH_PARFAIT, "Left of Lao Chao's entrance", {-734.43f, 149.94f, 827.66f}},
    { 26,  1, 13, 321,  6, ITEM_ID_FRUIT_OF_EDEN, "Right of Lao Chao's entrance", {-819.29f, 149.94f, 742.81f}},
    { 26,  1, 14, 322,  6, ITEM_ID_POTATO_PIE, "Along the right wall of Lao Chao's", {-1040.25f, 149.94f, 809.72f}},
    { 26,  1, 15, 312,  9, ITEM_ID_FRUIT_OF_EDEN, "On the Moon Crystal platform, facing the Sage", {-161.35f, 453.82f, -161.36f}},
    { 26,  1, 16, 313,  7, ITEM_ID_POTATO_PIE, "On the tool shop approach", {877.12f, 214.48f, 804.56f}},
    { 26,  1, 17, 312,  7, ITEM_ID_FRUIT_OF_EDEN, "Beside the left foot of the Moon Crystal ramp", {807.04f, 148.53f, 1142.66f}},
    { 26,  1, 18, 314,  4, ITEM_ID_WITCH_PARFAIT, "On the Moon Crystal platform by the ramp", {-388.63f, 453.82f, -0.02f}},
    // Luna Lab (f03).
    { 82,  2,  1, 401,  5, ITEM_ID_FRUIT_OF_EDEN, "On the bridge straight ahead of the gate", {-383.24f, 360.00f, -367.89f}},
    { 82,  2,  2, 402,  5, ITEM_ID_POTATO_PIE, "Far along the lab walkway", {-414.13f, 360.00f, -2021.13f}},
    { 82,  2,  3, 403,  0, ITEM_ID_FRUIT_OF_EDEN, "First bridge on the left toward Lab 4", {863.62f, 190.00f, -502.86f}},
    { 82,  2,  4, 404,  5, ITEM_ID_WITCH_PARFAIT, "Second bridge on the right toward Lab 3", {469.29f, 360.00f, -1200.44f}},
    { 82,  2,  5, 405, -1, ITEM_ID_FRUIT_OF_EDEN, "Just right of the Time Gate", {343.02f, 270.14f, 1661.65f}},
    { 82,  2,  6, 406,  0, ITEM_ID_POTATO_PIE, "On the lower lab walkway by the center", {-118.05f, 190.34f, 835.52f}},
    { 82,  2,  7, 407,  0, ITEM_ID_FRUIT_OF_EDEN, "On the first bridge toward Lab 1", {-1045.48f, 190.28f, -317.75f}},
    { 82,  2,  8, 408,  0, ITEM_ID_WITCH_PARFAIT, "Along the far lab walkway", {910.82f, 190.00f, -2277.35f}},
    // Lab 1 (f03i0301).
    {113,  2,  9, 410,  1, ITEM_ID_FRUIT_OF_EDEN, "Interior, right-hand side", {258.11f, 21.39f, -241.57f}},
    {113,  2, 10, 415,  1, ITEM_ID_POTATO_PIE, "Interior, left-hand side", {-353.60f, 40.46f, -147.69f}},
    // Lab 2 (f03i0302).
    {141,  2, 11, 416,  2, ITEM_ID_FRUIT_OF_EDEN, "Interior, left-hand side", {-258.11f, 21.39f, -241.57f}},
    {141,  2, 12, 417,  2, ITEM_ID_WITCH_PARFAIT, "Interior, right-hand side", {353.60f, 40.46f, -147.69f}},
    // Lab 3 (f03i0303).
    {142,  2, 13, 418,  3, ITEM_ID_FRUIT_OF_EDEN, "Interior, right-hand side", {383.52f, 21.39f, -140.26f}},
    {142,  2, 14, 419,  3, ITEM_ID_WITCH_PARFAIT, "Interior, left-hand side", {-196.70f, 0.00f, 50.33f}},
    // Lab 4 (f03i0304).
    {114,  2, 15, 411,  4, ITEM_ID_FRUIT_OF_EDEN, "Interior, left-hand side", {-258.11f, 21.39f, -241.57f}},
    {114,  2, 16, 412,  4, ITEM_ID_POTATO_PIE, "Interior, right-hand side", {353.60f, 40.46f, -147.69f}},
    // Central Lab (f03i04).
    {110,  2, 17, 411,  5, ITEM_ID_FRUIT_OF_EDEN, "Upper walkway at the front-left corner", {-616.14f, 227.80f, 814.82f}},
    {110,  2, 18, 413,  5, ITEM_ID_WITCH_PARFAIT, "Ground floor along the right side", {509.37f, 0.00f, -352.04f}},
    {110,  2, 19, 412,  5, ITEM_ID_FRUIT_OF_EDEN, "Upper walkway at the back-right corner", {230.37f, 227.78f, -998.87f}},
    {110,  2, 20, 413,  5, ITEM_ID_POTATO_PIE, "Middle level along the left wall", {-957.53f, 130.22f, -108.90f}},
    // Gundorada Workshop (f04).
    {102,  3,  1, 501,  0, ITEM_ID_FRUIT_OF_EDEN, "First floor, outer rail right of the Time Gate", {-2591.88f, 0.00f, 753.36f}},
    {102,  3,  2, 502,  0, ITEM_ID_POTATO_PIE, "First floor, between buildings 8 and 9", {-2616.03f, 0.00f, 2789.99f}},
    {102,  3,  3, 503,  0, ITEM_ID_FRUIT_OF_EDEN, "First floor, outside building 8", {-2512.97f, 0.00f, 3509.75f}},
    {102,  3,  4, 504, -1, ITEM_ID_WITCH_PARFAIT, "First floor, by building 7's Jump Gate", {-2142.03f, 0.00f, 4841.84f}},
    {102,  3,  5, 509,  2, ITEM_ID_FRUIT_OF_EDEN, "Second floor, railing near building 9", {-2218.31f, 1160.00f, 1851.05f}},
    {102,  3,  6, 510, -1, ITEM_ID_POTATO_PIE, "First floor, between buildings 3 and 4", {1883.76f, 0.00f, 5331.98f}},
    {102,  3,  7, 511,  2, ITEM_ID_FRUIT_OF_EDEN, "Second floor, by building 7", {-2265.79f, 1160.00f, 4930.15f}},
    {102,  3,  8, 512, -1, ITEM_ID_WITCH_PARFAIT, "First floor, outer corner of building 1", {2503.03f, 0.00f, 1410.75f}},
    {102,  3,  9, 513,  2, ITEM_ID_FRUIT_OF_EDEN, "Second floor, beside the Parts Shop", {-1825.89f, 1160.00f, 5391.49f}},
    {102,  3, 10, 514,  0, ITEM_ID_POTATO_PIE, "Second floor, east-side passage", {2488.93f, 1160.00f, 3499.36f}},
    {102,  3, 11, 515,  4, ITEM_ID_FRUIT_OF_EDEN, "Third floor, beyond the elevator along the outer rail", {-327.06f, 2320.00f, 6000.77f}},
    {102,  3, 12, 517,  4, ITEM_ID_WITCH_PARFAIT, "Third floor, far left side", {-2228.11f, 2320.00f, 3619.94f}},
    {102,  3, 13, 518,  0, ITEM_ID_FRUIT_OF_EDEN, "Second floor, near the east end", {2502.03f, 1160.00f, 1528.57f}},
    {102,  3, 14, 519,  4, ITEM_ID_POTATO_PIE, "Third floor, across the workshop to the right", {2553.40f, 2320.00f, 3681.71f}},
    {102,  3, 15, 520,  0, ITEM_ID_FRUIT_OF_EDEN, "Second floor, far end by the outer edge", {498.71f, 1160.00f, 6035.82f}},
    {102,  3, 16, 521,  4, ITEM_ID_WITCH_PARFAIT, "Third floor, along the east passage", {1035.98f, 2320.00f, 5872.12f}},
    {102,  3, 17, 505,  2, ITEM_ID_FRUIT_OF_EDEN, "Second floor, outside the east-side buildings", {2605.04f, 1160.00f, 3708.81f}},
    {102,  3, 18, 506,  2, ITEM_ID_POTATO_PIE, "Second floor, right of the far junction", {1547.32f, 1160.00f, 5165.16f}},
    {102,  3, 19, 505,  0, ITEM_ID_FRUIT_OF_EDEN, "First floor, far side of the workshop", {-1138.62f, 0.00f, 5811.75f}},
    {102,  3, 20, 507,  0, ITEM_ID_WITCH_PARFAIT, "First floor, east side of the ring", {2222.68f, 0.00f, 3843.43f}},
    {102,  3, 21, 506,  0, ITEM_ID_FRUIT_OF_EDEN, "First floor, right-side exterior walkway", {2627.45f, 0.00f, 2561.10f}},
    {102,  3, 22, 507,  2, ITEM_ID_WITCH_PARFAIT, "Second floor, left of the far junction", {-1695.29f, 1160.00f, 5444.44f}},
    // Flower Palace Foyer (d06e01).
    {109,  4,  1, 601, -1, ITEM_ID_FRUIT_OF_EDEN, "Left of the entrance", {-283.20f, 0.00f, 628.85f}},
    {109,  4,  2, 602, -1, ITEM_ID_POTATO_PIE, "Right of the entrance", {283.20f, 0.00f, 628.85f}},
    {109,  4,  3, 603, -1, ITEM_ID_FRUIT_OF_EDEN, "Ground floor, right of the near right portrait", {720.00f, 0.00f, 0.00f}},
    {109,  4,  4, 605, -1, ITEM_ID_WITCH_PARFAIT, "Ground floor, left of the near right portrait", {675.02f, 0.00f, -245.70f}},
    {109,  4,  5, 606, -1, ITEM_ID_FRUIT_OF_EDEN, "Ground floor, right of the far right portrait", {549.69f, 0.00f, -462.29f}},
    {109,  4,  6, 607, -1, ITEM_ID_POTATO_PIE, "Ground floor, left of the far right portrait", {359.06f, 0.00f, -623.14f}},
    {109,  4,  7, 608, -1, ITEM_ID_FRUIT_OF_EDEN, "Ground floor, left of the near left portrait", {-720.00f, 0.00f, 0.00f}},
    {109,  4,  8, 609, -1, ITEM_ID_WITCH_PARFAIT, "Ground floor, right of the near left portrait", {-675.02f, 0.00f, -245.70f}},
    {109,  4,  9, 610, -1, ITEM_ID_FRUIT_OF_EDEN, "Ground floor, left of the far left portrait", {-551.43f, 0.00f, -462.76f}},
    {109,  4, 10, 612, -1, ITEM_ID_POTATO_PIE, "Ground floor, right of the far left portrait", {-359.65f, 0.00f, -622.78f}},
    {109,  4, 11, 613, -1, ITEM_ID_FRUIT_OF_EDEN, "Upstairs, right of the portrait at the end of the right path", {720.00f, 280.00f, 0.00f}},
    {109,  4, 12, 614, -1, ITEM_ID_WITCH_PARFAIT, "Upstairs, left of the portrait at the end of the right path", {675.02f, 280.00f, -245.70f}},
    {109,  4, 13, 615, -1, ITEM_ID_FRUIT_OF_EDEN, "Upstairs, right of the portrait on the dungeon's right side", {549.69f, 280.00f, -462.29f}},
    {109,  4, 14, 617, -1, ITEM_ID_POTATO_PIE, "Upstairs, left of the portrait on the dungeon's right side", {359.06f, 280.00f, -623.14f}},
    {109,  4, 15, 618, -1, ITEM_ID_FRUIT_OF_EDEN, "Upstairs, left of the portrait at the end of the left path", {-720.00f, 280.00f, 0.00f}},
    {109,  4, 16, 619, -1, ITEM_ID_WITCH_PARFAIT, "Upstairs, right of the portrait at the end of the left path", {-675.02f, 280.00f, -245.70f}},
    {109,  4, 17, 620, -1, ITEM_ID_FRUIT_OF_EDEN, "Upstairs, left of the portrait on the dungeon's left side", {-551.47f, 280.00f, -462.77f}},
    {109,  4, 18, 622, -1, ITEM_ID_POTATO_PIE, "Upstairs, right of the portrait on the dungeon's left side", {-359.65f, 280.00f, -622.78f}},
    {109,  4, 19, 623, -1, ITEM_ID_FRUIT_OF_EDEN, "Right of the foot of the main stairs", {156.00f, 0.00f, 7.00f}},
    {109,  4, 20, 624, -1, ITEM_ID_WITCH_PARFAIT, "Left of the foot of the main stairs", {-156.00f, 0.00f, 7.00f}},
    {109,  4, 21, 625, -1, ITEM_ID_POTATO_PIE, "Under the left stair between the pillars", {-103.55f, 0.00f, -290.00f}},
    {109,  4, 22, 626, -1, ITEM_ID_WITCH_PARFAIT, "Under the right stair between the pillars", {103.55f, 0.00f, -290.00f}},
};

std::string_view Title(int map) {
    if (const char *title = GetMapTitle(map); title != nullptr && *title != '\0') {
        return title;
    }
    // Labels for the same map IDs in map1.cfg.json, available before map names load.
    switch (map) {
        case 0: return "Sindain";
        case 1: return "Balance Valley";
        case 2: return "Veniccio";
        case 3: return "Heim Rada";
        case 4: return "Moon Flower Palace";
        case 10: return "Palm Brinks";
        case 22: return "Channel Entrance";
        case 25: return "Jurak Mall";
        case 26: return "Starlight Temple";
        case 82: return "Luna Lab";
        case 102: return "Gundorada Workshop";
        case 109: return "Flower Palace Foyer";
        case 110: return "Central Lab";
        case 113: return "Lab 1";
        case 114: return "Lab 4";
        case 141: return "Lab 2";
        case 142: return "Lab 3";
        default: return {};
    }
}

bool AnalysisMet(CSaveData &save, int region, int analysis) {
    auto *edit = save.GetEditData(region);
    return edit != nullptr && edit->GetAnalyzeFlag(region, analysis) != 0;
}

bool IsAvailable(CSaveData &save, const Chest &chest, int chapter, bool jurak_revived) {
    // The clear save disables future visits and the Palace. Palm Brinks stays accessible.
    if (chapter >= 8 && chest.region != 10) {
        return false;
    }
    auto *flags = save.GetMapFlag(chest.map);
    if (flags == nullptr || flags->GetFlag(chest.flag) != 0) {
        return false;
    }
    if (chest.georama >= 0 && !AnalysisMet(save, chest.region, chest.georama)) {
        return false;
    }
    // The unrevived Jurak Mall variant has a later floor requirement for this pie.
    const int floor = chest.map == 25 && chest.flag == 6 && !jurak_revived ? 208 : chest.floor;
    auto *record = save.save_dungeon.GetFloorInfoPtr(floor / 100 - 1, floor % 100);
    return record == nullptr || record->visit_count > 0;
}

} // namespace

std::vector<Entry> Available() {
    auto *save = GetSaveData();
    if (save == nullptr) {
        return {};
    }

    const int chapter = GetGameChapter(save->game_progress);
    const bool jurak_revived = AnalysisMet(*save, 0, 3);
    std::vector<Entry> result;
    for (const auto &chest : chests) {
        if (!IsAvailable(*save, chest, chapter, jurak_revived)) {
            continue;
        }
        result.push_back({
            .id = chest.map * MAP_FLAG_MAX + chest.flag,
            .item = chest.item,
            .region = std::string(Title(chest.region)),
            .location = std::format("{} - {}", Title(chest.map), chest.hint),
            .map = chest.map,
            .x = chest.position[0],
            .y = chest.position[1],
            .z = chest.position[2],
        });
    }
    return result;
}

} // namespace upgrade_tracking
