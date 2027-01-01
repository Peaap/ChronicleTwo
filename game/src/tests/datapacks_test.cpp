#include "platform/georamod_rules.hpp"
#include "platform/gameplay_balance.hpp"
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include "platform/archive_mount.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "button_glyphs.hpp"
#include "platform/datapacks.hpp"
#include "crash/mod_snapshot.hpp"
#include "platform/pack_manager.hpp"
#include "platform/profile_document.hpp"
#include "platform/gameplay_definitions.hpp"
#include "platform/asset_catalog.hpp"
#include "platform/mod_api.hpp"
#include "save_json.hpp"
#include "platform/jobs.hpp"
#include "platform/paths.hpp"
#include "platform/settings.hpp"

namespace {

void WritePng(const std::filesystem::path &path, uint32_t width, uint32_t height,
              const std::vector<uint8_t> &rgba, bool rgb = false) {
    auto big = [](std::vector<uint8_t> &out, uint32_t value) {
        out.push_back(static_cast<uint8_t>(value >> 24));
        out.push_back(static_cast<uint8_t>(value >> 16));
        out.push_back(static_cast<uint8_t>(value >> 8));
        out.push_back(static_cast<uint8_t>(value));
    };
    auto chunk = [&big](std::vector<uint8_t> &out, const char *name, const std::vector<uint8_t> &payload) {
        big(out, static_cast<uint32_t>(payload.size()));
        const size_t first = out.size();
        out.insert(out.end(), name, name + 4);
        out.insert(out.end(), payload.begin(), payload.end());
        uint32_t crc = ~uint32_t{0};
        for (size_t i = first; i < out.size(); ++i) {
            crc ^= out[i];
            for (int bit = 0; bit < 8; ++bit) {
                crc = (crc >> 1) ^ (crc & 1 ? 0xEDB88320u : 0);
            }
        }
        big(out, ~crc);
    };
    std::vector<uint8_t> raw;
    for (uint32_t y = 0; y < height; ++y) {
        raw.push_back(0);
        for (uint32_t x = 0; x < width; ++x) {
            const auto offset = (static_cast<size_t>(y) * width + x) * 4;
            raw.insert(raw.end(), rgba.begin() + offset, rgba.begin() + offset + (rgb ? 3 : 4));
        }
    }
    std::vector<uint8_t> compressed{0x78, 0x01};
    for (size_t pos = 0; pos < raw.size();) {
        const size_t count = std::min<size_t>(raw.size() - pos, 65535);
        compressed.push_back(pos + count == raw.size() ? 1 : 0);
        compressed.push_back(static_cast<uint8_t>(count));
        compressed.push_back(static_cast<uint8_t>(count >> 8));
        compressed.push_back(static_cast<uint8_t>(~count));
        compressed.push_back(static_cast<uint8_t>(~count >> 8));
        compressed.insert(compressed.end(), raw.begin() + pos, raw.begin() + pos + count);
        pos += count;
    }
    uint32_t a = 1;
    uint32_t b = 0;
    for (uint8_t value : raw) {
        a = (a + value) % 65521;
        b = (b + a) % 65521;
    }
    big(compressed, (b << 16) | a);
    std::vector<uint8_t> png{137, 80, 78, 71, 13, 10, 26, 10};
    std::vector<uint8_t> header;
    big(header, width);
    big(header, height);
    header.insert(header.end(), {8, static_cast<uint8_t>(rgb ? 2 : 6), 0, 0, 0});
    chunk(png, "IHDR", header);
    chunk(png, "IDAT", compressed);
    chunk(png, "IEND", {});
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char *>(png.data()), static_cast<std::streamsize>(png.size()));
    ASSERT_TRUE(file.good());
}

