#include "common.h"

#include <gtest/gtest.h>
#include <SDL3/SDL_filesystem.h>
#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <vector>

#include "audio/sound_runtime.hpp"
#include "audio/mixer.hpp"
#include "audio/mod_cues.hpp"
#include "platform/native_plugins.hpp"
#include "platform/pack_manager.hpp"
#include <thread>
#define CT_HOST_BUILD
#include "georamod_audio.h"
#include "platform/clock.hpp"
#include "platform/frame_timing.hpp"
#include "mglib.hpp"
#include <cstdlib>
#include "audio_assets.hpp"
#include "mg_memory.hpp"
#include "platform/arena.hpp"
#include "platform/datapacks.hpp"
#include "scenesnd.hpp"
#include "snd_mngr.hpp"
#include "snd_seseq.hpp"
#include "sound.hpp"
#include "tests/audio_bank_fixture.hpp"
#include "video/player.hpp"

void WaitVSync(int start, int frames);

namespace {
namespace fs = std::filesystem;

class AudioAssetsTest : public ::testing::Test {
protected:
    fs::path                 root = fs::temp_directory_path() / ("dc2_audio_assets_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::path                 previous = datapacks::Root();
    std::vector<std::string> documents = std::vector<std::string>(8);

    void SetUp() override { fs::create_directories(root / "data/sound"); }

    void TearDown() override {
        if (previous.empty()) {
            datapacks::Clear();
        } else {
            datapacks::Load(previous);
        }
        std::error_code error;
        fs::remove_all(root, error);
    }

    void Document(const char *relative, const nlohmann::json &document, int token) {
        fs::create_directories((root / "data" / relative).parent_path());
        documents[token] = document.dump();
        std::ofstream(root / "data" / relative) << documents[token];
        datapacks::Load(root / "data");
    }

    void EnablePack(const std::string &name) {
        fs::create_directories(root / "GeoraMod" / name);
        std::ofstream(root / "GeoraMod/mods.json") << nlohmann::json({
                                                                               {"schema_version", 1                            },
                                                                               {"load_order",     nlohmann::json::array({name})}
        })
                                                                .dump();
        datapacks::Load(root / "data");
    }
};

TEST_F(AudioAssetsTest, SoundConfigRejectsOversizedTableBeforeChangingBankOrArena) {
    alignas(u_long128) u_long128 storage[32]{};
    mgCMemory                    memory;
    memory.stSetBuffer(storage, 32);
    sndPortInfo info;
    info.bank_num = 1;
    auto                &bank = info.bank[0];
    const nlohmann::json huge = {
        {"schema_version", 1                      },
        {"kind",           "sound_config"         },
        {"entry_count",    1048576                },
        {"entries",        nlohmann::json::array()},
        {"reverb",         nlohmann::json::array()}
    };
    auto text = huge.dump();
    info.LoadSeInfoTxt(0, text, &memory);
    EXPECT_EQ(bank.se, nullptr);
    EXPECT_EQ(bank.se_num, 0);
    EXPECT_EQ(memory.stGetUsed(), 0);
}

TEST_F(AudioAssetsTest, PoisonedSceneAudioStartsWithNoLoadedBanksOrRequests) {
    /**
     * Holds poisoned scene storage with the scene's required alignment.
     */
    struct alignas(CScene) SceneStorage {
        std::array<std::byte, sizeof(CScene)> bytes; /**< Uninitialized scene representation. */
    };

    auto bytes = std::make_unique<SceneStorage>();
    bytes->bytes.fill(std::byte{0xA5});
    const auto                                 destroy = [](CScene *scene) { std::destroy_at(scene); };
    std::unique_ptr<CScene, decltype(destroy)> owner(std::construct_at(reinterpret_cast<CScene *>(bytes->bytes.data())), destroy);
    auto                                      *scene = owner.get();
    ASSERT_EQ(scene->bgm_no, 0);
    EXPECT_EQ(scene->GetActiveBgmInfo(), &scene->bgm[0]);
    for (const auto &music : scene->bgm) {
        EXPECT_EQ(music.snd_id, -1);
        EXPECT_EQ(music.load_no, -1);
        EXPECT_EQ(music.play_no, -1);
        EXPECT_FLOAT_EQ(music.master_volf, 1.0f);
        EXPECT_FLOAT_EQ(music.fade_volf, 1.0f);
    }
    EXPECT_EQ(scene->env_bgm_no, -1);
    EXPECT_EQ(scene->se_env_id, -1);
    EXPECT_EQ(scene->se_base_id, -1);
    EXPECT_EQ(scene->se_battle_id, -1);
    EXPECT_EQ(scene->snd_file_num, 0);
    EXPECT_EQ(scene->snd_rev_num, 0);
    for (const auto id : scene->se_src_id) {
        EXPECT_EQ(id, std::numeric_limits<u32>::max());
    }
    for (const auto &request : scene->se_src_play) {
        EXPECT_EQ(request.se_no, -1);
        EXPECT_EQ(request.num, 0);
    }
}

TEST_F(AudioAssetsTest, SoundConfigRejectsNonIntegralAndWideFieldsBeforeAllocation) {
    alignas(u_long128) u_long128 storage[32]{};
    mgCMemory                    memory;
    memory.stSetBuffer(storage, 32);
    sndPortInfo info;
    info.bank_num = 1;
    for (const auto &bad : {nlohmann::json(1.0e100), nlohmann::json(std::numeric_limits<std::uint64_t>::max()), nlohmann::json(128)}) {
        nlohmann::json config{
            {"schema_version", 1                                                                                               },
            {"kind",           "sound_config"                                                                                  },
            {"entry_count",    1                                                                                               },
            {"entries",        nlohmann::json::array({{{"filename", "KeyOn"}, {"program", bad}, {"key", 60}, {"flag", false}}})},
            {"reverb",         nlohmann::json::array()                                                                         }
        };
        auto text = config.dump();
        info.LoadSeInfoTxt(0, text, &memory);
        EXPECT_EQ(info.bank[0].se, nullptr);
        EXPECT_EQ(info.bank[0].se_num, 0);
        EXPECT_EQ(memory.stGetUsed(), 0);
    }
}

TEST_F(AudioAssetsTest, FailedBundleAllocationDoesNotPublishABankForTheNextLoad) {
    Document("sound/config.json", {
                                      {"schema_version", 1                      },
                                      {"kind",           "sound_config"         },
                                      {"entry_count",    0                      },
                                      {"entries",        nlohmann::json::array()},
                                      {"reverb",         nlohmann::json::array()}
    },
             0);
    Document("sound/volume.json", {
                                      {"schema_version", 1                      },
                                      {"kind",           "sound_volume"         },
                                      {"entries",        nlohmann::json::array()},
                                      {"reverb",         nlohmann::json::array()}
    },
             1);
    Document("sound/effect.json", {
                                      {"schema_version", 1                      },
                                      {"kind",           "effect_sequence"      },
                                      {"tick_rate",      1800                   },
                                      {"events",         nlohmann::json::array()}
    },
             2);
    const nlohmann::json bundle{
        {"schema_version",   1                      },
        {"kind",             "sound_bundle"         },
        {"bank",             nullptr                },
        {"sequences",        nlohmann::json::array()},
        {"effect_sequences", {"sound/effect.json"}  },
        {"config",           "sound/config.json"    },
        {"volume",           "sound/volume.json"    }
    };
    const auto  text = bundle.dump();
    const auto  bytes = std::as_bytes(std::span(text));
    static char identity;
    const auto  array_quadwords = dc2::memory::ArrayQuadwords<sndCSeSeqData>(1);
    ASSERT_TRUE(array_quadwords);
    const auto count = *array_quadwords + 1;
    mgCMemory  short_memory;
    short_memory.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&identity, static_cast<std::size_t>(count) * sizeof(u_long128))), count);
    sndInitMngr();
    EXPECT_EQ(SoundLoadBundleData(SND_PORT_SYSTEM, bytes, &short_memory), static_cast<unsigned>(-1));
    EXPECT_EQ(short_memory.stGetUsed(), 0);
    alignas(u_long128) u_long128 roomy_storage[1024]{};
    mgCMemory                    roomy_memory;
    roomy_memory.stSetBuffer(roomy_storage, 1024);
    const auto id = SoundLoadBundleData(SND_PORT_SYSTEM, bytes, &roomy_memory);
    ASSERT_NE(id, static_cast<unsigned>(-1));
    EXPECT_EQ((id >> 16) & 255U, 0U);
    sndInitPort(SND_PORT_SYSTEM);
    CSnd.Exit();
}

