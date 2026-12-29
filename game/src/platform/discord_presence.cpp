#include "platform/discord_presence.hpp"
#include "log/log.hpp"
#include <atomic>
#include <chrono>
#include <memory>
#ifdef CT_DISCORD_SDK
#include "platform/discord_sdk.hpp"
#endif
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <thread>
#include <nlohmann/json.hpp>
#include <windows.h>

namespace discord_presence {
namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
using Json = nlohmann::json;
#ifdef CT_DISCORD_SDK
std::mutex guard;
Status current;
std::atomic<bool> stopping{false};
std::thread worker;
Clock::time_point sample;

// Keep the SDK loaded for process lifetime. Its callbacks are pumped only on the worker.
SocialSdk sdk;
struct Reply {
    uint64_t id;
    bool complete = false;
    bool success = false;
};

void OnUpdate(Discord_ClientResult *result, void *data) {
    auto &reply = **static_cast<std::shared_ptr<Reply> *>(data);
    reply.success = sdk.ClientResult_Successful(result);
    reply.complete = true;
    if (reply.success)
        CT_LOG_FILE_INFO("discord: SDK acknowledged update {}", reply.id);
    else
        CT_LOG_FILE_INFO("discord: SDK update {} failed (code {})", reply.id, sdk.ClientResult_ErrorCode(result));
    // The callback receives ownership, as in Discord's discordpp.h wrapper.
    sdk.ClientResult_Drop(result);
}

void Run() {
    Discord_Client client{};
    sdk.Client_Init(&client);
    sdk.Client_SetApplicationId(&client, 1586272120898330646ULL);
    const auto start = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    Clock::time_point next{}, refresh{};
    Status sent;
    uint64_t sequence = 0;
    std::shared_ptr<Reply> pending;
    while (!stopping) {
        sdk.RunCallbacks();
        const auto now = Clock::now();
        if (pending && (pending->complete || now >= next)) {
            if (!pending->complete) CT_LOG_FILE_INFO("discord: SDK activity timed out");
            if (!pending->success) sent = {};
            pending.reset();
        }
        if (now >= next) {
            Status status;
            {
                std::lock_guard lock(guard);
                status = current;
            }
            // Refresh unchanged presence after desktop client restarts.
            if (!status.details.empty() && (status != sent || now >= refresh)) {
                Discord_Activity activity{};
                sdk.Activity_Init(&activity);
                sdk.Fill(activity, status, start);
                pending = std::make_shared<Reply>(Reply{++sequence});
                CT_LOG_FILE_INFO("discord: SDK update {} (artwork {}, actor {})", sequence, status.location, status.actor);
                sdk.Client_UpdateRichPresence(&client, &activity, OnUpdate,
                    [](void *p) { delete static_cast<std::shared_ptr<Reply> *>(p); },
                    new std::shared_ptr<Reply>(pending));
                sdk.Activity_Drop(&activity);
                sent = std::move(status);
                next = now + 15s;
                refresh = now + 60s;
            }
        }
        std::this_thread::sleep_for(50ms);
    }
    sdk.Client_ClearRichPresence(&client);
    sdk.RunCallbacks();
    sdk.Client_Drop(&client);
    sdk.ResetCallbacks();
}
}

bool Start(const std::filesystem::path &profile) {
    if (worker.joinable()) return false;
    std::ifstream file(profile / "launcher.json");
    if (!file) return false;
    auto config = Json::parse(file, nullptr, false);
    if (!config.is_object() || config["discord_enabled"] != true) return false;
    static const bool loaded = sdk.Load();
    if (!loaded) {
        CT_LOG_FILE_INFO("discord: Social SDK missing or incompatible, presence disabled");
        return false;
    }
    current = {};
    sample = {};
    stopping = false;
    try { worker = std::thread(Run); }
    catch (const std::system_error &) { return false; }
    CT_LOG_FILE_INFO("discord: Rich Presence enabled");
    std::atexit(Stop);
    return true;
}

#else
}
bool Start(const std::filesystem::path &) { return false; }
#endif

std::string Dungeon(int stage, int floor, bool back_room) {
    static constexpr const char *names[] = {"Underground Channel", "Rainbow Butterfly Wood", "Starlight Canyon",
        "Ocean's Roar Cave", "Mount Gundor", "Moon Flower Palace", "Zelmite Mine"};
    if (stage < 0 || stage >= static_cast<int>(std::size(names))) return "Exploring a dungeon";
    std::string details = names[stage];
    if (floor > 0) details += " · Floor " + std::to_string(floor);
    if (back_room) details += " · Back room";
    return details;
}

bool Due() {
#ifdef CT_DISCORD_SDK
    if (!worker.joinable() || Clock::now() < sample) return false;
    sample = Clock::now() + 1s;
    return true;
#else
    return false;
#endif
}

std::string DungeonArt(int stage) {
    static constexpr const char *keys[] = {"channel", "butterfly", "canyon", "cave", "gundor", "palace", "zelmite"};
    return stage >= 0 && stage < static_cast<int>(std::size(keys)) ? keys[stage] : "";
}

std::string MapArt(int map, int area) {
    // map1.cfg.json: future towns share their parent region, while many
    // interiors and event copies have no area. Resolve those first.
    switch (map) {
        case 17: case 121: case 122: case 172: return "brinks";
        case 18: case 23: return "blackstone";
        case 24: case 56: case 91: return "falls";
        case 25: return "jurak";
        case 26: case 101: case 112: case 140: return "temple";
        case 39: case 40: case 94: return "circus";
        case 55: case 63: case 66: return "channel";
        case 57: case 157: case 181: return "butterfly";
        case 58: case 59: case 60: case 163: case 164: case 165: case 182: return "canyon";
        case 61: case 62: case 154: return "lighthouse";
        case 64: case 80: case 111: case 166: case 183: return "cave";
        case 73: case 74: return "carpenterion";
        case 76: case 77: case 78: case 124: case 126: case 128: case 150: case 155:
        case 168: case 169: case 170: case 176: case 177: case 180: case 186: case 187: case 188:
            return "palace";
        case 79: case 88: case 92: case 93: case 167: case 184: return "gundor";
        case 82: case 110: case 113: case 114: case 131: case 141: case 142: case 159: return "luna";
        case 85: return "heim";
        case 90: return "shigura";
        case 95: case 96: return "frenzy";
        case 99: return "fishing";
        case 102: case 143: case 144: case 156: return "workshop";
        case 104: case 105: case 149: case 151: case 153: return "paznos";
        case 106: case 108: case 120: return "ixion";
        case 115: return "sindain";
        case 125: case 158: return "spiral";
        case 129: case 130: return "raybrandt";
        case 152: case 160: case 161: case 171: case 173: case 174: case 175: case 185: return "zelmite";
    }
    switch (area) {
        case 1: return "brinks";
        case 2: return "sindain";
        case 3: return "valley";
        case 4: return "veniccio";
        case 5: return "heim";
        case 6: return "kazarov";
        case 7: return "palace";
        default: return "";
    }
}

void Update(std::string details, std::string state, std::string location, int actor) {
#ifdef CT_DISCORD_SDK
    std::lock_guard lock(guard);
    current = {std::move(details), std::move(state), std::move(location), actor};
#endif
}

void Stop() {
#ifdef CT_DISCORD_SDK
    stopping = true;
    if (worker.joinable()) worker.join();
#endif
}
}