class DatapacksTest : public ::testing::Test {
protected:
    std::filesystem::path  directory = std::filesystem::temp_directory_path() /
                                       ("ct_datapacks_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::path  retail = directory / "data";
    texture_catalog::Entry entry;

    void SetUp() override {
        std::filesystem::create_directories(retail);
        entry.type = "texture";
        entry.name = "color";
        entry.bpp = 32;
        entry.width = 3;
        entry.height = 2;
        entry.variants.push_back({
            .selector = "color", .levels = {{.path = "textures/base.png", .file = vfs::HostFile(retail / "textures/base.png")}, {.path = "textures/mip.png", .file = vfs::HostFile(retail / "textures/mip.png")}}
        });
        Png(retail / "textures/base.png", 3, 2, 20);
        Png(retail / "textures/mip.png", 1, 1, 30);
    }

    void TearDown() override {
        datapacks::Clear();
        std::error_code error;
        std::filesystem::remove_all(directory, error);
    }

    static void Png(const std::filesystem::path &path, uint32_t width, uint32_t height, uint8_t color, bool rgb = false) {
        std::filesystem::create_directories(path.parent_path());
        std::vector<uint8_t> pixels(static_cast<std::size_t>(width) * height * 4, color);
        for (std::size_t i = 3; i < pixels.size(); i += 4) {
            pixels[i] = 255;
        }
        WritePng(path, width, height, pixels, rgb);
    }

    std::filesystem::path Pack(const std::string &name, const std::string &file = "textures/base.png") {
        return directory / "GeoraMod" / std::filesystem::path(std::u8string(name.begin(), name.end())) / file;
    }

    void Config(const std::string &text) {
        std::filesystem::create_directories(directory / "GeoraMod");
        std::ofstream(directory / "GeoraMod/mods.json") << text;
        datapacks::Load(retail);
    }

    datapacks::DecodedTexture Decode() {
        datapacks::DecodedTexture result;
        std::string               error;
        EXPECT_TRUE(datapacks::Decode(entry, 0, result, error)) << error;
        return result;
    }
};

TEST_F(DatapacksTest, GameplayOwnsItsArtAndMoviePacksAreAssets) {
    using namespace datapacks::manager;
    Png(Pack("rules"),3,2,80);
    std::ofstream(Pack("rules","chronicle.mod.json")) << R"({"id":"demo.rules","version":1,"event":"floor"})";
    Png(Pack("art"),3,2,90);
    std::filesystem::create_directories(Pack("film","movie"));
    std::ofstream(Pack("film","movie/intro.mp4")) << "sample";
    Config(R"({"schema_version":1,"load_order":["art","rules"]})");
    const std::atomic_bool cancel{false};
    const auto rows = Browse(Discover(directory / "GeoraMod"),cancel);
    ASSERT_EQ(rows.size(),3u);
    EXPECT_FALSE(rows[0].asset_pack);
    EXPECT_EQ(rows[0].textures,1u);
    EXPECT_TRUE(rows[1].asset_pack);
    EXPECT_TRUE(rows[2].asset_pack);
    EXPECT_FALSE(rows[2].package.enabled);
}

TEST_F(DatapacksTest, TextureDirectorySharesOrderAndRejectsAmbiguousNames) {
    using namespace datapacks::manager;
    const auto dir = directory / "GeoraMod";
    const auto textures = directory / "TexturePacks";
    Png(Pack("regular"), 3, 2, 70);
    Png(textures / "HD/textures/base.png", 3, 2, 90);
    Png(textures / "HD/preview.png", 160, 90, 85);
    Png(Pack("regular","preview.png"), 4097, 1, 95);
    Config(R"({"schema_version":1,"load_order":["regular"]})");
    auto draft = Discover(dir);
    ASSERT_EQ(draft.disabled, Order{"HD"});
    const auto catalog = Browse(draft,std::atomic_bool{false});
    ASSERT_EQ(catalog.size(),2u);
    EXPECT_GT(catalog[0].modified,0);
    EXPECT_TRUE(Preview(catalog[0].cover,true).rgba.empty());
    EXPECT_EQ(Preview(catalog[1].cover,true).width,160u);
    EXPECT_EQ(catalog[1].textures,1u);
    draft.Toggle(1);
    draft.Move(1, -1);
    const std::atomic_bool cancel{false};
    auto review = Validate(draft, datapacks::Base(), cancel);
    ASSERT_TRUE(review.errors.empty());
    EXPECT_EQ(review.textures, 2u);
    Save(draft, review);
    datapacks::Load(retail);
    EXPECT_EQ(Decode().levels[0][0], 90);
    EXPECT_FALSE(std::filesystem::exists(textures / "mods.json"));
    Png(Pack("HD"), 3, 2, 100);
    EXPECT_FALSE(Validate(Discover(dir), datapacks::Base(), cancel).errors.empty());
    datapacks::Load(retail);
    EXPECT_EQ(Decode().levels[0][0], 70);
}

TEST_F(DatapacksTest, NativeReviewRejectsBrokenPacksAndRecoversWithoutTouchingLiveMounts) {
    using namespace datapacks::manager;
    const auto dir = directory / "GeoraMod";
    Png(Pack("good"), 3, 2, 89);
    Png(Pack("corrupt"), 3, 2, 99);
    std::ofstream(Pack("corrupt")) << "not PNG";
    std::ofstream(dir / "bad.zip") << "not ZIP";
    Config(R"({"schema_version":1,"load_order":["good","bad","missing","corrupt"],"future":5})");
    auto draft = Discover(dir);
    std::atomic_bool cancel{false};
    auto review = Validate(draft, datapacks::Base(), cancel);
    EXPECT_EQ(review.errors.size(), 3u);
    EXPECT_THROW(Save(draft, review), std::runtime_error);
    EXPECT_EQ(Decode().levels[0][0], 89);
    draft.DisableAll();
    cancel = true;
    EXPECT_THROW(Save(draft, Validate(draft, datapacks::Base(), cancel)), std::runtime_error);
    cancel = false;
    Save(draft, Validate(draft, datapacks::Base(), cancel));
    EXPECT_EQ(Decode().levels[0][0], 89);
    EXPECT_TRUE(ReadOrder(dir).empty());
    EXPECT_EQ(dc2::profile::ReadObject(dir / "mods.json")->at("future"), 5);
    datapacks::Load(retail);
    EXPECT_EQ(Decode().levels[0][0], 20);
}

TEST_F(DatapacksTest, LegacyImportRequiresConsentAndNeverReplacesGeoraMod) {
    using namespace datapacks::manager;
    const auto legacy = directory / "datapacks";
    const auto target = directory / "GeoraMod";
    Png(legacy / "sample/textures/base.png", 3, 2, 88);
    std::ofstream(legacy / "datapacks.json") << R"({"schema_version":1,"load_order":["sample"]})";
    std::ofstream(legacy / "native-plugins.json") << "{}";
    datapacks::Load(retail);
    EXPECT_FALSE(std::filesystem::exists(target));
    std::atomic_bool cancel{true};
    EXPECT_THROW(ImportLegacy(target, cancel), std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(target));
    cancel = false;
    ImportLegacy(target, cancel);
    EXPECT_FALSE(std::filesystem::exists(target / "native-plugins.json"));
    EXPECT_TRUE(std::filesystem::exists(legacy / "sample/textures/base.png"));
    Png(legacy / "sample/textures/base.png", 3, 2, 99);
    EXPECT_THROW(ImportLegacy(target, cancel), std::runtime_error);
    datapacks::Load(retail);
    EXPECT_EQ(Decode().levels[0][0], 88);
}

TEST_F(DatapacksTest, NativeReviewChecksModDependenciesWithoutPublishing) {
    using namespace datapacks::manager;
    Png(Pack("a"), 3, 2, 55);
    Png(Pack("b"), 3, 2, 100);
    std::ofstream(Pack("a","chronicle.mod.json"))
        << R"({"api":1,"id":"a","version":1,"capability":"event_counter","event":"floor_clear","counter":"clears"})";
    std::ofstream(Pack("b","chronicle.mod.json"))
        << R"({"api":1,"id":"b","version":1,"requires":{"a":1},"capability":"event_counter","event":"floor_clear","counter":"clears"})";
    Config(R"({"schema_version":1,"load_order":[]})");
    auto draft = Discover(directory / "GeoraMod");
    draft.Toggle(0);
    draft.Toggle(1);
    std::atomic_bool cancel{false};
    auto bad = Validate(draft, datapacks::Base(), cancel);
    ASSERT_EQ(bad.errors.size(), 1u);
    EXPECT_NE(bad.errors.front().find("dependency a"), std::string::npos);
    ASSERT_EQ(bad.dependencies.size(), 1u);
    EXPECT_EQ(bad.dependencies.front().summary, "Move provider below this mod");
    draft.Move(1, -1);
    auto good = Validate(draft, datapacks::Base(), cancel);
    EXPECT_TRUE(good.errors.empty());
    ASSERT_EQ(good.conflicts.size(), 1u);
    EXPECT_EQ(good.conflicts[0].winner, "b");
    ASSERT_EQ(good.dependencies.size(), 1u);
    EXPECT_EQ(good.dependencies.front().summary, "Ready");
    ASSERT_EQ(good.assets.size(), 2u);
    for (const auto &asset : good.assets) {
        const auto preview = Preview(asset.file);
        EXPECT_EQ(preview.width, 3u);
        EXPECT_EQ(preview.height, 2u);
        ASSERT_EQ(preview.rgba.size(), 24u);
        EXPECT_EQ(preview.rgba.front(), asset.pack == "b" ? 100 : 55);
        const auto original = Preview(asset.original);
        ASSERT_EQ(original.rgba.size(), 24u);
        EXPECT_EQ(original.rgba.front(), 20);
    }
    EXPECT_TRUE(dc2::mods::modules.empty());
    draft.Toggle(0);
    EXPECT_THROW(Save(draft, good), std::runtime_error);
    draft.Toggle(1);
    draft.Move(1, -1);
    Save(draft, good);
    datapacks::Load(retail);
    EXPECT_EQ(dc2::mods::modules.size(), 2u);
    EXPECT_EQ(Decode().levels[0][0], 100);
}

TEST_F(DatapacksTest, NativeReviewProtectsMalformedAndExternallyChangedOrders) {
    using namespace datapacks::manager;
    const auto dir = directory / "GeoraMod";
    Png(Pack("one"), 3, 2, 30);
    Config("{");
    EXPECT_THROW(Discover(dir), std::runtime_error);
    EXPECT_EQ(std::filesystem::file_size(dir / "mods.json"), 1u);
    Config(R"({"schema_version":1,"load_order":[]})");
    auto draft = Discover(dir);
    draft.Toggle(0);
    Config(R"({"schema_version":1,"load_order":["other"]})");
    std::atomic_bool cancel{false};
    EXPECT_THROW(Save(draft, Validate(draft, datapacks::Base(), cancel)), std::runtime_error);
    EXPECT_EQ(ReadOrder(dir), Order{"other"});
}

TEST_F(DatapacksTest, NativeReviewDetectsChangedFilesAndMalformedOverrides) {
    using namespace datapacks::manager;
    Png(Pack("one"), 3, 2, 30);
    Config(R"({"schema_version":1,"load_order":[]})");
    auto draft = Discover(directory / "GeoraMod");
    draft.Toggle(0);
    std::atomic_bool cancel{false};
    const auto old = Validate(draft, datapacks::Base(), cancel);
    ASSERT_TRUE(old.complete && old.errors.empty());
    std::filesystem::remove(Pack("one"));
    std::ofstream(Pack("one", "model.gltf")) << "{";
    EXPECT_THROW(Save(draft, old), std::runtime_error);
    const auto invalid = Validate(draft, datapacks::Base(), cancel);
    EXPECT_EQ(invalid.errors.size(), 1u);
    EXPECT_THROW(Save(draft, invalid), std::runtime_error);
    EXPECT_TRUE(ReadOrder(draft.directory).empty());
}

TEST_F(DatapacksTest, NativeReviewRecognizesNewModelTexturesOnlyInTheirOwnPack) {
    using namespace datapacks::manager;
    const auto dir = directory / "GeoraMod";
    Png(Pack("actor", "textures/coat.png"), 4, 4, 45);
    Png(Pack("actor", "textures/unused.png"), 4, 4, 50);
    Png(Pack("actor"), 4, 4, 55); // Replaces a 3x2 retail texture.
    Png(Pack("other", "textures/coat.png"), 4, 4, 60);
    std::ofstream(Pack("actor", "actor.gltf")) << "{}";
    std::ofstream(Pack("actor", "actor.game.json")) << "{}";
    std::filesystem::create_directories(Pack("actor", "gameplay"));
    std::ofstream(Pack("actor", "gameplay/actor.character.json")) << "{}";
    std::ofstream(Pack("actor", "chronicle.assets.json")) << R"({"schema_version":1,"assets":[
        {"id":"coat","kind":"texture","path":"textures/coat.png","dependencies":[]},
        {"id":"unused","kind":"texture","path":"textures/unused.png","dependencies":[]},
        {"id":"base","kind":"texture","path":"textures/base.png","dependencies":[]},
        {"id":"game","kind":"data","path":"actor.game.json","dependencies":[]},
        {"id":"character","kind":"data","path":"gameplay/actor.character.json","dependencies":[]},
        {"id":"actor","kind":"npc","path":"actor.gltf","dependencies":["coat","base","game","character"]}
    ]})";
    Config(R"({"schema_version":1,"load_order":["actor","other"]})");
    std::atomic_bool cancel{false};
    const auto report = Validate(Discover(dir), datapacks::Base(), cancel);
    ASSERT_TRUE(report.complete && report.errors.empty());
    EXPECT_EQ(report.textures, 4u);
    EXPECT_EQ(report.conflicts.size(), 1u);
    const std::set<std::string> expected{
        "actor / textures/base.png - unusual scale, may fall back",
        "actor / textures/unused.png - no base PNG",
        "other / textures/coat.png - no base PNG"};
    EXPECT_EQ(std::set<std::string>(report.warnings.begin(), report.warnings.end()), expected);
    EXPECT_EQ(std::ranges::count_if(report.assets, [](const auto &asset) {
        return asset.summary.ends_with("Model texture");
    }), 1);
}

