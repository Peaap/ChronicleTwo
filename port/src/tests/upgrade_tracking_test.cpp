#include <gtest/gtest.h>

#include <algorithm>
#include <optional>

#include "editdata.hpp"
#include "gamedata.hpp"
#include "map.hpp"
#include "object/world/upgrade_tracking.hpp"
#include "platform/game_loop_state.hpp"
#include "savedata.hpp"
#include "scoped_global_object.hpp"

namespace {

std::optional<upgrade_tracking::Entry> FindUpgrade(int map, int flag) {
    const auto entries = upgrade_tracking::Available();
    const auto entry = std::ranges::find(entries, map * MAP_FLAG_MAX + flag, &upgrade_tracking::Entry::id);
    if (entry == entries.end()) {
        return std::nullopt;
    }
    return *entry;
}

} // namespace

TEST(UpgradeTracking, FloorVisitUnlocksChannelChestAndOpeningClearsIt) {
    dc2::test::ScopedGlobalObject<PortActiveSaveData> save;
    auto *floor = save->save_dungeon.GetFloorInfoPtr(0, 2);
    ASSERT_NE(floor, nullptr);
    EXPECT_FALSE(FindUpgrade(22, 1));

    floor->visit_count = 1;
    const auto entry = FindUpgrade(22, 1);
    ASSERT_TRUE(entry);
    EXPECT_EQ(entry->item, ITEM_ID_FRUIT_OF_EDEN);
    EXPECT_NE(entry->location.find("Donny"), std::string::npos);

    save->GetMapFlag(22)->SetFlag(1, 1);
    EXPECT_FALSE(FindUpgrade(22, 1));
}

TEST(UpgradeTracking, VisitedFloorStillRequiresTheRestoredGeoramaPart) {
    dc2::test::ScopedGlobalObject<PortActiveSaveData> save;
    auto *edit = save->GetEditData(1);
    auto *analysis = edit->GetAnalyzeSrc(1);
    ASSERT_NE(analysis, nullptr);
    auto &entry = analysis->data[0];
    struct RestoreEntry {
        EditAnalyzeDataSrc &entry;
        EditAnalyzeDataSrc previous;
        ~RestoreEntry() { entry = previous; }
    } restore{entry, entry};
    char description[] = "Lower Prayer Site restored";
    entry.message = description;
    std::ranges::fill(entry.con_no, -1);
    entry.con_no[0] = 0;

    auto *floor = save->save_dungeon.GetFloorInfoPtr(2, 1);
    ASSERT_NE(floor, nullptr);
    floor->visit_count = 1;
    EXPECT_FALSE(FindUpgrade(26, 1));

    edit->analyze.condition[0] = 1;
    EXPECT_TRUE(FindUpgrade(26, 1));
}
