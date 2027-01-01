#define CT_HOST_BUILD
#include "platform/plugin_state.hpp"
#include "platform/native_plugins.hpp"
#include "savedata.hpp"
#include "scenesnd.hpp"
#include <cstdlib>
#include <gtest/gtest.h>
#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

namespace {
using dc2::plugins::StateFeed;

void Stack(CGameDataUsed &item, int count) {
    item.item_no = ITEM_ID_GUN_REPAIR;
    item.used_type = USED_ITEM_TYPE_ITEM;
    item.data.item.num = count;
}

TEST(PluginState, EmptyFullAndStalePages) {
    auto save = std::make_unique<CSaveData>();
    auto &u = save->user_data;
    StateFeed feed;
    ct_state_page_v1 page{};
    ct_state_cursor_v1 cursor{17};
    EXPECT_FALSE(feed.Page(0, page));
    ASSERT_TRUE(feed.Capture(*save, CT_TOWN, 17, 10, 6, 7, 12.5f, true, true));
    ASSERT_TRUE(feed.Page(0, page));
    ASSERT_TRUE(ct_state_accept_v1(&cursor, &page));
    EXPECT_EQ(page.count, 0u);
    EXPECT_EQ(page.pages, 1u);
    EXPECT_EQ(page.world.minute, 750);
    EXPECT_EQ(page.world.map, 10);
    EXPECT_EQ(page.world.interior, 6);
    EXPECT_EQ(page.world.stage, -1);
    EXPECT_EQ(page.world.floor, -1);
    EXPECT_FALSE(page.world.back_room);
    EXPECT_FALSE(page.world.trial);
    EXPECT_FALSE(feed.Capture(*save, CT_TOWN, 17, 10, 6, 7, 12.501f, false, false));
    EXPECT_FALSE(ct_state_accept_v1(&cursor, &page));
    const auto empty = page;
    for (auto &item : u.used_data) Stack(item, 2);
    Stack(u.chara_data[1].active_item[2], 5);
    ASSERT_TRUE(feed.Capture(*save, CT_TOWN, 17, 10, 6, 7, 12.5f, false, false));
    ASSERT_TRUE(feed.Page(1, page));
    EXPECT_FALSE(ct_state_accept_v1(&cursor, &page));
    std::vector<ct_slot_v1> slots;
    for (uint32_t i=0; feed.Page(i, page); ++i) {
        ASSERT_TRUE(ct_state_accept_v1(&cursor, &page));
        EXPECT_FALSE(ct_state_accept_v1(&cursor, &page));
        EXPECT_EQ(page.total, BagSlots+1u);
        EXPECT_EQ(page.bag_capacity, unsigned(MainBagSlots));
        EXPECT_EQ(page.overflow_capacity, unsigned(BagSlots-MainBagSlots));
        slots.insert(slots.end(), page.rows, page.rows + page.count);
        for (auto j = page.count; j < CT_STATE_ROWS; ++j) EXPECT_EQ(page.rows[j].item, 0);
    }
    ASSERT_EQ(slots.size(), BagSlots+1u);
    EXPECT_EQ(slots[MainBagSlots-1].place, CT_BAG);
    EXPECT_EQ(slots[MainBagSlots].place, CT_OVERFLOW);
    EXPECT_EQ(slots[MainBagSlots].slot, 0);
    EXPECT_EQ(slots.back().place, CT_QUICK);
    EXPECT_EQ(slots.back().owner, CT_MONICA);
    EXPECT_EQ(slots.back().slot, 2);
    EXPECT_EQ(slots.back().quantity, 5);
    EXPECT_FALSE(ct_state_accept_v1(&cursor, &empty));
    feed.Clear();
    EXPECT_FALSE(feed.Page(0, page));
    cursor = {18};
    EXPECT_FALSE(ct_state_accept_v1(&cursor, &empty));
}

TEST(PluginState, ReadsCopiedValuesAcrossSwapsAndModes) {
    auto save = std::make_unique<CSaveData>();
    auto &u = save->user_data;
    u.active_chr_no = USER_CHARA_ROBO;
    u.chara_data[1].hp = {96, 52};
    u.robo_data.hp = {120, 47};
    u.money = 450;
    save->save_dungeon.stage_id = 1;
    save->save_dungeon.floor_id[1] = 4;
    auto &bag = u.used_data[42];
    auto &equip = u.chara_data[0].equip[0];
    for (auto *w : {&bag, &equip}) {
        w->item_no = 2;
        w->used_type = USED_ITEM_TYPE_WEAPON;
        w->data.weapon = {};
        w->data.weapon.whp = {35, 31};
        w->data.weapon.abs = {100, 49};
    }
    bag.data.weapon.level = 3;
    equip.data.weapon.level = 7;
    auto &arm = u.robo_data.parts[0];
    arm.item_no = 50;
    arm.used_type = USED_ITEM_TYPE_ROBO_PART;
    arm.data.robopart = {};
    arm.data.robopart.whp = {75, 65};
    std::vector<unsigned char> before(sizeof(*save));
    std::memcpy(before.data(), save.get(), before.size());
    StateFeed feed;
    auto capture = [&] {return feed.Capture(*save, CT_DUNGEON, 4, 2, -1, 6, 19, true, false);};
    ASSERT_TRUE(capture());
    ct_state_page_v1 page{};
    ASSERT_TRUE(feed.Page(0, page));
    ASSERT_EQ(page.count, 3u);
    EXPECT_EQ(page.player.character, CT_RIDEPOD);
    EXPECT_EQ(page.player.money, 450);
    EXPECT_EQ(page.player.vitals[1].hp, 52);
    EXPECT_EQ(page.player.vitals[2].max_hp, 120);
    EXPECT_EQ(page.world.stage, 1);
    EXPECT_EQ(page.world.floor, 4);
    EXPECT_TRUE(page.world.back_room);
    EXPECT_EQ(page.rows[0].slot, 42);
    EXPECT_EQ(page.rows[0].level, 3);
    EXPECT_EQ(page.rows[1].place, CT_EQUIPPED);
    EXPECT_EQ(page.rows[1].level, 7);
    EXPECT_EQ(page.rows[1].abs, 49);
    EXPECT_EQ(page.rows[2].place, CT_RIDEPOD_PART);
    EXPECT_EQ(page.rows[2].durability, 65);
    page.rows[1].level = 0;
    EXPECT_FALSE(capture());
    EXPECT_EQ(std::memcmp(before.data(), save.get(), before.size()), 0);
    std::swap(bag.data.weapon.level, equip.data.weapon.level);
    ASSERT_TRUE(capture());
    ASSERT_TRUE(feed.Page(0, page));
    EXPECT_EQ(page.revision, 2u);
    EXPECT_EQ(page.rows[1].level, 3);
    save->save_dungeon.stage_id = -1;
    ASSERT_TRUE(capture());
    ASSERT_TRUE(feed.Page(0, page));
    EXPECT_EQ(page.world.floor, -1);
    ASSERT_TRUE(feed.Capture(*save, CT_TOWN, 5, 10, -1, 6, 19, false, false));
    ASSERT_TRUE(feed.Page(0, page));
    EXPECT_EQ(page.mode_id, 5u);
    EXPECT_EQ(page.revision, 1u);
}
TEST(PluginStateIntegration, Readers) {
    namespace plugins = dc2::plugins;
    const char *fixture = std::getenv("DC2_TEST_STATE_READERS");
    if (!fixture) GTEST_SKIP() << "Run test_plugin_state.py to prepare reader fixtures";
    const std::filesystem::path root(fixture);
    struct Cleanup { ~Cleanup() { plugins::Shutdown(); } } cleanup;
    plugins::Start(root / "bad");
    ASSERT_EQ(plugins::Report().size(), 6u);
    for (const auto &status : plugins::Report()) {
        EXPECT_FALSE(status.loaded) << status.id;
        EXPECT_FALSE(status.detail.empty());
    }
    plugins::Shutdown();
    auto save = std::make_unique<CSaveData>();
    auto scene = std::make_unique<CScene>();
    auto &u = save->user_data;
    for (auto &item : u.used_data) Stack(item, 2);
    for (auto &c : u.chara_data) {
        for (auto &item : c.active_item) Stack(item, 2);
        for (auto &item : c.equip) Stack(item, 2);
    }
    for (auto &item : u.robo_data.parts) Stack(item, 2);
    plugins::Start(root / "stress");
    ASSERT_EQ(plugins::Report().size(), 32u);
    EXPECT_FALSE(plugins::StateRequested());
    plugins::Enter(true);
    ASSERT_TRUE(plugins::StateRequested());
    for (int tick = 1; tick <= 120; ++tick) {
        plugins::BeginTick();
        u.money = tick;
        plugins::PublishState(*save, *scene, false, false);
        plugins::PublishState(*save, *scene, false, false);
        EXPECT_FALSE(plugins::PendingRewards());
    }
    plugins::Retire();
    EXPECT_FALSE(plugins::StateRequested());
    plugins::Leave();
    for (const auto &status : plugins::Report()) {
        EXPECT_TRUE(status.loaded) << status.id << " " << status.detail;
    }
}
} // namespace