TEST_F(DatapacksTest, NativeReviewRejectsCorruptModelTextures) {
    using namespace datapacks::manager;
    Png(Pack("tree", "leaf.png"), 2, 2, 15);
    std::ofstream(Pack("tree", "tree.gltf")) << "{}";
    std::ofstream(Pack("tree", "chronicle.assets.json")) << R"({"schema_version":1,"assets":[
        {"id":"leaf","kind":"texture","path":"leaf.png","dependencies":[]},
        {"id":"tree","kind":"model","path":"tree.gltf","dependencies":["leaf"]}
    ]})";
    Config(R"({"schema_version":1,"load_order":["tree"]})");
    std::atomic_bool cancel{false};
    auto scan = [&] { return Validate(Discover(directory / "GeoraMod"), datapacks::Base(), cancel); };
    const auto valid = scan();
    ASSERT_TRUE(valid.complete && valid.errors.empty() && valid.warnings.empty());
    std::ofstream(Pack("tree", "leaf.png")) << "broken";
    const auto corrupt = scan();
    ASSERT_EQ(corrupt.errors.size(), 1u);
    EXPECT_NE(corrupt.errors.front().find("leaf.png"), std::string::npos);
}

TEST_F(DatapacksTest, NativeReviewCanScanInstalledCopies) {
    using namespace datapacks::manager;
    const auto *copy = std::getenv("DC2_R5_PACK_COPY");
    if (!copy) GTEST_SKIP();
    const auto dir = PathsFromUtf8(copy);
    datapacks::Load(dir / "data.zip");
    ASSERT_TRUE(datapacks::Base());
    auto draft = Discover(dir / "GeoraMod");
    std::atomic_bool cancel{false};
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) while (!draft.disabled.empty()) draft.Toggle(draft.priority.size());
        const auto review = Validate(draft, datapacks::Base(), cancel);
        std::fprintf(stderr, "pack scan: enabled=%zu files=%zu textures=%zu conflicts=%zu warnings=%zu errors=%zu\n",
                     draft.priority.size(), review.files, review.textures, review.conflicts.size(),
                     review.warnings.size(), review.errors.size());
        for (const auto &warning : review.warnings) std::fprintf(stderr, "pack advisory: %s\n", warning.c_str());
        for (const auto &error : review.errors) ADD_FAILURE() << error;
        ASSERT_TRUE(review.complete);
        ASSERT_GT(review.files, 0u);
    }
    EXPECT_EQ(ReadOrder(dir / "GeoraMod"), draft.original);
}

TEST_F(DatapacksTest, CatalogRejectsBrokenPacksWithoutLeakingOverridesOrIds) {
    auto add = [&](const char *folder, const char *id, const char *deps) {
        Png(Pack(folder), 3, 2, 80);
        std::ofstream(Pack(folder, "chronicle.assets.json"))
            << R"({"schema_version":1,"assets":[{"kind":"texture","path":"textures/base.png","id":")"
            << id << R"(","dependencies":)" << deps << "}]}";
    };
    add("bad", "broken", R"(["missing"])");
    add("cycle", "cycle", R"(["cycle"])");
    add("good", "demo.color", "[]");
    add("duplicate", "demo.color", "[]");
    add("absent", "gone", "[]");
    std::filesystem::remove(Pack("absent"));
    Config(R"({"schema_version":1,"load_order":["bad","cycle","absent","good","duplicate"]})");
    EXPECT_EQ(dc2::assets::Resolve("demo.color", "texture"), "textures/base.png");
    EXPECT_FALSE(dc2::assets::Resolve("demo.color", "npc"));
    EXPECT_FALSE(dc2::assets::Resolve("broken", "texture"));
    EXPECT_FALSE(dc2::assets::Resolve("gone", "texture"));
    EXPECT_FALSE(dc2::assets::Resolve("cycle", "texture"));
    EXPECT_EQ(datapacks::Candidates("textures/base.png").size(), 2u);
    Config(R"({"schema_version":1,"load_order":[]})");
    EXPECT_FALSE(dc2::assets::Resolve("demo.color", "texture"));
}

