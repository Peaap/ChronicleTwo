#include "platform/discord_presence.hpp"
#include <gtest/gtest.h>
#include <fstream>
#ifdef CT_DISCORD_SDK
#include "platform/discord_sdk.hpp"
#endif
#include <windows.h>

namespace {
struct DiscordPresence : testing::Test {
    std::string name = "ct-presence-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64());
    std::filesystem::path profile = std::filesystem::temp_directory_path() / name;

    void SetUp() override { ASSERT_TRUE(std::filesystem::create_directory(profile)); }
    void TearDown() override {
        discord_presence::Stop();
        std::filesystem::remove(profile / "launcher.json");
        std::filesystem::remove(profile);
    }

};

TEST_F(DiscordPresence, Location) {
    using discord_presence::Dungeon;
    EXPECT_EQ(Dungeon(0, 1, false), "Underground Channel · Floor 1");
    EXPECT_EQ(Dungeon(1, 13, true), "Rainbow Butterfly Wood · Floor 13 · Back room");
    EXPECT_EQ(Dungeon(5, 3, false), "Moon Flower Palace · Floor 3");
    EXPECT_EQ(Dungeon(6, 9, false), "Zelmite Mine · Floor 9");
    EXPECT_EQ(Dungeon(-1, 1, false), "Exploring a dungeon");
    EXPECT_EQ(Dungeon(7, 1, false), "Exploring a dungeon");
}

TEST_F(DiscordPresence, Artwork) {
    using namespace discord_presence;
    int stage = 0;
    for (auto key : {"channel", "butterfly", "canyon", "cave", "gundor", "palace", "zelmite"})
        EXPECT_EQ(DungeonArt(stage++), key);
    EXPECT_TRUE(DungeonArt(-1).empty());
    EXPECT_TRUE(DungeonArt(7).empty());
    EXPECT_EQ(MapArt(17, 0), "brinks");
    EXPECT_EQ(MapArt(18, 0), "blackstone");
    EXPECT_EQ(MapArt(23, 0), "blackstone");
    EXPECT_EQ(MapArt(27, 1), "brinks");
    EXPECT_EQ(MapArt(0, 2), "sindain");
    EXPECT_EQ(MapArt(1, 3), "valley");
    EXPECT_EQ(MapArt(2, 4), "veniccio");
    EXPECT_EQ(MapArt(3, 5), "heim");
    EXPECT_EQ(MapArt(4, 7), "palace");
    EXPECT_EQ(MapArt(25, 2), "jurak");
    EXPECT_EQ(MapArt(26, 3), "temple");
    EXPECT_EQ(MapArt(82, 4), "luna");
    EXPECT_EQ(MapArt(90, 4), "shigura");
    EXPECT_EQ(MapArt(102, 5), "workshop");
    EXPECT_EQ(MapArt(103, 6), "kazarov");
    EXPECT_EQ(MapArt(104, 0), "paznos");
    EXPECT_EQ(MapArt(120, 0), "ixion");
    EXPECT_EQ(MapArt(143, 0), "workshop");
    EXPECT_EQ(MapArt(159, 0), "luna");
    EXPECT_TRUE(MapArt(-1, -1).empty());
}

TEST_F(DiscordPresence, RequiresOptIn) {
    for (auto text : {"{}", "{", R"({"discord_enabled":false})", R"({"discord_enabled":"true"})"}) {
        std::ofstream(profile / "launcher.json") << text;
        EXPECT_FALSE(discord_presence::Start(profile));
        EXPECT_FALSE(discord_presence::Due());
    }
}

#ifdef CT_DISCORD_SDK
TEST_F(DiscordPresence, SdkActivity) {
    using namespace discord_presence;
    SocialSdk sdk;
    ASSERT_TRUE(sdk.Load());
#define GET(fn) auto fn = std::bit_cast<decltype(&Discord_##fn)>(GetProcAddress(sdk.module, "Discord_" #fn)); ASSERT_NE(fn, nullptr)
    GET(Free);
    GET(Activity_Details);
    GET(Activity_State);
    GET(Activity_Timestamps);
    GET(ActivityTimestamps_Start);
    GET(Activity_Assets);
    GET(ActivityAssets_LargeImage);
    GET(ActivityAssets_LargeText);
    GET(ActivityAssets_SmallImage);
    GET(ActivityAssets_SmallText);
#undef GET
    auto read = [&](auto fn, auto *obj) {
        Discord_String value{};
        if (!fn(obj, &value)) return std::string{};
        std::string text(reinterpret_cast<char *>(value.ptr), value.size);
        Free(value.ptr);
        return text;
    };
    const char *keys[] = {"max", "monica", "ridepod"};
    const char *names[] = {"Max", "Monica", "Ridepod"};
    for (int actor : {-1, 0, 1, 2, 3}) {
        Status status{Dungeon(1, 13, true), "Exploring", DungeonArt(1), actor};
        Discord_Activity activity{};
        sdk.Activity_Init(&activity);
        sdk.Fill(activity, status, 1798270681751ULL);
        EXPECT_EQ(read(Activity_Details, &activity), status.details);
        EXPECT_EQ(read(Activity_State, &activity), status.state);
        Discord_ActivityTimestamps time{};
        ASSERT_TRUE(Activity_Timestamps(&activity, &time));
        EXPECT_EQ(ActivityTimestamps_Start(&time), 1798270681751ULL);
        sdk.ActivityTimestamps_Drop(&time);
        Discord_ActivityAssets assets{};
        ASSERT_TRUE(Activity_Assets(&activity, &assets));
        EXPECT_EQ(read(ActivityAssets_LargeImage, &assets), "butterfly");
        EXPECT_EQ(read(ActivityAssets_LargeText, &assets), status.details);
        EXPECT_EQ(read(ActivityAssets_SmallImage, &assets), actor >= 0 && actor < 3 ? keys[actor] : "");
        EXPECT_EQ(read(ActivityAssets_SmallText, &assets), actor >= 0 && actor < 3 ? names[actor] : "");
        sdk.ActivityAssets_Drop(&assets);
        sdk.Activity_Drop(&activity);
    }
    FreeLibrary(sdk.module);
}

TEST_F(DiscordPresence, OptInAndShutdown) {
    std::ofstream(profile / "launcher.json") << R"({"discord_enabled":true})";
    ASSERT_TRUE(discord_presence::Start(profile));
    EXPECT_FALSE(discord_presence::Start(profile));
    EXPECT_TRUE(discord_presence::Due());
    EXPECT_FALSE(discord_presence::Due());
    discord_presence::Stop();
    EXPECT_FALSE(discord_presence::Due());
}
#endif
}