TEST_F(AudioAssetsTest, SoundMappingsVolumesAndEffectEventsLoadFromBoundedJson) {
    Document("snd2/test.sound/config.json",
             {
                 {"schema_version", 1                                                                                                                                                                                               },
                 {"kind",           "sound_config"                                                                                                                                                                                  },
                 {"entry_count",    3                                                                                                                                                                                               },
                 {"entries",        nlohmann::json::array({{{"filename", "KeyOn"}, {"program", 4}, {"key", 60}, {"flag", true}}, {{"filename", "snd2/test.sound/effects/loop.json"}, {"program", 9}, {"key", 61}, {"flag", false}}})},
                 {"reverb",         nlohmann::json::array()                                                                                                                                                                         }
    },
             0);
    Document("snd2/test.sound/volume.json",
             {
                 {"schema_version", 1                                                      },
                 {"kind",           "sound_volume"                                         },
                 {"entries",        nlohmann::json::array({{{"index", 1}, {"volume", 91}}})},
                 {"reverb",         nlohmann::json::array()                                }
    },
             1);
    Document("snd2/test.sound/effects/loop.json",
             {
                 {"schema_version", 1                                                                                                                                                                                },
                 {"kind",           "effect_sequence"                                                                                                                                                                },
                 {"tick_rate",      1800                                                                                                                                                                             },
                 {"events",         nlohmann::json::array({{{"delta", 0}, {"status", 144}, {"data", nlohmann::json::array({60, 100})}}, {{"delta", 480}, {"status", 128}, {"data", nlohmann::json::array({60, 0})}}})}
    },
             2);
    alignas(16) u_long128 storage[512];
    mgCMemory             memory;
    memory.SetHeapMem(storage, 512);
    memory.StartStackMode(MG_STACK_MODE_FIT, 400);
    sndPortInfo info;
    info.port = 12;
    info.bank_num = 1;
    auto &bank = info.bank[0];
    bank.seseq = dc2::memory::NewArray<sndCSeSeqData>(memory, 1);
    ASSERT_NE(bank.seseq, nullptr);
    bank.seseq_num = 1;
    bank.seseq_storage = dc2::memory::ArenaBuffer::Bind(memory,
                                                        {reinterpret_cast<u8 *>(bank.seseq), sizeof(sndCSeSeqData)});
    auto &sequence = bank.seseq[0];
    sequence.name = dc2::memory::ArenaText::Copy(bank.seseq_storage, "snd2/test.sound/effects/loop.json");
    sequence.LoadSMF(documents[2], &memory);
    ASSERT_EQ(sequence.event_num, 3);
    EXPECT_EQ(sequence.tick_rate, 1800);
    const auto events = dc2::audio::SequenceEvents(sequence);
    ASSERT_EQ(events.size(), 3u);
    EXPECT_EQ(events[1].delta, 480);
    EXPECT_EQ(events[2].status, 0);
    info.LoadSeInfoTxt(0, documents[0], &memory);
    ASSERT_EQ(bank.se_num, 3);
    EXPECT_EQ(bank.se[0].type, SND_SE_TYPE_KEYON);
    EXPECT_EQ(bank.se[0].prog, 4);
    EXPECT_EQ(bank.se[0].key, 60);
    EXPECT_EQ(bank.se[0].unk_7, 1);
    EXPECT_EQ(bank.se[1].type, SND_SE_TYPE_SESEQ);
    EXPECT_EQ(bank.se[1].prog, 0);
    EXPECT_EQ(bank.se[1].def_vol, 64);
    info.LoadVolInfoTxt(0, documents[1]);
    EXPECT_EQ(bank.se[1].def_vol, 91);
    const auto *next = memory.Alloc(1);
    ASSERT_NE(next, nullptr);
    EXPECT_GE(reinterpret_cast<std::uintptr_t>(next),
              reinterpret_cast<std::uintptr_t>(bank.se + bank.se_num));
}