TEST_F(DatapacksTest, NativeModulesKeepIndependentCountersAndMissingSaveData) {
    using namespace dc2::mods;
    using dc2::events::Kind;
    auto manifest = [&](const char *id, const char *spec) {
        const auto path = Pack(id, "chronicle.mod.json");
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path) << spec;
    };
    manifest("a", R"({"api":1,"id":"tracker","version":1,"capability":"event_counter","event":"floor_clear","counter":"clears"})");
    manifest("b", R"({"api":1,"id":"hunts","version":1,"requires":{"tracker":1},"capability":"event_counter","event":"monster_defeated","counter":"kills"})");
    manifest("bad", R"({"api":2,"id":"invalid","version":1,"capability":"event_counter","event":"floor_clear","counter":"x"})");
    manifest("future", R"({"api":1,"id":"later","version":1,"requires":{"tracker":2},"capability":"event_counter","event":"floor_clear","counter":"x"})");
    Config(R"({"schema_version":1,"load_order":["b","bad","a","future"]})");
    ASSERT_EQ(modules.size(), 1u);
    std::string diagnostic;
    auto read = [&](std::string_view value) { diagnostic = value; };
    crash_detail::active_packs.Read(read);
    EXPECT_EQ(diagnostic, "tracker@1");
    EXPECT_FALSE(Counter("hunts"));
    Config(R"({"schema_version":1,"load_order":["a","b","bad","future","a"]})");
    ASSERT_EQ(modules.size(), 2u);
    crash_detail::active_packs.Read(read);
    EXPECT_EQ(diagnostic, "tracker@1, hunts@1");
    auto observe = [](const dc2::events::Event &e) noexcept { Observe(e); };
    dc2::events::Subscription listener(observe);
    dc2::events::Publish({.kind = Kind::FloorClear});
    dc2::events::Publish({.kind = Kind::MonsterDefeated});
    dc2::events::Publish({.kind = Kind::MonsterDefeated, .credited = true});
    EXPECT_EQ(Counter("tracker"), 1u);
    EXPECT_EQ(Counter("hunts"), 1u);

    auto save = std::make_unique<SaveDocument>();
    save->progress = Snapshot(R"({"other":true})");
    const auto text = SaveJsonWrite(*save);
    Config(R"({"schema_version":1,"load_order":["a"]})");
    auto copy = std::make_unique<SaveDocument>();
    ASSERT_EQ(SaveJsonRead(text, *copy), SaveJsonError::None);
    Restore(copy->progress);
    EXPECT_FALSE(Counter("hunts"));
    dc2::events::Publish({.kind = Kind::FloorClear});
    copy->progress = Snapshot(copy->progress);
    Config(R"({"schema_version":1,"load_order":["a","b"]})");
    ASSERT_EQ(SaveJsonRead(SaveJsonWrite(*copy), *save), SaveJsonError::None);
    Restore(save->progress);
    EXPECT_EQ(Counter("tracker"), 2u);
    EXPECT_EQ(Counter("hunts"), 1u);
    const std::string newer = R"({"mods":{"hunts":{"version":2,"data":{"kills":99}}}})";
    Restore(newer);
    EXPECT_FALSE(Counter("hunts"));
    EXPECT_NE(Snapshot(newer).find("\"kills\":99"), std::string::npos);
    Restore("{}");
    EXPECT_EQ(Counter("tracker"), 0u);
}

TEST_F(DatapacksTest, MissingConfigurationUsesPaddedRetailAndExplicitMips) {
    datapacks::Load(retail);
    const auto decoded = Decode();
    EXPECT_TRUE(decoded.replacements.empty());
    ASSERT_EQ(decoded.levels.size(), 2u);
    EXPECT_EQ(decoded.width, 4u);
    EXPECT_EQ(decoded.height, 2u);
    EXPECT_EQ(decoded.levels[0].size(), 32u);
    EXPECT_EQ(decoded.levels[0][0], 20);
    EXPECT_EQ(decoded.levels[0][12], 0);
    EXPECT_EQ(decoded.levels[0][15], 0);
    EXPECT_EQ(decoded.levels[1][0], 30);
    EXPECT_EQ(decoded.levels[1][4], 0);
    EXPECT_EQ(entry.width, 3);
    EXPECT_EQ(entry.height, 2);
}

TEST_F(DatapacksTest, CachedReplacementReportsActualFallbackSource) {
    Png(Pack("good"), 3, 2, 120);
    Png(Pack("broken"), 3, 2, 200);
    std::ofstream(Pack("broken"), std::ios::trunc) << "invalid PNG";
    Config(R"({"schema_version":1,"load_order":["good","broken"]})");
    for (int i = 0; i < 2; ++i) {
        const auto decoded = Decode();
        ASSERT_EQ(decoded.replacements.size(), 1u);
        EXPECT_EQ(decoded.replacements.front().pack, "good");
        EXPECT_EQ(decoded.replacements.front().path, "textures/base.png");
        EXPECT_EQ(decoded.levels[0][0], 120);
    }
}

TEST_F(DatapacksTest, LaterFoldersWinAndReorderingChangesWinner) {
    Png(Pack("First pack"), 3, 2, 80);
    Png(Pack("æ—¥æœ¬èªž pack"), 3, 2, 160);
    Config(R"({"schema_version":1,"load_order":["First pack","æ—¥æœ¬èªž pack"]})");
    EXPECT_EQ(Decode().levels[0][0], 160);
    Config(R"({"schema_version":1,"load_order":["æ—¥æœ¬èªž pack","First pack"]})");
    EXPECT_EQ(Decode().levels[0][0], 80);
    EXPECT_EQ(Decode().levels[1][0], 30);
}

TEST_F(DatapacksTest, CorruptAndInvalidScaleFallBackThroughLowerPacks) {
    Png(Pack("low"), 6, 4, 80);
    Png(Pack("high"), 9, 6, 160);
    Config(R"({"schema_version":1,"load_order":["low","high"]})");
    auto decoded = Decode();
    EXPECT_EQ(decoded.width, 8u);
    EXPECT_EQ(decoded.height, 4u);
    EXPECT_EQ(decoded.levels[0][0], 80);
    std::ofstream(Pack("high"), std::ios::binary | std::ios::trunc) << "corrupt";
    EXPECT_EQ(Decode().levels[0][0], 80);
    std::ofstream(Pack("low"), std::ios::binary | std::ios::trunc) << "corrupt";
    EXPECT_EQ(Decode().levels[0][0], 20);
}

TEST_F(DatapacksTest, UpscaleGeneratesMissingMipsAndAcceptsMatchingExplicitLevel) {
    Png(Pack("upscaled"), 6, 4, 80);
    Png(Pack("upscaled", "textures/mip.png"), 2, 2, 160);
    Config(R"({"schema_version":1,"load_order":["upscaled"]})");
    auto decoded = Decode();
    ASSERT_EQ(decoded.levels.size(), 2u);
    EXPECT_EQ(decoded.levels[1].size(), 4u * 2 * 4);
    EXPECT_EQ(decoded.levels[1][0], 80);
    Png(Pack("upscaled", "textures/mip.png"), 3, 2, 160);
    decoded = Decode();
    EXPECT_EQ(decoded.levels[1][0], 160);
    EXPECT_EQ(decoded.levels[1][12], 0);
}

TEST_F(DatapacksTest, ThinUpscaledTextureNeverExceedsPhysicalMipCanvas) {
    entry.width = 1;
    entry.height = 4;
    Png(retail / "textures/base.png", 1, 4, 20);
    Png(retail / "textures/mip.png", 1, 2, 30);
    Png(Pack("thin"), 2, 8, 80);
    Png(Pack("thin", "textures/mip.png"), 2, 4, 160);
    Config(R"({"schema_version":1,"load_order":["thin"]})");
    auto decoded = Decode();
    EXPECT_EQ(decoded.levels[1].size(), 1u * 4 * 4);
    EXPECT_EQ(decoded.levels[1][0], 80);
    Png(Pack("thin", "textures/mip.png"), 1, 4, 160);
    decoded = Decode();
    EXPECT_EQ(decoded.levels[1][0], 160);
}

TEST_F(DatapacksTest, OrdinaryRgbPngOverlayIsConvertedToRgba) {
    Png(Pack("rgb"), 3, 2, 80, true);
    Config(R"({"schema_version":1,"load_order":["rgb"]})");
    const auto decoded = Decode();
    EXPECT_EQ(decoded.levels[0][0], 80);
    EXPECT_EQ(decoded.levels[0][3], 255);
}

