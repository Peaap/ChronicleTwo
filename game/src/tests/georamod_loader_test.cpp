#include "georamod_loader.hpp"
#include "platform/mod_catalog.hpp"
#include "platform/input.hpp"
#include "platform/gameplay_balance.hpp"
#include <SDL3/SDL.h>
#include <gtest/gtest.h>
#include <fstream>
using namespace desktop_ui::loader;

TEST(GeoraModLoader, CatalogValidatesNamesSizesAndMetadataBeforeDownloading) {
    using nlohmann::json;
    const json listing={{"metadata",{{"id","test.sample"},{"name","Sample"},{"version","1.0"},
        {"author","Tester"},{"description","Test rule"}}},{"published",1},{"size",400},{"sha256",std::string(64,'a')}};
    json doc={{"schema_version",1},{"packages",json::array({listing})}};
    auto rows=dc2::catalog::Parse(doc);
    ASSERT_EQ(rows.size(),1u);
    EXPECT_EQ(rows[0].package.source,"gm-test.sample");
    EXPECT_FALSE(rows[0].package.enabled);
    for (auto invalid:{json{{"size",-1}},json{{"size",33554433}},json{{"published",0}},
                      json{{"metadata",{{"id","../other"}}}},json{{"sha256","http://example.org/"}}}) {
        auto bad=doc;
        bad["packages"][0].merge_patch(invalid);
        EXPECT_ANY_THROW(dc2::catalog::Parse(bad));
    }
    doc["packages"].push_back(listing);
    EXPECT_ANY_THROW(dc2::catalog::Parse(doc));
}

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
        EXPECT_EQ(std::size(l.tabs),4u);
        for (auto card:l.cards) {
            check(screen,card);
            EXPECT_LT(l.period.Bottom(),card.y);
            EXPECT_LT(card.Bottom(),l.footer.y);
        }
        EXPECT_LT(l.sorts[3].Right(),l.period.x);
        EXPECT_LT(l.sorts[3].Right(),l.available.x);
        EXPECT_LT(l.available.Right(),l.refresh.x);
        EXPECT_LT(l.refresh.Right(),l.period.x);
        check(screen,l.dialog);
        check(l.dialog,l.install);
        check(l.dialog,l.cancel);
        EXPECT_LT(l.install.Right(),l.cancel.x);
        EXPECT_LT(l.cards[3].Bottom(),l.cards[4].y);
        for (int i=1;i<Layout::columns;++i) EXPECT_LT(l.cards[i-1].Right(),l.cards[i].x);
        EXPECT_LT(l.utility.Right(),l.preset.x);
        EXPECT_LT(l.preset.Right(),l.back.x);
        EXPECT_LE(l.tabs[Browser].Right(),l.search.x);
        EXPECT_LE(l.credit.Bottom(),l.search.y);
        EXPECT_GE(l.credit.x,l.banner.x+l.banner.w/2+110);
        check(l.banner,l.credit);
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