TEST_F(AudioAssetsTest, DirectBundleLoadsExplicitDependenciesAndInvalidOverlayFallsBack) {
    const nlohmann::json config = {
        {"schema_version", 1                                                                                             },
        {"kind",           "sound_config"                                                                                },
        {"entry_count",    1                                                                                             },
        {"entries",        nlohmann::json::array({{{"filename", "KeyOn"}, {"program", 4}, {"key", 60}, {"flag", false}}})},
        {"reverb",         nlohmann::json::array()                                                                       }
    };
    const nlohmann::json volume = {
        {"schema_version", 1                                                      },
        {"kind",           "sound_volume"                                         },
        {"entries",        nlohmann::json::array({{{"index", 0}, {"volume", 91}}})},
        {"reverb",         nlohmann::json::array()                                }
    };
    Document("gameplay/snd2/test.sound/config.json", config, 0);
    Document("gameplay/snd2/test.sound/volume.json", volume, 1);
    const nlohmann::json bundle = {
        {"schema_version",   1                            },
        {"kind",             "sound_bundle"               },
        {"bank",             nullptr                      },
        {"sequences",        nlohmann::json::array()      },
        {"effect_sequences", nlohmann::json::array()      },
        {"config",           "snd2/test.sound/config.json"},
        {"volume",           "snd2/test.sound/volume.json"}
    };
    Document("snd2/test.sound.json", bundle, 2);
    EnablePack("custom");
    fs::create_directories(root / "GeoraMod/custom/snd2/test.sound");
    std::ofstream(root / "GeoraMod/custom/snd2/test.sound.json") << "malformed bundle";
    std::ofstream(root / "GeoraMod/custom/snd2/test.sound/config.json") << nlohmann::json({
                                                                                               {"schema_version", 1             },
                                                                                               {"kind",           "sound_config"}
    })
                                                                                .dump();
    alignas(16) u_long128 storage[1024];
    mgCMemory             memory;
    memory.SetHeapMem(storage, 1024);
    memory.StartStackMode(MG_STACK_MODE_FIT, 900);
    sndInitMngr();
    const auto id = SoundLoadBundlePath(SND_PORT_SYSTEM, "snd2/test.sound.json", &memory);
    ASSERT_NE(id, static_cast<unsigned>(-1));
    EXPECT_EQ(sndGetSeDefVol(id, 0), 91);
    sndInitPort(SND_PORT_SYSTEM);
    CSnd.Exit();
}