TEST_F(DatapacksTest, InvalidConfigurationDisablesAllPacks) {
    Png(Pack("valid"), 3, 2, 80);
    for (const auto *config : {
             R"({"schema_version":2,"load_order":["valid"]})",
             R"({"schema_version":1.0,"load_order":["valid"]})",
             R"({"schema_version":1,"load_order":["valid","../escape"]})",
             R"({"schema_version":1,"load_order":["valid","a/b"]})",
             R"({"schema_version":1,"load_order":["valid","C:escape"]})",
             R"({"schema_version":1,"load_order":["valid",""]})",
             R"({"schema_version":1,"load_order":["valid",false]})",
             "invalid JSON"}) {
        Config(R"({"schema_version":1,"load_order":["valid"]})");
        EXPECT_EQ(Decode().levels[0][0], 80);
        Config(config);
        EXPECT_EQ(Decode().levels[0][0], 20) << config;
    }
}

TEST_F(DatapacksTest, GenericOverridesIgnoreCaseAndRejectTraversal) {
    const auto path = Pack("files", "Chara/Hero.dat");
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << "replacement";
    Config(R"({"schema_version":1,"load_order":["files"]})");
    const auto resolved = datapacks::Resolve("chara/hero.DAT");
    ASSERT_TRUE(resolved);
    EXPECT_EQ(std::filesystem::weakly_canonical(*vfs::HostPath(*resolved)), std::filesystem::weakly_canonical(path));
    EXPECT_FALSE(datapacks::Resolve("../Chara/Hero.dat"));
    EXPECT_FALSE(datapacks::Resolve("/Chara/Hero.dat"));
    EXPECT_FALSE(datapacks::Resolve("C:Chara/Hero.dat"));
    datapacks::Clear();
    EXPECT_FALSE(datapacks::Resolve("chara/hero.dat"));
}

TEST_F(DatapacksTest, InvalidEntriesFailWithoutPartialOutput) {
    datapacks::Load(retail);
    datapacks::DecodedTexture decoded;
    std::string               error;
    EXPECT_FALSE(datapacks::Decode(entry, 1, decoded, error));
    EXPECT_FALSE(error.empty());
    entry.width = 0;
    EXPECT_FALSE(datapacks::Decode(entry, 0, decoded, error));
    EXPECT_TRUE(decoded.levels.empty());
    entry.width = 3;
    std::ofstream(retail / "textures/base.png", std::ios::binary | std::ios::trunc) << "corrupt";
    EXPECT_FALSE(datapacks::Decode(entry, 0, decoded, error));
    EXPECT_TRUE(decoded.levels.empty());
    EXPECT_EQ(decoded.width, 0u);
}

TEST_F(DatapacksTest, FourTimesUpscaleIsAcceptedAndNonuniformScaleFallsBack) {
    Png(Pack("large"), 12, 8, 80);
    Png(Pack("nonuniform"), 12, 4, 160);
    Config(R"({"schema_version":1,"load_order":["large","nonuniform"]})");
    const auto decoded = Decode();
    EXPECT_EQ(decoded.width, 16u);
    EXPECT_EQ(decoded.height, 8u);
    EXPECT_EQ(decoded.levels[0][0], 80);
    EXPECT_EQ(decoded.levels[1].size(), 8u * 4 * 4);
}

TEST_F(DatapacksTest, UnlistedAndMissingFoldersDoNotOverrideRetail) {
    Png(Pack("unlisted"), 3, 2, 80);
    Config(R"({"schema_version":1,"load_order":["missing"]})");
    EXPECT_EQ(Decode().levels[0][0], 20);
    Config(R"({"schema_version":1,"load_order":[]})");
    EXPECT_EQ(Decode().levels[0][0], 20);
}

TEST_F(DatapacksTest, OversizedPngHeaderFallsBackBeforePixelAllocation) {
    const auto path = Pack("oversized");
    Png(path, 3, 2, 80);
    {
        std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
        file.seekp(16);
        const unsigned char width[4] = {0, 0, 64, 1};
        file.write(reinterpret_cast<const char *>(width), 4);
    }
    Config(R"({"schema_version":1,"load_order":["oversized"]})");
    EXPECT_EQ(Decode().levels[0][0], 20);
}

TEST_F(DatapacksTest, SharedImageCacheRetainsIndependentPixelsAndClearsWithRoots) {
    int  calls = 0;
    auto provider = [&](datapacks::DecodedTexture &out, std::string &) {
        ++calls;
        out = {.levels = {{10, 20, 30, 255}}, .width = 1, .height = 1};
        return true;
    };
    datapacks::DecodedTexture first;
    datapacks::DecodedTexture second;
    std::string               error;
    ASSERT_TRUE(datapacks::DecodeCached("embedded-model:image:0", provider, first, error));
    first.levels[0][0] = 99;
    ASSERT_TRUE(datapacks::DecodeCached("embedded-model:image:0", provider, second, error));
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(second.levels[0][0], 10);
    datapacks::Load(retail);
    ASSERT_TRUE(datapacks::DecodeCached("embedded-model:image:0", provider, second, error));
    EXPECT_EQ(calls, 2);
}

TEST_F(DatapacksTest, ImageCacheKeysTrackMissingAndEditedHigherPriorityInputs) {
    const auto            replacement = retail / "replacement.png";
    std::vector<vfs::Ref> paths{vfs::HostFile(replacement), vfs::HostFile(retail / "textures/base.png")};
    const auto            original = datapacks::ImageDecodeKey("model:image:0:overlay", paths);
    std::ofstream(replacement) << "candidate";
    const auto created = datapacks::ImageDecodeKey("model:image:0:overlay", paths);
    EXPECT_NE(original, created);
    std::ofstream(replacement, std::ios::trunc) << "edited candidate";
    EXPECT_NE(created, datapacks::ImageDecodeKey("model:image:0:overlay", paths));
    EXPECT_NE(original, datapacks::ImageDecodeKey("model:image:1:overlay", paths));
    EXPECT_NE(original, datapacks::ImageDecodeKey("model:image:0:logical", paths));
}

TEST_F(DatapacksTest, ReadFileBytesReadsWholeFilesWithinTheLimit) {
    const auto path = directory / "bytes.bin";
    std::ofstream(path, std::ios::binary) << std::string("abc\0def", 7);
    std::vector<uint8_t> bytes{1, 2, 3};
    ASSERT_TRUE(datapacks::ReadFileBytes(path, bytes));
    EXPECT_EQ(bytes, (std::vector<uint8_t>{'a', 'b', 'c', 0, 'd', 'e', 'f'}));
    EXPECT_TRUE(datapacks::ReadFileBytes(path, bytes, 7));
    EXPECT_FALSE(datapacks::ReadFileBytes(path, bytes, 6));
    EXPECT_TRUE(bytes.empty());
    EXPECT_FALSE(datapacks::ReadFileBytes(directory / "missing.bin", bytes));
    std::ofstream(directory / "empty.bin", std::ios::binary).close();
    EXPECT_TRUE(datapacks::ReadFileBytes(directory / "empty.bin", bytes));
    EXPECT_TRUE(bytes.empty());
}

TEST_F(DatapacksTest, PrefetchCachesResultsAndSkipsCachedIdentities) {
    std::atomic<int> calls = 0;
    auto             job = [&](std::string identity, uint8_t value) {
        return datapacks::DecodeJob{.identity = std::move(identity), .decoder = [&calls, value](datapacks::DecodedTexture &out, std::string &) {
                                        ++calls;
                                        out = {.levels = {{value, value, value, 255}}, .width = 1, .height = 1};
                                        return true;
                                    }};
    };
    std::vector<datapacks::DecodeJob> jobs{job("prefetch:a", 10), job("prefetch:b", 20), job("", 30)};
    datapacks::Prefetch(jobs);
    EXPECT_EQ(calls, 2);
    auto unexpected = [](datapacks::DecodedTexture &, std::string &error) {
        error = "decoded again";
        return false;
    };
    datapacks::DecodedTexture decoded;
    std::string               error;
    ASSERT_TRUE(datapacks::DecodeCached("prefetch:a", unexpected, decoded, error)) << error;
    EXPECT_EQ(decoded.levels[0][0], 10);
    ASSERT_TRUE(datapacks::DecodeCached("prefetch:b", unexpected, decoded, error)) << error;
    EXPECT_EQ(decoded.levels[0][0], 20);
    datapacks::Prefetch(jobs);
    EXPECT_EQ(calls, 2);
    const auto shared = datapacks::DecodeShared("prefetch:a", unexpected, error);
    ASSERT_TRUE(shared);
    EXPECT_EQ(shared, datapacks::DecodeShared("prefetch:a", unexpected, error));
    EXPECT_EQ(shared->levels[0][0], 10);
}

