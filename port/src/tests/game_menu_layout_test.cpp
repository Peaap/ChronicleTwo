#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "platform_fixture.hpp"
#include "title.hpp"
#include "ui/menu_layout.hpp"

#ifdef KZ_PORT_RASTER_ONLY
#include <SDL3/SDL_filesystem.h>
namespace {
class GameMenuLayout : public ::testing::Test {
protected:
    std::filesystem::path file = std::filesystem::temp_directory_path() /
                                 ("dc2-yoga-" + std::to_string(dc::test::ProcessId()) + ".json");

    bool Load(const char *json) {
        std::ofstream(file) << json;
        return dc2::ui::LoadMenuLayout(file);
    }

    void TearDown() override {
        dc2::ui::ResetMenuLayout();
        std::filesystem::remove(file);
    }
};

TEST_F(GameMenuLayout, FlexRowCanSwapEquipmentAndBagUsingOnlyJson) {
    ASSERT_TRUE(Load(R"({"version":1,"screens":{"item":{"direction":"row","gap":8,"children":[
        {"id":"bag","width":270,"marginTop":24},{"id":"panel","screen":"equipment","width":226}
    ]}}})"));
    EXPECT_EQ(dc2::ui::MenuOffset("item", "bag").x, -226);
    EXPECT_EQ(dc2::ui::MenuOffset("item", "bag").y, 0);
    EXPECT_EQ(dc2::ui::MenuOffset("equipment", "panel").x, 278);
    EXPECT_EQ(dc2::ui::MenuOffset("shop", "goods").x, 0);
}

TEST_F(GameMenuLayout, PackagedLayoutLoadsAndPreservesStockBagPosition) {
    const auto* base = SDL_GetBasePath();
    ASSERT_NE(base, nullptr);
    ASSERT_TRUE(dc2::ui::LoadMenuLayout(std::filesystem::path(base) / "ui" / "game-menus.json"));
    const auto bag = dc2::ui::MenuOffset("item", "bag");
    EXPECT_EQ(bag.x, 0);
    EXPECT_EQ(bag.y, 0);
}

TEST_F(GameMenuLayout, BadReplacementKeepsPreviousTitleButtonBounds) {
    ASSERT_TRUE(Load(R"({"version":1,"screens":{"title":{"padding":8,"children":[{"id":"buttons"}]}}})"));
    const TitleMenuLayout title{false, true};
    auto                  row = title.Row(512, 2);
    EXPECT_EQ(row.x, (512 - title.Width) / 2 + 8);
    EXPECT_EQ(row.y, 224);
    EXPECT_FALSE(Load(R"({"version":1,"screens":{"title":{"children":[{"id":"buttons"},{"id":"buttons"}]}}})"));
    EXPECT_FALSE(Load(R"({"version":1,"screens":{"title":{"children":[{"id":"typo"}]}}})"));
    EXPECT_FALSE(Load(R"({"version":2,"screens":{}})"));
    EXPECT_EQ(title.Row(512, 2).x, row.x);
    EXPECT_EQ(title.Row(512, 2).y, row.y);
}
} // namespace
#endif