TEST_F(AudioAssetsTest, SystemMenuCuesReachMainMixer) {
    const char *data = std::getenv("DC2_TEST_ASSET_ROOT");
    if (!data) GTEST_SKIP() << "Requires the installed system bank";
    datapacks::Load(data);
    // The driver flushes at most once per VSync, even in offscreen tests.
    ClockSetUnbounded(true);
    ClockReset();
    ClockSetTickCallback(dc2::timing::OnVerticalBlank);
    for (const auto cue : {SYSTEM_SE_CURSOR, SYSTEM_SE_DECIDE, SYSTEM_SE_CANCEL}) {
        SCOPED_TRACE(int(cue));
        std::vector<u_long128> storage(1600);
        mgCMemory memory;
        memory.stSetBuffer(storage.data(), 1600);
        sndInitMngr();
        struct Cleanup {
            ~Cleanup() { sndInitPort(SND_PORT_SYSTEM); CSnd.Exit(); }
        } cleanup;
        const auto id = SoundLoadBundlePath(SND_PORT_SYSTEM, "snd2/sy_000.sound.json", &memory);
        ASSERT_NE(id, static_cast<unsigned>(-1));
        ASSERT_GT(sndGetSeDefVol(id, cue), 0);
        sndSePlay(id, cue, 0);
        // Confirm and cancel start with controller events. Their first notes
        // arrive at tick 120 (four 60 Hz steps at 1800 ticks per second).
        double rms = 0;
        for (int frame = 0; frame < 15; ++frame) {
            WaitVSync(mgGetVSyncCount(), 1);
            sndStep(1.f);
            rms = std::max(rms, dc::test::Rms(dc::test::RenderFrames(audio::DefaultMixer(), 800)));
        }
        std::fprintf(stderr, "menu cue %d main RMS %.6f\n", int(cue), rms);
        EXPECT_GT(rms, 0.00001);
    }
}

TEST_F(AudioAssetsTest, CharacterCuesSurviveEquipmentArenaReset) {
    nlohmann::json config{
        {"schema_version", 1}, {"kind", "sound_config"}, {"entry_count", 2},
        {"entries", {{{"filename", "KeyOn"}, {"program", 5}, {"key", 60}, {"flag", false}},
                     {{"filename", "KeyOn"}, {"program", 24}, {"key", 60}, {"flag", false}}}},
        {"reverb", nlohmann::json::array()}
    };
    Document("sound/player-volume.json", {
        {"schema_version", 1}, {"kind", "sound_volume"},
        {"entries", {{{"index", 0}, {"volume", 91}}, {{"index", 1}, {"volume", 83}}}},
        {"reverb", nlohmann::json::array()}
    }, 1);
    const auto bundle = nlohmann::json{
        {"schema_version", 1}, {"kind", "sound_bundle"}, {"bank", nullptr},
        {"sequences", nlohmann::json::array()}, {"effect_sequences", nlohmann::json::array()},
        {"config", "sound/player-config.json"}, {"volume", "sound/player-volume.json"}
    }.dump();
    alignas(16) u_long128 storage[256];
    mgCMemory equipment;
    equipment.stSetBuffer(storage, 256);
    sndInitMngr();
    // Reuse bank zero for a smaller load, then grow it within its old allocation.
    for (int entry_count : {32, 2, 12}) {
        SCOPED_TRACE(entry_count);
        config["entry_count"] = entry_count;
        Document("sound/player-config.json", config, 0);
        const auto id = SoundLoadBundleData(SND_PORT_CHARA, std::as_bytes(std::span(bundle)), &equipment);
        ASSERT_NE(id, static_cast<unsigned>(-1));
        EXPECT_EQ(sndGetSeDefVol(id, 0), 91);
        EXPECT_EQ(sndGetSeDefVol(id, 1), 83);

        equipment.stReset();
        EXPECT_EQ(sndGetSeDefVol(id, 0), 91);
        EXPECT_EQ(sndGetSeDefVol(id, 1), 83);
        sndInitPort(SND_PORT_CHARA);
    }
    CSnd.Exit();
}