TEST_F(DatapacksTest, PrefetchDoesNotCacheFailuresAndDecodesDuplicatesOnce) {
    std::atomic<int>                  failures = 0;
    std::atomic<int>                  successes = 0;
    std::vector<datapacks::DecodeJob> jobs;
    for (int copy = 0; copy < 4; ++copy) {
        jobs.push_back({.identity = "prefetch:failing", .decoder = [&](datapacks::DecodedTexture &out, std::string &error) {
                            ++failures;
                            out.levels = {
                                {1, 2, 3, 4}
                            };
                            error = "broken";
                            return false;
                        }});
        jobs.push_back({.identity = "prefetch:duplicate", .decoder = [&](datapacks::DecodedTexture &out, std::string &) {
                            ++successes;
                            out = {.levels = {{40, 40, 40, 255}}, .width = 1, .height = 1};
                            return true;
                        }});
    }
    datapacks::Prefetch(jobs);
    EXPECT_EQ(failures, 1);
    EXPECT_EQ(successes, 1);
    datapacks::DecodedTexture decoded;
    std::string               error;
    EXPECT_FALSE(datapacks::DecodeCached("prefetch:failing", jobs[0].decoder, decoded, error));
    EXPECT_EQ(error, "broken");
    EXPECT_EQ(failures, 2);
    EXPECT_FALSE(datapacks::DecodeShared("prefetch:failing", jobs[0].decoder, error));
    EXPECT_EQ(failures, 3);
    ASSERT_TRUE(datapacks::DecodeCached("prefetch:duplicate", jobs[1].decoder, decoded, error));
    EXPECT_EQ(successes, 1);
    EXPECT_EQ(decoded.levels[0][0], 40);
}

TEST_F(DatapacksTest, PrefetchDecodesCatalogTexturesConcurrently) {
    Png(Pack("concurrent"), 6, 4, 80);
    Config(R"({"schema_version":1,"load_order":["concurrent"]})");
    std::mutex                        mutex;
    std::set<std::thread::id>         threads;
    std::vector<datapacks::DecodeJob> jobs;
    jobs.reserve(64);
    for (int index = 0; index < 64; ++index) {
        jobs.push_back({.identity = "prefetch:catalog:" + std::to_string(index), .decoder = [&, index](datapacks::DecodedTexture &out, std::string &error) {
                            {
                                const std::scoped_lock lock(mutex);
                                threads.insert(std::this_thread::get_id());
                            }
                            const auto key = datapacks::ImageDecodeKey("prefetch", datapacks::Candidates("textures/base.png"));
                            if (key.empty() || !datapacks::Decode(entry, 0, out, error)) {
                                return false;
                            }
                            out.levels[0][1] = static_cast<uint8_t>(index);
                            return true;
                        }});
    }
    datapacks::Prefetch(jobs);
    EXPECT_GE(threads.size(), 1u);
    for (int index = 0; index < 64; ++index) {
        datapacks::DecodedTexture decoded;
        std::string               error;
        ASSERT_TRUE(datapacks::DecodeCached(
            jobs[index].identity, [](datapacks::DecodedTexture &, std::string &) { return false; }, decoded, error));
        EXPECT_EQ(decoded.width, 8u);
        EXPECT_EQ(decoded.levels[0][0], 80);
        EXPECT_EQ(decoded.levels[0][1], index);
        EXPECT_EQ(decoded.levels[1][0], 80);
    }
}

TEST_F(DatapacksTest, StampScopeHoldsSourceStampsUntilItEnds) {
    const auto            source = retail / "stamped.png";
    std::vector<vfs::Ref> paths{vfs::HostFile(source)};
    std::ofstream(source) << "first";
    std::string scoped;
    {
        const datapacks::StampScope outer;
        scoped = datapacks::ImageDecodeKey("stamped", paths);
        {
            const datapacks::StampScope inner;
        }
        std::ofstream(source, std::ios::trunc) << "second edit";
        EXPECT_EQ(scoped, datapacks::ImageDecodeKey("stamped", paths));
    }
    EXPECT_NE(scoped, datapacks::ImageDecodeKey("stamped", paths));
}

TEST_F(DatapacksTest, MissingGlyphAtlasPreservesEveryOriginalMipPixel) {
    const auto previous_root = PathsSaveRoot();
    const auto previous_settings = SettingsGet();

    struct Cleanup {
        std::filesystem::path root;
        HostSettings          settings;

        ~Cleanup() {
            SettingsChange(settings);
            PathsSetSaveRoot(root);
            ButtonGlyphsReset();
        }
    } cleanup{.root = previous_root, .settings = previous_settings};

    PathsSetSaveRoot(directory / "save");
    std::filesystem::create_directories(PathsSaveRoot() / "glyphs");
    std::ofstream(PathsSaveRoot() / "glyphs/glyphs.json") << R"({"styles":{"ps3":{"atlas":"missing.png","glyphs":{"cross":[0,0,1,1]}}}})";
    auto selected = previous_settings;
    selected.glyphs_new = true;
    selected.glyph_device = ConfigGlyphDevice::Ps3;
    ASSERT_TRUE(SettingsChange(selected));
    ButtonGlyphsReset();
    datapacks::DecodedTexture decoded;
    decoded.width = decoded.height = 256;
    decoded.levels = {std::vector<uint8_t>(256 * 256 * 4, 73), std::vector<uint8_t>(128 * 128 * 4, 97)};
    const auto originals = decoded.levels;
    ButtonGlyphsApply("gaiji", 256, 256, decoded);
    EXPECT_EQ(decoded.levels, originals);
}

} // namespace

