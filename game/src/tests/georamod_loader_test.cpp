#include "georamod_loader.hpp"
#include "platform/input.hpp"
#include "platform/gameplay_balance.hpp"
#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <fstream>
using namespace desktop_ui::loader;

TEST(GeoraModLoader, PanelsAndHitTargetsUseTheSameBounds) {
    for (int width : {512,614,683,896,1365}) {
        dc2::ui::Rect screen{256-width/2,0,width,480};
        auto l=Arrange(screen);
        auto check=[](auto b,auto r) {
            EXPECT_TRUE(b.Contains(r.x,r.y));
            EXPECT_TRUE(b.Contains(r.Right()-1,r.Bottom()-1));
            EXPECT_FALSE(r.Contains(r.Right(),r.y));
        };
        for(auto b:{l.banner,l.list,l.info,l.config,l.footer,l.apply,l.search,l.filter}) check(screen,b);
        for(auto r:l.entries) check(l.list,r);
        for(auto r:l.fields) check(l.config,r);
        for(auto r:l.actions) check(l.info,r);
        EXPECT_LE(l.tabs[4].Right(),l.search.x);
        EXPECT_LT(l.list.Right(),l.info.x);
        EXPECT_LT(l.info.Right(),l.config.x);
        EXPECT_LE(l.fields[4].Bottom(),l.reset.y);
        EXPECT_LT(l.reset.Bottom(),l.save.y);
        EXPECT_LT(l.config.Bottom(),l.footer.y);
    }
}

TEST(GeoraModLoader, SearchUsesHostKeyboardEvents) {
    InputSetTextEntry(true);
    std::string text;
    auto press=[](SDL_Scancode key) {
        SDL_Event e{};
        e.type=SDL_EVENT_KEY_DOWN;
        e.key.scancode=key;
        e.key.down=true;
        InputHandleEvent(e);
        e.type=SDL_EVENT_KEY_UP;
        e.key.down=false;
        InputHandleEvent(e);
    };
    for (auto key:{SDL_SCANCODE_F,SDL_SCANCODE_I,SDL_SCANCODE_X,SDL_SCANCODE_BACKSPACE,SDL_SCANCODE_S,SDL_SCANCODE_H})
        press(key);
    EXPECT_FALSE(ReadSearch(text));
    EXPECT_EQ(text,"fish");
    press(SDL_SCANCODE_DELETE);
    press(SDL_SCANCODE_RETURN);
    EXPECT_TRUE(ReadSearch(text));
    EXPECT_TRUE(text.empty());
    InputSetTextEntry(false);
}

TEST(GeoraModLoader, PublicManifestsRoundTripAllPresets) {
    auto root=std::getenv("DC2_GAME_SRC");
    if (!root) GTEST_SKIP();
    auto packages=std::filesystem::path(root).parent_path()/"official-mods";
    int count=0;
    for (const auto &entry:std::filesystem::directory_iterator(packages)) {
        auto doc=nlohmann::json::parse(std::ifstream(entry.path()/"chronicle.gameplay.json"));
        auto pkg=balance::ParsePackage(doc,"community-copy",{});
        EXPECT_FALSE(pkg.bundled);
        EXPECT_FALSE(pkg.id.empty());
        EXPECT_EQ(balance::Controls(pkg).size(),pkg.rules.size());
        ++count;
    }
    EXPECT_GE(count,16);
}