constexpr auto cue_list = R"({"schema_version":1,"cues":[{"id":1,"file":"tone.wav","bus":"ambience","loop":true},{"id":2,"file":"tone.wav"}]})";

TEST_F(AudioAssetsTest, GeoraModVoicesAreScopedAndRouted) {
    auto dir = root / "GeoraMod/custom/audio/test";
    fs::create_directories(dir);
    std::ofstream(dir/"cues.json") << cue_list;
    fs::copy_file(dc::test::SampleFile(48000), dir/"tone.wav");
    EnablePack("custom");
    auto mixer = std::make_unique<audio::Mixer>(48000);
    audio::BusGains gains;
    gains[audio::Bus::Ambience] = .5f;
    mixer->SetMix(1.f, gains);
    game_audio::CueBudget budget;
    {
        game_audio::CueBank a(budget,*mixer), b(budget,*mixer);
        EXPECT_FALSE(a.Load("../test"));
        EXPECT_FALSE(a.Load("missing"));
        EXPECT_EQ(a.Execute(ct_audio_play(1,1,100,0)), CT_DENIED);
        ASSERT_TRUE(a.Load("test"));
        ASSERT_TRUE(b.Load("test"));
        EXPECT_EQ(a.Execute(ct_audio_play(0,1,100,0)), CT_INVALID);
        EXPECT_EQ(a.Execute(ct_audio_play(1,3,100,0)), CT_INVALID);
        EXPECT_EQ(a.Execute(ct_audio_play(1,1,-1,0)), CT_INVALID);
        EXPECT_EQ(a.Execute(ct_audio_play(1,1,100,101)), CT_INVALID);
        EXPECT_EQ(a.Execute(ct_audio_play(1,1,100,-100)), CT_GRANTED);
        EXPECT_EQ(b.Execute(ct_audio_stop(1)), CT_INVALID);
        std::array<float, 112> out{};
        mixer->Render(out.data(), 56);
        EXPECT_FLOAT_EQ(out[0], .4375f);
        EXPECT_FLOAT_EQ(out[1], 0);
        EXPECT_EQ(a.Execute(ct_audio_update(1,50,100)), CT_GRANTED);
        mixer->Render(out.data(), 56);
        EXPECT_FLOAT_EQ(out[0], 0);
        EXPECT_FLOAT_EQ(out[1], .21875f);
        EXPECT_EQ(a.Execute(ct_audio_stop(1)), CT_GRANTED);
        EXPECT_EQ(a.Execute(ct_audio_play(1,1,100,0)), CT_INVALID);
        EXPECT_EQ(b.Execute(ct_audio_play(1,2,100,0)), CT_GRANTED);
        mixer->Render(out.data(), 56);
        mixer->Render(out.data(), 56);
        b.Reap();
        EXPECT_EQ(budget.voices, 0u);
        EXPECT_EQ(b.Execute(ct_audio_update(1,50,0)), CT_INVALID);
        for (int i=2; i<=5; ++i) EXPECT_EQ(a.Execute(ct_audio_play(i,1,100,0)), CT_GRANTED);
        EXPECT_EQ(a.Execute(ct_audio_play(6,1,100,0)), CT_QUEUE_FULL);
        a.StopAll();
        EXPECT_EQ(a.Execute(ct_audio_update(5,100,0)), CT_INVALID);
        EXPECT_EQ(a.Execute(ct_audio_play(6,1,100,0)), CT_GRANTED);
    }
    EXPECT_EQ(budget.voices, 0u);
    EXPECT_EQ(budget.bytes, 0u);
    std::array<float, 2> silence{};
    mixer->Render(silence.data(), 1);
    EXPECT_EQ(silence[0], 0);
}