TEST(DatapacksPng, DecodesRgbaAndRejectsTruncatedData) {
    // A 2x1 RGBA PNG holding (10, 20, 30, 40) and (50, 60, 70, 80).
    const std::vector<uint8_t> png{
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00,
        0x02, 0x00, 0x00, 0x00, 0x01, 0x08, 0x06, 0x00, 0x00, 0x00, 0xF4, 0x22, 0x7F, 0x8A, 0x00, 0x00, 0x00, 0x11, 0x49,
        0x44, 0x41, 0x54, 0x78, 0x9C, 0x63, 0xE0, 0x12, 0x91, 0xD3, 0x30, 0xB2, 0x71, 0x0B, 0x00, 0x00, 0x04, 0xB9, 0x01,
        0x69, 0x03, 0x9D, 0x56, 0x37, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
    uint32_t             width = 0;
    uint32_t             height = 0;
    std::vector<uint8_t> rgba;
    std::string          error;
    ASSERT_TRUE(datapacks::DecodePng(png, width, height, rgba, error)) << error;
    EXPECT_EQ(width, 2u);
    EXPECT_EQ(height, 1u);
    EXPECT_EQ(rgba, (std::vector<uint8_t>{10, 20, 30, 40, 50, 60, 70, 80}));
    EXPECT_FALSE(datapacks::DecodePng(std::span(png).first(40), width, height, rgba, error));
    EXPECT_FALSE(datapacks::DecodePng(std::span(png).first(20), width, height, rgba, error));
}

TEST(JobPool, ExactlyOnceAcrossBatchesAndInlineFallback) {
    for (unsigned n : {0u, 1u, 4u}) {
        dc2::jobs::Pool pool(n);
        std::atomic<int> hits[127]{};
        pool.ParallelFor(0, [](size_t) { FAIL(); });
        for (int pass = 0; pass < 20; ++pass)
            pool.ParallelFor(127, [&](size_t index) { ++hits[index]; });
        for (auto &hit : hits) EXPECT_EQ(hit.load(), 20);
    }
}

TEST(JobPool, ScopedJoinAndExceptions) {
    dc2::jobs::Pool pool(2);
    std::atomic<int> count{};
    {
        auto job = pool.Submit([&] { ++count; });
        job = pool.Submit([&] { ++count; });
    }
    EXPECT_EQ(count.load(), 2);
    auto failed = pool.Submit([] { throw std::runtime_error("worker"); });
    EXPECT_THROW(failed.get(), std::runtime_error);
    EXPECT_THROW(pool.ParallelFor(100, [](size_t i) {
        if (i == 2) throw std::runtime_error("batch");
    }), std::runtime_error);
    pool.Submit([&] { ++count; }).get();
    EXPECT_EQ(count.load(), 3);
}

TEST(JobPool, NestedFanOutAndDrain) {
    dc2::jobs::Job last;
    std::atomic<int> count{};
    {
        dc2::jobs::Pool compute(1);
        dc2::jobs::Pool coordinator(1, true);
        last = coordinator.Submit([&] {
            compute.ParallelFor(64, [&](size_t) {
                compute.Submit([&] { ++count; }).get();
            });
        });
    }
    EXPECT_EQ(count.load(), 64);
    last.get();
}

TEST(JobPool, ReusesWorkerAndFallsBackWhenQueueIsFull) {
    dc2::jobs::Pool pool(1);
    if (!pool.Size()) GTEST_SKIP();
    std::thread::id first, second;
    pool.Submit([&] { first = std::this_thread::get_id(); }).get();
    pool.Submit([&] { second = std::this_thread::get_id(); }).get();
    EXPECT_EQ(first, second);
    EXPECT_NE(first, std::this_thread::get_id());
    std::promise<void> started, release;
    auto gate = release.get_future();
    auto running = pool.Submit([&] { started.set_value(); gate.wait(); });
    started.get_future().wait();
    std::vector<dc2::jobs::Job> queued;
    std::atomic<int> ran{};
    for (int i = 0; i < 5; ++i) queued.push_back(pool.Submit([&] { ++ran; }));
    EXPECT_EQ(ran.load(), 1);
    release.set_value();
    queued.clear();
    EXPECT_EQ(ran.load(), 5);
}

TEST(EnemyBehavior, TimedSteeringGatesAndResetsPerActor) {
    using namespace dc2::enemy;
    Behavior plan{300, 50, {{Motion::Left, 2, 5}, {Motion::Native, 1, 0}}};
    Cursor first, second;
    EXPECT_FALSE(first.Advance(plan, 51, 100, 100, 1));
    EXPECT_FALSE(first.Advance(plan, 50, 100, 301, 1));
    EXPECT_EQ(first.Advance(plan, 50, 100, 300, 1), &plan.steps[0]);
    EXPECT_EQ(first.Advance(plan, 50, 100, 300, 1), &plan.steps[0]);
    EXPECT_EQ(first.index, 1u);
    EXPECT_EQ(second.index, 0u);
    EXPECT_EQ(first.Advance(plan, 50, 100, 300, 1), &plan.steps[1]);
    EXPECT_EQ(first.index, 0u);
    second.Advance(plan, 50, 100, 300, 2);
    EXPECT_EQ(second.index, 1u);
    EXPECT_FALSE(second.Advance(plan, 50, 100, 301, 1));
    EXPECT_EQ(second.index, 0u);
    float v[4]{1, 7, 2, 0};
    Steer(plan.steps[0], 3, 4, v);
    EXPECT_FLOAT_EQ(v[0], 4);
    EXPECT_FLOAT_EQ(v[2], -3);
    Steer(plan.steps[1], 3, 4, v);
    EXPECT_FLOAT_EQ(v[0], 4);
    Steer({Motion::Right, 2, 5}, 3, 4, v);
    EXPECT_FLOAT_EQ(v[0], -4);
    EXPECT_FLOAT_EQ(v[2], 3);
    Steer({Motion::Retreat, 2, 5}, 3, 4, v);
    EXPECT_FLOAT_EQ(v[0], -3);
    EXPECT_FLOAT_EQ(v[2], -4);
    Steer({Motion::Pursue, 2, 5}, 0, 0, v);
    EXPECT_FLOAT_EQ(v[0], 0);
    EXPECT_FLOAT_EQ(v[2], 0);
    EXPECT_FLOAT_EQ(v[1], 7);
}

TEST_F(DatapacksTest, GameplayInheritsWithoutMutatingBaseOrOtherFloors) {
    using dc2::content::FloorEnemy;
    auto data = Pack("demo", "chronicle.gameplay.json");
    std::filesystem::create_directories(data.parent_path());
    std::ofstream(data) << R"({"schema_version":1,"enemies":[
        {"id":"demo.captain","extends":"demo.guard","stats":{"defense":0,"gilda":50}},
        {"id":"demo.guard","base":188,"name":"Deck Guard","stats":{"hp":321,"defense":5,"rage_percent":160},
         "behavior":{"hp_percent":40,"range":350,"steps":[{"motion":"pursue","ticks":30,"speed":2}]}}
    ],"placements":[{"dungeon":3,"floor":1,"enemy":"demo.captain","every":2}]})";
    Config(R"({"schema_version":1,"load_order":["demo"]})");
    auto a = FloorEnemy(3,1,188,0);
    ASSERT_TRUE(a);
    EXPECT_EQ(a->id, "demo.captain");
    EXPECT_EQ(a->name, "Deck Guard");
    EXPECT_EQ(a->hp, 321);
    EXPECT_EQ(a->defense, 0);
    EXPECT_EQ(a->gilda, 50);
    EXPECT_EQ(a->rage_percent, 160);
    ASSERT_EQ(a->behavior.steps.size(), 1u);
    EXPECT_EQ(a->behavior.hpPercent, 40);
    EXPECT_EQ(a->behavior.range, 350);
    EXPECT_EQ(a->behavior.steps[0].motion, dc2::enemy::Motion::Pursue);
    EXPECT_FALSE(a->attack);
    EXPECT_FALSE(FloorEnemy(3,1,188,1));
    EXPECT_TRUE(FloorEnemy(3,1,188,2));
    EXPECT_FALSE(FloorEnemy(3,2,188,0));
    EXPECT_FALSE(FloorEnemy(3,1,189,0));
    datapacks::Clear();
    EXPECT_FALSE(FloorEnemy(3,1,188,0));
    EXPECT_EQ(a->name, "Deck Guard");
}

TEST_F(DatapacksTest, GameplayRejectsBadGraphBeforePublishingPack) {
    auto path = Pack("broken","chronicle.gameplay.json");
    Png(Pack("broken"),3,2,90);
    for (const char *spec : {
        R"({"schema_version":2,"enemies":[{"id":"x.a","base":188}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","extends":"x.b"},{"id":"x.b","extends":"x.a"}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","extends":"x.missing"}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":245}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"behavior":{"steps":[]}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"behavior":{"steps":[{"motion":"fly","ticks":1}]}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"behavior":{"steps":[{"motion":"native","ticks":1,"speed":2}]}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"behavior":{"steps":[{"motion":"pursue","ticks":1,"speed":9}]}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"behavior":{"steps":[{"motion":"hold","ticks":0}]}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":32000}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"stats":{"defense":256}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"stats":{"hp":1.5}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"stats":{"hp":18446744073709551615}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188,"stats":{"damage":10}}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188},{"id":"x.a","base":188}]})",
        R"({"schema_version":1,"enemies":[{"id":"x.a","base":188}],"placements":[{"dungeon":3,"floor":1,"enemy":"x.a","every":0}]})"}) {
        SCOPED_TRACE(spec);
        std::ofstream(path) << spec;
        Config(R"({"schema_version":1,"load_order":["broken"]})");
        EXPECT_FALSE(datapacks::Resolve("textures/base.png"));
        EXPECT_FALSE(dc2::content::FloorEnemy(3,1,188,0));
    }
}

