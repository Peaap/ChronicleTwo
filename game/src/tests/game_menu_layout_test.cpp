#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

#include "platform_fixture.hpp"
#include "title.hpp"
#include "ui/menu_layout.hpp"
#include "menu_mouse_make.hpp"
#include "ui/item_picker.hpp"
#include "ui/home_layout.hpp"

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

TEST_F(GameMenuLayout, HomeAnchorsAndHitBoundsFollowTheVisibleViewport) {
    using namespace dc2::ui;
    for (int width : {614, 683, 896, 1365}) {
        const Rect viewport{256 - width / 2, 0, width, 480};
        const auto main = LayoutHome(viewport, HomePanel::Main, 8);
        const auto info = LayoutHome(viewport, HomePanel::Information, 1).rows[0];
        EXPECT_LT(info.Right(), 256);
        EXPECT_GT(info.x - viewport.x, 38);
        EXPECT_EQ(info.Bottom(), 450);
        int previous = 0;
        for (auto row : main.rows) {
            EXPECT_GT(row.x, 256);
            EXPECT_EQ(row.Right(), viewport.Right() - width / 18);
            EXPECT_GT(row.y, previous);
            EXPECT_TRUE(row.Contains(row.x, row.y));
            EXPECT_FALSE(row.Contains(row.Right(), row.Bottom() - 1));
            previous = row.Bottom();
        }
        EXPECT_LT(previous, viewport.Bottom() - 48);
        const auto dialog = LayoutHome(viewport, HomePanel::Dialog, 2);
        EXPECT_LT(dialog.rows[0].Right(), dialog.rows[1].x);
        EXPECT_LT(dialog.heading.Bottom(), dialog.rows[0].y);
    }
}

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

TEST_F(GameMenuLayout, WorkshopPanesAndAlbumHitTargetsDoNotOverlap) {
    using namespace dc2::ui;
    ASSERT_NE(SDL_GetBasePath(), nullptr);
    ASSERT_TRUE(LoadMenuLayout(std::filesystem::path(SDL_GetBasePath()) / "ui" / "game-menus.json"));
    const auto cards = MenuBounds("invention", "cards");
    const auto bag = MenuBounds("invention", "materials");
    const auto ideas = MenuBounds("invention", "ideas");
    const auto album = MenuBounds("invention", "album_button");
    EXPECT_EQ(cards.h, menumouse::kCardPitch * menumouse::kCardRows);
    EXPECT_GT(cards.w, 180);
    EXPECT_LT(cards.Right(), bag.x);
    EXPECT_GE(bag.h, picker::rows * 20);
    EXPECT_LT(bag.Bottom(), 343);
    EXPECT_EQ(ideas.h, 9 * 26);
    EXPECT_GT(album.w, 60);
    EXPECT_LT(album.Bottom(), ideas.y);
    EXPECT_LT(ideas.Bottom(), 384);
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