TEST_F(AudioAssetsTest, GeoraModInvalidManifestAndBoundedAudio) {
    auto dir = root / "GeoraMod/custom/audio/test";
    fs::create_directories(dir);
    fs::copy_file(dc::test::SampleFile(48000), dir/"tone.wav");
    game_audio::CueBudget budget;
    game_audio::CueBank a(budget);
    for (const auto &bad : {R"({"id":1,"file":"../tone.wav"})", R"({"id":1,"file":"x:bad.wav"})",
                             R"({"id":1,"file":"tone.wav","bus":"movie"})", R"({"id":65537,"file":"tone.wav"})",
                             R"({"id":1,"file":"tone.wav"},{"id":1,"file":"tone.wav"})",
                             R"({"id":1,"file":"tone.wav","loop":1})", R"({"id":1,"file":"missing.wav"})"}) {
        std::ofstream(dir/"cues.json") << R"({"schema_version":1,"cues":[)" << bad << "]}";
        EnablePack("custom");
        EXPECT_FALSE(a.Load("test")) << bad;
        EXPECT_EQ(budget.bytes, 0u);
    }
    const auto draft = datapacks::manager::Discover(root/"GeoraMod");
    const auto review = datapacks::manager::Validate(draft, datapacks::Base(), std::atomic_bool{false});
    ASSERT_EQ(review.errors.size(), 1u);
    EXPECT_TRUE(review.errors.front().contains("audio/test/missing.wav"));
    std::ofstream(dir/"cues.json") << cue_list;
    EnablePack("custom");
    std::vector<uint8_t> bytes;
    ASSERT_TRUE(datapacks::ReadFileBytes(dir/"tone.wav", bytes));
    EXPECT_FALSE(audio::LoadPackWave(bytes, 223, 5));
    EXPECT_TRUE(audio::LoadPackWave(bytes, 224, 5));
    budget.bytes = 32*1024*1024;
    EXPECT_FALSE(a.Load("test"));
    budget.bytes = 0;
    ASSERT_TRUE(a.Load("test"));
    budget.voices = 16;
    EXPECT_EQ(a.Execute(ct_audio_play(1,1,100,0)), CT_QUEUE_FULL);
}