TEST_F(DatapacksTest, GeoraModOverridesAreAtomicAndReviewIsReadOnly) {
    using namespace datapacks::manager;
    balance::Load(directory);
    const auto put = [&](const char *id, const char *json) {
        auto path = Pack(id, "chronicle.gameplay.json");
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path) << json;
    };
    put("speed", R"({"schema_version":1,"rules":{"town_run_percent":20,"easy_fishing":true}})");
    put("duplicate", R"({"schema_version":1,"rules":{"town_run_percent":0,"complete_scoops":false}})");
    put("invalid", R"({"schema_version":1,"rules":{"guns":false,"fish_fight_rate":5},"enemies":[{"id":"bad.a","base":188}]})");
    put("badtype", R"({"schema_version":1,"rules":{"auto_fishing":1}})");
    put("unknown", R"({"schema_version":1,"rules":{"town_run_prcnt":45}})");
    put("badabs", R"({"schema_version":1,"rules":{"abs_growth_percent":23}})");
    Config(R"({"schema_version":1,"load_order":["speed","duplicate","invalid","badtype","unknown","badabs"]})");
    EXPECT_EQ(balance::Get().town_run_percent,20);
    EXPECT_TRUE(balance::Get().easy_fishing);
    EXPECT_TRUE(balance::Get().complete_scoops);
    EXPECT_TRUE(balance::Get().guns);
    EXPECT_EQ(balance::Options().front().source, "speed");
    EXPECT_TRUE(balance::Options().front().locked);
    auto draft = Discover(directory / "GeoraMod");
    std::atomic_bool cancel{false};
    auto review = Validate(draft, datapacks::Base(), cancel);
    EXPECT_EQ(review.errors.size(), 5u);
    draft.DisableAll();
    EXPECT_TRUE(Validate(draft, datapacks::Base(), cancel).errors.empty());
    EXPECT_EQ(balance::Get().town_run_percent,20);
    Config(R"({"schema_version":1,"load_order":["duplicate","speed"]})");
    EXPECT_EQ(balance::Get().town_run_percent,0);
    EXPECT_FALSE(balance::Get().complete_scoops);
    EXPECT_FALSE(balance::Get().easy_fishing);
    datapacks::Clear();
    EXPECT_EQ(balance::Get().town_run_percent,45);
    EXPECT_FALSE(std::filesystem::exists(directory / "balance.json"));
}

TEST_F(DatapacksTest, CommunityTablesAndMetadataUseTheSameMountAndReloadPath) {
    using namespace datapacks::manager;
    balance::Load(directory);
    const auto file = Pack("demo","chronicle.gameplay.json");
    std::filesystem::create_directories(file.parent_path());
    const auto doc = nlohmann::json::parse(R"({
       "schema_version":1,
       "metadata":{"id":"demo.gear","name":"Test gear","author":"Tester","version":"1","description":"Test settings","tags":["Combat"]},
       "rules":{"guns":true,"aga_sword":true},
       "balance":{"enhanced_guns":[{"item":33,"attack_percent":153,"wear_percent":65,"recovery":4}]},
       "build-up":{"target":430,"sources":[67]}
    })");
    auto reload=[&](const auto &data) {
        std::ofstream(file)<<data;
        Config(R"({"schema_version":1,"load_order":["demo"]})");
    };
    const auto original=balance::GunFor(33).attack_percent;
    reload(doc);
    EXPECT_EQ(balance::GunFor(33).attack_percent,153);
    EXPECT_TRUE(balance::AcquisitionAllowed(67,430));
    EXPECT_FALSE(balance::AcquisitionAllowed(75,430));
    std::atomic_bool cancel=false;
    auto rows=Browse(Discover(directory/"GeoraMod"),cancel);
    ASSERT_EQ(rows.size(),1u);
    EXPECT_EQ(rows.front().package.title,"Test gear");
    EXPECT_EQ(rows.front().package.author,"Tester");
    auto bad=doc;
    bad["balance"]["enhanced_guns"][0]["excess_divisor"]=0;
    reload(bad);
    EXPECT_EQ(balance::GunFor(33).attack_percent,original);
    EXPECT_TRUE(balance::AcquisitionAllowed(75,430));
    EXPECT_FALSE(Validate(Discover(directory/"GeoraMod"),datapacks::Base(),cancel).errors.empty());
}

TEST_F(DatapacksTest, GameplayLoadOrderAndConflictAreExplicit) {
    auto pack = [&](const char *folder, const char *spec) {
        const auto path = Pack(folder, "chronicle.gameplay.json");
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path) << spec;
    };
    pack("base", R"({"schema_version":1,"enemies":[{"id":"base.a","base":188,"stats":{"attack":55}}]})");
    pack("child", R"({"schema_version":1,"enemies":[{"id":"child.b","extends":"base.a"}],"placements":[{"dungeon":3,"floor":1,"enemy":"child.b"}]})");
    pack("conflict", R"({"schema_version":1,"enemies":[{"id":"conflict.c","base":188}],"placements":[{"dungeon":3,"floor":1,"enemy":"conflict.c"}]})");
    Config(R"({"schema_version":1,"load_order":["child","base"]})");
    EXPECT_FALSE(dc2::content::FloorEnemy(3,1,188,0));
    Config(R"({"schema_version":1,"load_order":["base","child","conflict"]})");
    auto def = dc2::content::FloorEnemy(3,1,188,0);
    ASSERT_TRUE(def);
    EXPECT_EQ(def->id,"child.b");
    EXPECT_EQ(def->attack,55);
}

TEST(PackReviewBenchmark, InstalledArchives) {
    const auto *root = std::getenv("DC2_BENCH_PACK_ROOT");
    if (!root || !*root) GTEST_SKIP() << "Set DC2_BENCH_PACK_ROOT for a local pack review";
    const auto data = std::filesystem::path(root);
    const auto originals = ArchiveMountOpen(data / "data.zip");
    using namespace datapacks::manager;
    const auto draft = Discover(std::filesystem::weakly_canonical(data) / "GeoraMod");
    ASSERT_FALSE(draft.priority.empty());
    std::atomic_bool cancel{false};
    const auto start = std::chrono::steady_clock::now();
    const auto review = Validate(draft, originals, cancel);
    ASSERT_TRUE(review.complete);
    std::fprintf(stderr, "Reused %zu checks\n", review.cached_files);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::fprintf(stderr, "Pack review: %lld ms, %zu files, %zu textures, %zu errors, %zu warnings, %zu conflicts, complete %d\n",
        (long long)std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count(), review.files, review.textures,
        review.errors.size(), review.warnings.size(), review.conflicts.size(), int(review.complete));
    EXPECT_TRUE(review.errors.empty());
    const auto warm = std::chrono::steady_clock::now();
    const auto again = Validate(draft, originals, cancel);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - warm);
    std::fprintf(stderr, "Same session: %lld ms, reused %zu checks\n", (long long)ms.count(), again.cached_files);
    ASSERT_TRUE(again.complete);
    EXPECT_EQ(again.errors,review.errors);
    EXPECT_EQ(again.warnings,review.warnings);
    EXPECT_EQ(again.files,review.files);
    EXPECT_EQ(again.conflicts.size(),review.conflicts.size());
}
