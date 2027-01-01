#include "platform/native_plugins.hpp"
#include "platform/gameplay_services.hpp"
#include "platform/pack_manager.hpp"
#include "platform/profile_document.hpp"
#include "log/log.hpp"
#define CT_HOST_BUILD
#include "chronicle_plugin.h"
#include "georamod_audio.h"
#include "audio/mod_cues.hpp"
#include "platform/wasm_guest.hpp"
#include "developer.hpp"
#include <chrono>
#include <cstdlib>
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <format>
#include <memory>
#include <set>
#include <stdexcept>
#include <utility>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

namespace dc2::plugins {
namespace {
namespace fs = std::filesystem;
using json = nlohmann::json;
static_assert(sizeof(void *) == 8 && sizeof(ct_event) == 80 && sizeof(ct_command) == 20);
static_assert(sizeof(ct_host) == 24 && sizeof(ct_plugin) == 40);
constexpr size_t max_plugins = 32;
constexpr size_t max_pending = 64;

struct Entry {
    explicit Entry(game_audio::CueBudget &budget) : sounds(budget) {}
    game_audio::CueBank sounds;
    std::unique_ptr<Guest> guest;
    gm_exchange exchange{};
    unsigned fuel = 10000; // initialization only, independent of gameplay
    HMODULE dll = nullptr;
    ct_plugin api{};
    ct_host host{};
    size_t row = 0;
    bool failed = false;
    ~Entry() {
        sounds.StopAll();
        if (!dll) return;
        if (api.shutdown && !failed) {
            try { api.shutdown(); } catch (...) { std::fputs("plugins: shutdown failed\n", stderr); }
        }
        FreeLibrary(dll);
    }
};

struct Pending {
    Entry *owner;
    ct_command command;
};

struct Runtime {
    fs::path state_path;
    std::optional<json> state;
    fs::path preferences;
    std::optional<json> saved;
    std::vector<Status> rows;
    game_audio::CueBudget audio_budget;
    std::vector<std::unique_ptr<Entry>> entries;
    std::array<Pending, max_pending> pending{};
    size_t count = 0;
    uint64_t serial = 0;
    uint32_t mode = 0;
    bool retiring = false;
    bool applying = false;
    bool measure = false;
    unsigned guest_share = 0;
    ~Runtime() {
        Leave();
        while (!entries.empty()) entries.pop_back();
    }
};

// Initialized on first use, after host logging. Also unload on frame-capped std::exit.
Runtime &State() {
    static Runtime runtime;
    return runtime;
}

void CT_CALL Log(const char *message) {
    if (!message) return;
    char text[257]{};
    for (size_t i=0; i<256 && message[i]; ++i)
        text[i] = message[i] >= ' ' && message[i] <= '~' ? message[i] : '?';
    std::fprintf(stderr, "plugins: %s\n", text);
    CT_LOG_FILE_INFO("plugins: {}", text);
}

struct File {
    HANDLE value;
    ~File() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

// Hold a non-write/non-delete-shared handle from verification through LoadLibraryEx.
std::string Digest(HANDLE file, std::vector<unsigned char> *bytes) {
    LARGE_INTEGER size{};
    BY_HANDLE_FILE_INFORMATION info{};
    if (file == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
        !GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > (bytes ? 65536 : 64*1024*1024))
        throw std::runtime_error("Missing, linked or oversized plugin");
    struct Hash {
        BCRYPT_ALG_HANDLE alg = nullptr;
        BCRYPT_HASH_HANDLE hash = nullptr;
        ~Hash() {
            if (hash) BCryptDestroyHash(hash);
            if (alg) BCryptCloseAlgorithmProvider(alg, 0);
        }
    } h;
    if (BCryptOpenAlgorithmProvider(&h.alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0 ||
        BCryptCreateHash(h.alg, &h.hash, nullptr, 0, nullptr, 0, 0) != 0)
        throw std::runtime_error("SHA-256 unavailable");
    std::array<unsigned char, 16384> buf;
    DWORD n = 0;
    do {
        if (!ReadFile(file, buf.data(), DWORD(buf.size()), &n, nullptr) ||
            (n && BCryptHashData(h.hash, buf.data(), n, 0) != 0))
            throw std::runtime_error("Plugin read error");
        if (bytes) bytes->insert(bytes->end(), buf.begin(), buf.begin()+n);
    } while (n);
    unsigned char digest[32];
    if (BCryptFinishHash(h.hash, digest, sizeof(digest), 0) != 0)
        throw std::runtime_error("DLL hash error");
    std::string result;
    for (auto b : digest) result += std::format("{:02x}", b);
    return result;
}

bool Identifier(const std::string &id) {
    return !id.empty() && id.size() <= 48 && id.front() != '.' && id.back() != '.' &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-.") == std::string::npos;
}

int Number(const json &v, int low, int high) {
    if (!v.is_number_integer() || v < low || v > high) throw std::runtime_error("Number outside schema bounds");
    return v.get<int>();
}

std::string Label(const json &v) {
    auto text = v.get<std::string>();
    if (text.empty() || text.size() > 32 || std::ranges::any_of(text, [](unsigned char c) { return c < 32; }))
        throw std::runtime_error("Invalid settings label");
    return text;
}

int Decode(const Setting &field, const json &value) {
    if (field.type == CT_BOOL) return int(value.get<bool>());
    if (field.type == CT_CHOICE) {
        const auto it = std::ranges::find(field.choices, value.get<std::string>());
        if (it == field.choices.end()) throw std::runtime_error("Unknown choice");
        return int(it - field.choices.begin());
    }
    const int n = Number(value, field.minimum, field.maximum);
    if ((n-field.minimum) % field.step) throw std::runtime_error("Invalid setting step");
    return n;
}

void ReadSettings(Status &row, const json &spec) {
    auto &s = State();
    if (spec.contains("version")) row.version = Number(spec.at("version"), 1, INT_MAX);
    if (spec.contains("requires")) {
        const auto &deps = spec.at("requires");
        if (!deps.is_object() || deps.size() > max_plugins) throw std::runtime_error("Invalid requirements");
        bool ready = true;
        for (const auto &[id, minimum] : deps.items()) {
            if (!Identifier(id)) throw std::runtime_error("Invalid dependency ID");
            const int version = Number(minimum, 1, INT_MAX);
            const auto match = std::ranges::find_if(s.rows, [&](const Status &p) { return p.loaded && p.id == id; });
            const bool ok = match != s.rows.end() && match->version >= version;
            ready &= ok;
            row.dependencies.push_back(std::format("{} v{}+   {}", id, version,
                match == s.rows.end() ? "Enable earlier" : std::format("{} v{}", ok ? "Ready" : "Update", match->version)));
        }
        if (!ready) throw std::runtime_error("Unmet plugin requirements");
    }
    if (!spec.contains("settings")) return;
    const auto &schema = spec.at("settings");
    if (!schema.is_array() || schema.size() > 32) throw std::runtime_error("Invalid settings list");
    if (!s.saved || (s.saved->contains("schema_version") && s.saved->at("schema_version") != 1) ||
        (s.saved->contains("plugins") && !s.saved->at("plugins").is_object()))
        throw std::runtime_error("Check georamod.json");
    const auto values = s.saved->value("plugins", json::object()).value(row.id, json::object());
    if (!values.is_object()) throw std::runtime_error("Check saved plugin settings");
    std::set<std::string> keys;
    for (const auto &def : schema) {
        Setting f;
        f.key = def.at("key").get<std::string>();
        if (!Identifier(f.key) || !keys.insert(f.key).second) throw std::runtime_error("Invalid or duplicate setting");
        f.label = Label(def.at("label"));
        const auto &type = def.at("type");
        if (type == "bool") f.type = CT_BOOL;
        else if (type == "int") {
            f.type = CT_INTEGER;
            f.minimum = Number(def.at("min"), -1000000, 1000000);
            f.maximum = Number(def.at("max"), f.minimum+1, 1000000);
            if (def.contains("step")) f.step = Number(def.at("step"), 1, f.maximum-f.minimum);
            if ((f.maximum-f.minimum) % f.step) throw std::runtime_error("Uneven setting range");
        } else if (type == "choice") {
            f.type = CT_CHOICE;
            const auto &options = def.at("choices");
            if (!options.is_array() || options.size() < 2 || options.size() > 32)
                throw std::runtime_error("Invalid choices");
            for (const auto &option : options) {
                const auto text = Label(option);
                if (std::ranges::find(f.choices, text) != f.choices.end()) throw std::runtime_error("Repeated choice");
                f.choices.push_back(text);
            }
            f.maximum = int(f.choices.size())-1;
        } else throw std::runtime_error("Invalid setting type");
        f.value = f.initial = Decode(f, def.at("default"));
        if (values.contains(f.key)) {
            try { f.value = Decode(f, values.at(f.key)); }
            catch (const std::exception &) { Log("Invalid saved setting. Using default."); }
        }
        row.settings.push_back(std::move(f));
    }
}

// One small document per profile. Guests never supply paths or JSON, and a
// malformed or concurrently edited document must survive an attempted save.
std::optional<json> ReadGuestState(const fs::path &path) {
    const auto attrs = GetFileAttributesW(path.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
        return std::nullopt;
    return profile::ReadObject(path);
}

void SaveGuestState() {
    auto &s = State();
    if (!s.state) return;
    auto next = *s.state;
    for (const auto &e : s.entries) {
        if (e->guest && !e->failed) next[s.rows[e->row].id] = e->exchange.state;
    }
    if (next == *s.state) return;
    if (next.dump(4).size() >= 1024*1024) throw std::runtime_error("Wasm state too large");
    // A short-lived reader can prevent a Windows replace. Retry only at
    // mode exit and compare again every time. Never roll back an editor.
    for (DWORD delay : {0u, 2u, 8u, 24u, 50u}) {
        if (delay) Sleep(delay);
        auto current = ReadGuestState(s.state_path);
        if (!current) continue;
        if (current != s.state) throw std::runtime_error("Wasm state changed externally");
        if (profile::WriteObject(s.state_path, next)) {
            s.state = std::move(next);
            if (delay) std::fputs("plugins: Wasm state saved after retry\n", stderr);
            return;
        }
    }
    throw std::runtime_error("Wasm state write failed");
}

#ifdef CT_GEORAMOD_WASM
void StartGuest(Entry &entry, const Status &row, std::vector<unsigned char> bytes) {
    auto &s = State();
    if (!s.state) s.state = ReadGuestState(s.state_path);
    if (!s.state) throw std::runtime_error("Check georamod-wasm-state.json");
    auto &box = entry.exchange;
    if (s.state->contains(row.id)) {
        const auto &words = s.state->at(row.id);
        if (!words.is_array() || words.size()!=8) throw std::runtime_error("Invalid Wasm state");
        for (size_t i=0; i<8; ++i) {
            if (!words[i].is_number_unsigned() || words[i].get<uint64_t>() > UINT32_MAX)
                throw std::runtime_error("Invalid Wasm state word");
            box.state[i] = words[i].get<uint32_t>();
        }
    }
    entry.guest = OpenGuest(std::move(bytes));
    box.abi = GM_ABI;
    box.phase = GM_INIT;
    box.permissions = entry.host.permissions;
    for (const auto &setting : row.settings) box.settings[box.setting_count++] = setting.value;
    entry.guest->Invoke(box, entry.fuel);
}
#endif

void Load(const fs::path &dir, const json &spec, std::set<std::string> &seen) {
    auto &s = State();
    auto &row = s.rows.back();
    const auto id = spec.at("id").get<std::string>();
    if (!Identifier(id))
        throw std::runtime_error("Invalid plugin ID");
    row.id = id;
    const auto runtime = spec.value("runtime", std::string("native"));
    if (runtime != "native" && runtime != "wasm") throw std::runtime_error("Unknown plugin runtime");
    row.wasm = runtime == "wasm";
    if (!seen.insert(id).second) throw std::runtime_error("Duplicate ID");
    if (!spec.at("enabled").is_boolean()) throw std::runtime_error("Invalid enabled flag");
    if (spec.at("enabled") == false) {
        row.detail = "Disabled";
        return;
    }
    if (!spec.at("abi").is_number_integer() || spec.at("abi") != CT_PLUGIN_ABI)
        throw std::runtime_error("Unsupported ABI");
    if (spec.contains("allow_reward") && !spec["allow_reward"].is_boolean())
        throw std::runtime_error("Invalid reward permission");
    const bool reward = spec.value("allow_reward", false);
    auto pin = spec.at("sha256").get<std::string>();
    if (pin.size()!=64 || pin.find_first_not_of("0123456789abcdefABCDEF")!=pin.npos)
        throw std::runtime_error("Invalid SHA-256 pin");
    for (auto &c : pin) if (c >= 'A' && c <= 'F') c += 'a' - 'A';
    if (GetFileAttributesW(dir.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
        throw std::runtime_error("Missing or linked plugin folder");
    const auto path = dir / (id + (row.wasm ? ".wasm" : ".dll"));
    File locked{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    std::vector<unsigned char> bytes;
    if (Digest(locked.value, row.wasm ? &bytes : nullptr) != pin)
        throw std::runtime_error(row.wasm ? "Wasm changed. Check SHA-256" : "DLL changed. Check SHA-256");
    ReadSettings(row, spec);
    auto entry = std::make_unique<Entry>(s.audio_budget);
    entry->row = s.rows.size()-1;
    entry->host = {sizeof(ct_host), CT_PLUGIN_ABI, reward ? uint32_t(CT_ALLOW_REWARD) : 0u, Log};
    if (entry->sounds.Load(id)) entry->host.permissions |= CT_AUDIO_READY;
    if (row.wasm) {
#ifdef CT_GEORAMOD_WASM
        const char *disabled = std::getenv("DC2_DISABLE_WASM");
        if (disabled && std::string_view(disabled) == "1")
            throw std::runtime_error("Wasm disabled by environment");
        StartGuest(*entry, row, std::move(bytes));
        row.detail = reward ? "Wasm / Supply rewards" : "Wasm / Read only";
        if (entry->host.permissions & CT_AUDIO_READY) row.detail = reward ? "Wasm / Rewards + audio" : "Wasm / Audio";
        s.entries.push_back(std::move(entry));
        row.loaded = true;
        return;
#else
        throw std::runtime_error("Wasm support not built");
#endif
    }
    entry->dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!entry->dll) throw std::runtime_error("Cannot load x64 DLL or dependencies");
    using Init = int32_t (CT_CALL *)(const ct_host *, ct_plugin *);
    auto init = std::bit_cast<Init>(GetProcAddress(entry->dll, "ct_plugin_init"));
    if (!init) throw std::runtime_error("Missing ct_plugin_init");
    if (!row.settings.empty()) {
        auto configure = std::bit_cast<ct_configure_fn>(GetProcAddress(entry->dll, "ct_plugin_configure"));
        if (!configure) throw std::runtime_error("Missing ct_plugin_configure");
        std::vector<ct_setting> values;
        for (const auto &setting : row.settings)
            values.push_back({setting.key.c_str(), setting.type, setting.value});
        if (configure(values.data(), uint32_t(values.size())) != 1)
            throw std::runtime_error("Plugin rejected settings");
    }
    ct_plugin result{};
    if (init(&entry->host, &result) != 1) throw std::runtime_error("Plugin declined startup");
    if (result.size != sizeof(result) || result.abi != CT_PLUGIN_ABI || !result.on_event ||
        !result.id || std::strncmp(result.id, id.c_str(), id.size()+1) != 0)
        throw std::runtime_error("Wrong ABI, ID or callbacks");
    entry->api = result;
    row.detail = reward ? "Active   /   Supply rewards" : "Active   /   Read only";
    if (entry->host.permissions & CT_AUDIO_READY) row.detail = reward ? "Active / Rewards + audio" : "Active / Audio";
    row.loaded = true;
    s.entries.push_back(std::move(entry));
}

void Fault(Entry &entry, const char *reason = "Callback failed") noexcept {
    entry.failed = true;
    entry.sounds.StopAll();
    auto &row = State().rows[entry.row];
    row.loaded = false;
    row.detail = reason;
    std::fprintf(stderr, "plugins: disabled %s (%s)\n", row.id.c_str(), reason);
}

void Result(Entry &entry, uint32_t request, uint32_t status) noexcept {
    if (entry.guest && !entry.failed) {
        auto &box = entry.exchange;
        box.phase = GM_RESULT;
        box.request_id = request;
        box.result = status;
        box.event = {};
        box.command = {};
        try { entry.guest->Invoke(box, entry.fuel); }
        catch (const std::runtime_error &e) { Fault(entry, e.what()); }
        catch (...) { Fault(entry); }
        return;
    }
    if (entry.failed || !entry.api.on_result) return;
    try { entry.api.on_result(request, status); } catch (...) { Fault(entry); }
}

uint32_t Validate(const Entry &entry, const ct_event &event, const ct_command &cmd) {
    const auto &s = State();
    if (!(entry.host.permissions & CT_ALLOW_REWARD) || s.retiring || s.applying ||
        !(event.kind == CT_FLOOR_CLEAR || event.kind == CT_SPHEDA_WIN ||
          (event.kind == CT_MONSTER_DEFEATED && event.credited)))
        return CT_DENIED;
    if (cmd.size != sizeof(cmd) || cmd.kind != CT_GRANT_SUPPLY || cmd.quantity < 1 || cmd.quantity > 9 ||
        (cmd.item != CT_REPAIR_POWDER && cmd.item != CT_GUN_REPAIR_POWDER &&
         cmd.item != CT_STAMINA_DRINK && cmd.item != CT_RESURRECTION_POWDER))
        return CT_INVALID;
    return s.count >= max_pending ? CT_QUEUE_FULL : 0;
}

void Send(const ct_event &event) noexcept {
    auto &s = State();
    for (const auto &entry : s.entries) {
        if (entry->failed) continue;
        ct_command cmd{sizeof(ct_command)};
        const auto copy = event;
        auto &row = s.rows[entry->row];
        const bool timed = s.measure || dev::profile_ticks;
        using Clock = std::chrono::steady_clock;
        const auto start = timed ? Clock::now() : Clock::time_point{};
        try {
            if (entry->guest) {
                auto &box = entry->exchange;
                box.phase = GM_EVENT;
                box.request_id = box.result = 0;
                box.event = copy;
                box.command = cmd;
                entry->guest->Invoke(box, entry->fuel);
                cmd = box.command;
            } else entry->api.on_event(&copy, &cmd);
        }
        catch (const std::runtime_error &e) {
            Fault(*entry, entry->guest ? e.what() : "Callback failed");
            continue;
        }
        catch (...) { Fault(*entry); continue; }
        if (timed) {
            const uint64_t ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
            ++row.events;
            row.total_ns += ns;
            row.peak_ns = std::max(row.peak_ns, ns);
        }
        if (cmd.kind == CT_NONE) continue;
        if (cmd.kind >= CT_AUDIO_PLAY_V1 && cmd.kind <= CT_AUDIO_STOP_V1) {
            uint32_t result = CT_DENIED;
            try {
                if (s.mode && !s.retiring) result = entry->sounds.Execute(cmd);
            } catch (...) { result = CT_REJECTED; }
            Result(*entry, cmd.request_id, result);
            continue;
        }
        if (const auto reason = Validate(*entry, event, cmd))
            Result(*entry, cmd.request_id, reason);
        else
            s.pending[s.count++] = {entry.get(), cmd};
    }
}

uint32_t KindId(events::Kind kind) {
    // Freeze public IDs independently of internal enum order.
    switch (kind) {
    case events::Kind::FloorEnter: return CT_FLOOR_ENTER;
    case events::Kind::FloorExit: return CT_FLOOR_EXIT;
    case events::Kind::FloorClear: return CT_FLOOR_CLEAR;
    case events::Kind::MonsterHpLost: return CT_MONSTER_HP_LOST;
    case events::Kind::LethalHit: return CT_LETHAL_HIT;
    case events::Kind::MonsterDefeated: return CT_MONSTER_DEFEATED;
    case events::Kind::CharacterDamaged: return CT_CHARACTER_DAMAGED;
    case events::Kind::HitKo: return CT_HIT_KO;
    case events::Kind::Death: return CT_DEATH;
    case events::Kind::ItemAcquired: return CT_ITEM_ACQUIRED;
    case events::Kind::ItemRemoved: return CT_ITEM_REMOVED;
    case events::Kind::EquipmentChanged: return CT_EQUIPMENT_CHANGED;
    case events::Kind::RewardGranted: return CT_REWARD_GRANTED;
    case events::Kind::ExpeditionSent: return CT_EXPEDITION_SENT;
    case events::Kind::ExpeditionCollected: return CT_EXPEDITION_COLLECTED;
    case events::Kind::BackRoomClaimed: return CT_BACK_ROOM_CLAIMED;
    case events::Kind::FusionGained: return CT_FUSION_GAINED;
    case events::Kind::FusionSpent: return CT_FUSION_SPENT;
    case events::Kind::SpecialistFusion: return CT_SPECIALIST_FUSION;
    case events::Kind::WeaponLevel: return CT_WEAPON_LEVEL;
    case events::Kind::BuildUp: return CT_BUILD_UP;
    case events::Kind::WeaponAbs: return CT_WEAPON_ABS;
    case events::Kind::Wear: return CT_WEAR;
    case events::Kind::RepairUsed: return CT_REPAIR_USED;
    case events::Kind::Fp: return CT_FP;
    case events::Kind::SphedaLoss: return CT_SPHEDA_LOSS;
    case events::Kind::SphedaWin: return CT_SPHEDA_WIN;
    case events::Kind::SphedaMedal: return CT_SPHEDA_MEDAL;
    case events::Kind::SphedaUnfinished: return CT_SPHEDA_UNFINISHED;
    case events::Kind::SphedaRetry: return CT_SPHEDA_RETRY;
    case events::Kind::SphedaRevisit: return CT_SPHEDA_REVISIT;
    case events::Kind::SphedaCourseReady: return CT_SPHEDA_COURSE_READY;
    case events::Kind::SphedaPlayStopped: return CT_SPHEDA_PLAY_STOPPED;
    case events::Kind::SphedaStrokesConsumed: return CT_SPHEDA_STROKES_CONSUMED;
    case events::Kind::AutosaveSucceeded: return CT_AUTOSAVE_SUCCEEDED;
    case events::Kind::AutosaveFailed: return CT_AUTOSAVE_FAILED;
    case events::Kind::ActorSpawned: return CT_ACTOR_SPAWNED;
    case events::Kind::ActorRetired: return CT_ACTOR_RETIRED;
    }
    return 0;
}

ct_event Copy(const events::Event &e, uint32_t kind) {
    const auto &s = State();
    return {sizeof(ct_event), kind, s.mode, uint32_t(e.credited), s.serial, e.generation, e.amount,
            e.item, e.companion, e.monster, e.level, e.target, e.stage, e.floor, e.character, e.slot, e.job};
}
} // namespace

std::string Setting::Text() const {
    if (type == CT_BOOL) return value ? "On" : "Off";
    if (type == CT_CHOICE) return choices.at(value);
    return std::to_string(value);
}

void Setting::Change(int direction) {
    value += direction > 0 ? step : -step;
    if (value > maximum) value = minimum;
    if (value < minimum) value = maximum;
}

void SaveSettings(size_t index, const std::vector<Setting> &settings) {
    auto &s = State();
    auto &row = s.rows.at(index);
    if (!row.loaded || settings.empty() || row.settings.size() != settings.size() ||
        !s.saved || profile::ReadObject(s.preferences) != s.saved)
        throw std::runtime_error("Settings changed. Restart and try again.");
    auto doc = *s.saved;
    doc["schema_version"] = 1;
    auto &values = doc["plugins"][row.id];
    for (size_t i=0; i<settings.size(); ++i) {
        const auto &f = row.settings[i];
        const auto n = settings[i].value;
        if (settings[i].key != f.key || n < f.minimum || n > f.maximum || (n-f.minimum)%f.step)
            throw std::runtime_error("Invalid setting value");
        values[f.key] = f.type == CT_BOOL ? json(bool(n)) : f.type == CT_CHOICE ? json(f.choices[n]) : json(n);
    }
    if (doc.dump(4).size() >= 1024*1024 || !profile::WriteObject(s.preferences, doc))
        throw std::runtime_error("Could not save georamod.json");
    s.saved = std::move(doc);
    row.settings = settings;
    Log("Settings saved for next launch");
}

// Use only an explicitly enabled, digest-checked Wasm instance. Policy calls
// share the tick budget but cannot submit commands or change persisted state.
bool PartyPolicy(std::string_view id, gm_exchange *query) {
    auto &s = State();
    for (auto &owner : s.entries) {
        auto &e = *owner;
        if (!e.guest || e.failed || s.rows[e.row].id != id) continue;
        if (!query) return true;
        try { e.guest->Invoke(*query,e.fuel); return true; }
        catch (const std::exception &err) { Fault(e,err.what()); return false; }
    }
    return false;
}

const std::vector<Status> &Report() { return State().rows; }

void ResetTiming() {
    for (auto &row : State().rows) row.events = row.total_ns = row.peak_ns = 0;
}

void Start(const fs::path &root) {
    Shutdown();
    auto &s = State();
    const char *measure = std::getenv("DC2_PLUGIN_PROFILE");
    s.measure = measure && std::string_view(measure) == "1";
    if (datapacks::manager::SafeMode()) {
        s.rows.push_back({"Safe mode", "Plugins disabled"});
        return;
    }
    try {
        const auto file = fs::absolute(root / "native-plugins.json");
        if (!fs::exists(file)) return;
        if (GetFileAttributesW(file.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
            throw std::runtime_error("Linked plugin configuration");
        s.preferences = file.parent_path() / "georamod.json";
        s.state_path = file.parent_path() / "georamod-wasm-state.json";
        s.saved = profile::ReadObject(s.preferences);
        const auto config = profile::ReadObject(file);
        if (!config || !config->contains("schema_version") || !config->at("schema_version").is_number_integer() ||
            config->at("schema_version") != 1 || !config->contains("plugins") ||
            !config->at("plugins").is_array() || config->at("plugins").size() > max_plugins)
            throw std::runtime_error("Invalid plugin configuration");
        s.entries.reserve(max_plugins);
        std::set<std::string> seen;
        for (const auto &spec : config->at("plugins")) {
            auto &row = s.rows.emplace_back("Invalid entry", "");
            try { Load(file.parent_path() / "native-plugins", spec, seen); }
            catch (const json::exception &) { row.detail = "Invalid plugin configuration"; }
            catch (const std::runtime_error &e) { row.detail = e.what(); }
            catch (...) { row.detail = "Startup failed"; }
            Log((row.id + "   " + row.detail).c_str());
        }
        // Fixed shares keep replay deterministic. One slow module cannot
        // consume another guest's budget or disable a later module.
        const auto guests = std::ranges::count_if(s.entries, [](const auto &e) { return bool(e->guest); });
        if (guests) s.guest_share = 512000u / unsigned(guests);
    } catch (...) {
        s.rows.push_back({"Configuration error", "Check native-plugins.json"});
        Log("Check native-plugins.json");
    }
}

void BeginTick() noexcept {
    auto &s = State();
    if (!s.mode) return;
    for (const auto &e : s.entries) e->sounds.Reap();
    if (!s.guest_share) return;
    for (const auto &e : s.entries)
        if (e->guest) e->fuel = s.guest_share;
}

void Enter(bool dungeon) noexcept {
    Leave();
    auto &s = State();
    if (s.entries.empty()) return;
    ++s.serial;
    s.mode = dungeon ? CT_DUNGEON : CT_TOWN;
    s.retiring = false;
    BeginTick();
    Send(Copy({}, CT_MODE_BEGIN));
}

void Observe(const events::Event &event) noexcept {
    const auto &s = State();
    if (!s.mode) return;
    if (s.retiring && event.kind != events::Kind::ActorRetired && event.kind != events::Kind::FloorExit) return;
    if (const auto kind = KindId(event.kind)) Send(Copy(event, kind));
}

bool PendingRewards() noexcept { return State().count != 0; }

void Flush(CUserDataManager &user) noexcept {
    auto &s = State();
    if (s.applying || !s.count || s.retiring) return;
    s.applying = true;
    const auto count = std::exchange(s.count, 0u);
    for (size_t i=0; i<count; ++i) {
        const auto &[entry, cmd] = s.pending[i];
        if (entry->failed) continue;
        bool granted = false;
        try { granted = gameplay::GrantReward(user, cmd.item, cmd.quantity); }
        catch (...) { Log("Supply request failed"); }
        Result(*entry, cmd.request_id, granted ? CT_GRANTED : CT_REJECTED);
    }
    s.applying = false;
}

void Retire() noexcept {
    auto &s = State();
    if (!s.mode || s.retiring) return;
    s.retiring = true;
    for (const auto &e : s.entries) e->sounds.StopAll();
    for (size_t i=0; i<s.count; ++i)
        Result(*s.pending[i].owner, s.pending[i].command.request_id, CT_CANCELLED);
    s.count = 0;
}

void Leave() noexcept {
    auto &s = State();
    if (!s.mode) return;
    Retire();
    Send(Copy({}, CT_MODE_END));
    s.mode = 0;
    try { SaveGuestState(); }
    catch (const std::exception &error) {
        std::fprintf(stderr, "plugins: %s. Check georamod-wasm-state.json\n", error.what());
    }
    catch (...) { std::fputs("plugins: Wasm state was not saved. Check georamod-wasm-state.json\n", stderr); }
    // A frame-capped Dungeon Lab run leaves via the runtime destructor.
    if (!s.measure) return;
    for (const auto &row : s.rows)
        if (row.events)
            std::fprintf(stderr, "plugins: %s events=%llu total_ns=%llu peak_ns=%llu\n", row.id.c_str(),
                         (unsigned long long)row.events, (unsigned long long)row.total_ns, (unsigned long long)row.peak_ns);
}

void Shutdown() noexcept {
    Leave();
    auto &s = State();
    while (!s.entries.empty()) s.entries.pop_back();
    s.state.reset();
    s.guest_share = 0;
    s.rows.clear();
    s.saved.reset();
    s.preferences.clear();
}
} // namespace dc2::plugins