TEST_F(AudioAssetsTest, GeoraModLoadOrderAndMusicFallback) {
    const std::string path = "snd2/bgm/bg_001.sound/sequences/bg_001_000";
    auto packs = root / "GeoraMod";
    for (auto name : {"low", "high", "broken"}) {
        auto dir = packs/name/"audio";
        fs::create_directories(dir/"test");
        std::ofstream(dir/"test/cues.json") << cue_list;
        auto wave = dir/"music"/(path+".wav");
        fs::create_directories(wave.parent_path());
        fs::copy_file(dc::test::SampleFile(48000), wave);
        if (std::string_view(name) == "high") {
            std::fstream out(wave, std::ios::binary|std::ios::in|std::ios::out);
            out.seekp(44);
            out.put(0x34);
            out.put(0x12);
        } else if (std::string_view(name) == "broken") {
            std::ofstream(wave) << "bad";
            std::ofstream(dir/"test/cues.json") << "{}";
        }
        fs::copy_file(wave, dir/"test/tone.wav");
    }
    std::ofstream(packs/"mods.json") << R"({"schema_version":1,"load_order":["low","high","broken"]})";
    datapacks::Load(root/"data");
    auto mixer = std::make_unique<audio::Mixer>(48000);
    game_audio::CueBudget budget;
    game_audio::CueBank bank(budget,*mixer);
    ASSERT_TRUE(bank.Load("test"));
    ASSERT_EQ(bank.Execute(ct_audio_play(1,2,100,0)), CT_GRANTED);
    float frame[2]{};
    mixer->Render(frame,1);
    EXPECT_FLOAT_EQ(frame[0], 0x1234 / 32768.f);
    auto request = game_audio::ModMusic(path+".json");
    ASSERT_TRUE(request);
    for (int i=0; i<200 && !request->ready.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ASSERT_TRUE(request->Get());
    EXPECT_EQ(request->Get()->samples.front(), 0x1234);
    bank.StopAll();
    // The real scene driver passes the published JSON name at SQ_Play.
    // No instrument bank is loaded, so only the replacement can make sound.
    CSnd.Init(0,0,0,0);
    struct DriverCleanup { ~DriverCleanup() { CSnd.Exit(); } } cleanup;
    auto &driver = audio::DefaultMixer();
    driver.SetMix(1.f, {});
    ASSERT_EQ(SoundLoadSequenceJson(0, dc::test::MakeSequenceJson(60,100,960), (path+".json").c_str()), 0);
    CSnd.SQ_Play(0,0,256);
    driver.Render(frame,1);
    EXPECT_FLOAT_EQ(frame[0], 0x1234 / 32768.f);
    audio::BusGains levels;
    levels[audio::Bus::Music] = 0;
    driver.SetMix(1.f, levels);
    driver.Render(frame,1);
    EXPECT_EQ(frame[0], 0.f);
    driver.SetMix(1.f, {});
    auto failed = std::make_shared<audio::PendingTrack>();
    failed->ready = true;
    mixer->SetPendingStream(0, failed, request);
    mixer->SetVolume(0, audio::kFullPortVolume);
    mixer->Play(0);
    mixer->Render(frame,1);
    mixer->Render(frame,1);
    EXPECT_FLOAT_EQ(frame[0], .875f); // Adopt the fallback one sample into the song.
    datapacks::Clear();
    EXPECT_FALSE(game_audio::ModMusic(path+".json"));
    EXPECT_EQ(request->Get()->samples.front(), 0x1234);
}

TEST_F(AudioAssetsTest, GeoraModReviewChecksBankAndRecordingTargetsInDraftOrder) {
    namespace manager = datapacks::manager;
    const auto pack = root / "GeoraMod/custom";
    const auto sample = "snd2/example.sound/samples/0.wav";
    const auto bank = "snd2/example.sound/bank.json";
    const auto music = "audio/music/snd2/bgm/test.sound/sequences/unknown.wav";
    for (auto target : {sample, music}) {
        fs::create_directories((pack / target).parent_path());
        fs::copy_file(dc::test::SampleFile(48000), pack / target);
    }
    fs::create_directories((root / "data" / bank).parent_path());
    auto write = [&](const fs::path &path, int frames) {
        std::ofstream(path) << nlohmann::json{{"vags", {{{"wav", sample}, {"loop_end", frames}}}}};
    };
    write(root / "data" / bank, 80);
    EnablePack("custom");
    const auto draft = manager::Discover(root / "GeoraMod");
    const std::atomic_bool cancel{false};
    const auto listing = manager::Browse(draft, cancel);
    ASSERT_EQ(listing.size(), 1u);
    EXPECT_EQ(listing[0].recordings, 2u);
    const auto bad = manager::Validate(draft, datapacks::Base(), cancel);
    ASSERT_EQ(bad.errors.size(), 1u);
    EXPECT_TRUE(bad.errors[0].contains("80 frames")) << bad.errors[0];
    ASSERT_EQ(bad.warnings.size(), 1u);
    EXPECT_TRUE(bad.warnings[0].contains("missing sequence"));
    write(pack / bank, 56);
    const auto sequence = pack / "snd2/bgm/test.sound/sequences/unknown.json";
    fs::create_directories(sequence.parent_path());
    std::ofstream(sequence) << "{}";
    const auto valid = manager::Validate(draft, datapacks::Base(), cancel);
    EXPECT_EQ(valid.recordings, 2u);
    EXPECT_TRUE(valid.errors.empty());
    EXPECT_TRUE(valid.warnings.empty());
    fs::create_directories(pack / "sound");
    std::ofstream(pack / "sound/1.wav") << "not a waveform";
    const auto broken = manager::Validate(draft, datapacks::Base(), cancel);
    ASSERT_EQ(broken.errors.size(), 1u);
    EXPECT_TRUE(broken.errors.front().contains("unreadable WAV"));
}

TEST_F(AudioAssetsTest, GeoraModAmbienceUsesEnvironmentBusAndPreviewDoesNotReplaceMusic) {
    const std::string key = "snd2/env/sr_600.sound/sequences/sr_600_000";
    const auto file = root / "GeoraMod/custom/audio/ambience" / (key + ".wav");
    fs::create_directories(file.parent_path());
    fs::copy_file(dc::test::SampleFile(48000), file);
    EnablePack("custom");
    auto preview = game_audio::DecodePreview(vfs::HostFile(file));
    ASSERT_TRUE(preview);
    EXPECT_FALSE(preview->loop);
    auto request = game_audio::ModMusic(key + ".json");
    ASSERT_TRUE(request);
    for (int i=0; i<200 && !request->ready.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ASSERT_TRUE(request->Get());
    EXPECT_TRUE(request->Get()->loop);
    EXPECT_FALSE(game_audio::ModMusic("snd2/bgm/sr_600.sound/sequences/sr_600_000.json"));
    CSnd.Init(0,0,0,0);
    struct Cleanup { ~Cleanup() { CSnd.Exit(); audio::DefaultMixer().SetMix(1.f, {}); } } cleanup;
    ASSERT_EQ(SoundLoadSequenceJson(0, dc::test::MakeSequenceJson(60,100,960), (key+".json").c_str()), 0);
    CSnd.SQ_Play(0,0,256);
    auto &driver = audio::DefaultMixer();
    audio::BusGains gains;
    gains[audio::Bus::Music] = 0;
    driver.SetMix(1.f, gains);
    float frame[2]{};
    driver.Render(frame, 1);
    EXPECT_FLOAT_EQ(frame[0], .875f);
    gains[audio::Bus::Ambience] = 0;
    driver.SetMix(1.f, gains);
    driver.Render(frame, 1);
    EXPECT_EQ(frame[0], 0.f);
}

TEST_F(AudioAssetsTest, GeoraModExternalCuePlugin) {
    const auto *profile = std::getenv("DC2_TEST_AUDIO_PLUGIN");
    if (!profile) GTEST_SKIP();
    namespace plugins = dc2::plugins;
    struct Cleanup { ~Cleanup() { plugins::Shutdown(); } } cleanup;
    datapacks::Load(fs::path(profile)/"data");
    auto draft = datapacks::manager::Discover(fs::path(profile)/"GeoraMod");
    auto review = datapacks::manager::Validate(draft, datapacks::Base(), std::atomic_bool{false});
    ASSERT_TRUE(review.complete);
    ASSERT_TRUE(review.errors.empty()) << review.errors.front();
    EXPECT_EQ(review.assets.size(), 2u);
    plugins::Start(profile);
    ASSERT_EQ(plugins::Report().size(), 1u);
    ASSERT_TRUE(plugins::Report()[0].loaded) << plugins::Report()[0].detail;
    auto &mixer = audio::DefaultMixer();
    mixer.Reset();
    mixer.SetStereo(true);
    mixer.SetMix(1.f, {});
    auto render = [&]() {
        std::array<float,2> frame{};
        mixer.Render(frame.data(),1);
        return frame;
    };
    for (int i=0; i<20; ++i) {
        plugins::Enter(true);
        plugins::Observe({.kind=dc2::events::Kind::FloorEnter});
        EXPECT_GT(render()[0],0.f);
        plugins::Observe({.kind=dc2::events::Kind::FloorClear});
        auto frame = render();
        EXPECT_EQ(frame[0],0.f);
        EXPECT_GT(frame[1],0.f);
        if (i%2) {
            plugins::Observe({.kind=dc2::events::Kind::FloorExit});
            EXPECT_EQ(render()[1],0.f);
        }
        plugins::Leave();
        EXPECT_EQ(render()[1],0.f);
        ASSERT_TRUE(plugins::Report()[0].loaded);
    }
}

TEST_F(AudioAssetsTest, WaveOverrideWinsAndMalformedReplacementFallsBack) {
    const auto base = dc::test::SampleFile(48000);
    fs::copy_file(base, root / "data/sound/test.wav");
    const auto replacement = root / "GeoraMod/custom/sound/test.wav";
    fs::create_directories(replacement.parent_path());
    fs::copy_file(base, replacement);
    {
        std::fstream out(replacement, std::ios::binary | std::ios::in | std::ios::out);
        out.seekp(44);
        out.put(0x34);
        out.put(0x12);
    }
    EnablePack("custom");
    std::string error;
    auto        track = LoadAudioTrack("sound/test.wav", error);
    ASSERT_NE(track, nullptr);
    EXPECT_EQ(track->samples[0], 0x1234);
    EXPECT_EQ(track->source_channels, 1);
    std::ofstream(replacement, std::ios::binary) << "invalid WAV";
    track = LoadAudioTrack("sound/test.wav", error);
    ASSERT_NE(track, nullptr);
    EXPECT_EQ(track->samples[0], 28672);
}

TEST_F(AudioAssetsTest, SelfContainedH264AacMp4OverrideAndInvalidFallback) {
    const fs::path fixtures = fs::path(SDL_GetBasePath()) / "fixtures";
    const auto     base = root / "data/movie/test.mp4";
    fs::create_directories(base.parent_path());
    fs::copy_file(fixtures / "movie.mp4", base);
    const auto replacement = root / "GeoraMod/custom/movie/test.mp4";
    fs::create_directories(replacement.parent_path());
    fs::copy_file(fixtures / "movie_h264_aac.mp4", replacement);
    EnablePack("custom");
    video::MoviePlayer reference;
    video::MoviePlayer player;
    ASSERT_TRUE(reference.Open(fixtures / "movie_h264_aac.mp4", true));
    ASSERT_TRUE(player.Open("movie/test.mp4", true));
    ASSERT_NE(player.Audio(), nullptr);
    EXPECT_EQ(player.Rgba(), reference.Rgba());
    EXPECT_EQ(player.Audio()->samples, reference.Audio()->samples);
    std::ofstream(replacement, std::ios::binary) << "invalid MP4";
    ASSERT_TRUE(reference.Open(fixtures / "movie.mp4", true));
    ASSERT_TRUE(player.Open("movie/test.mp4", true));
    EXPECT_EQ(player.Rgba(), reference.Rgba());
    EXPECT_EQ(player.Audio()->Frames(), 5760);
}
} // namespace
