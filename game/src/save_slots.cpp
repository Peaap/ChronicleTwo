#include "platform/gameplay_services.hpp"
#include "platform/gameplay_balance.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define RECT WindowsRect
#include <windows.h>
#undef RECT

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "inventmn.hpp"
#include "log/log.hpp"
#include "platform/files.hpp"
#include "platform/paths.hpp"
#include "platform/content_registry.hpp"
#include "save_slots.hpp"
#include "save_recovery.hpp"
#include "userdata.hpp"

namespace fs = std::filesystem;

SaveSlotList SaveSlots;
bool         SaveSlotNew = false;

namespace {
std::optional<AutosaveSpawn> pending_spawn;
constexpr char               kPrefix[] = "BESCES-51190dkcl";
constexpr char               kSecondCard[] = ".card2";
constexpr char               kJson[] = ".json";
constexpr char               kAutosave[] = "autosave";
constexpr char               kVersion2[] = "dc2Ver2";
constexpr char               kVersion4[] = "dc2Ver4";
SaveSlotImportHook           import_hook;
thread_local dc2::save::WriteObserver write_observer = nullptr;

bool ValidSpawn(const AutosaveSpawn &spawn) {
    if (spawn.counter == 0 || spawn.map_no < 0 || spawn.map_no >= 256) {
        return false;
    }
    for (const auto *vector : {spawn.position, spawn.rotation, spawn.camera_pos, spawn.camera_ref}) {
        if (!std::all_of(vector, vector + 4, [](float value) { return std::isfinite(value); })) {
            return false;
        }
    }
    return true;
}

bool ImportStep(SaveSlotImportStage stage, const fs::path &from, const fs::path &to) {
    return !import_hook || import_hook(stage, from, to);
}

int CheckDigit(const char *bytes, std::size_t size) {
    int result = 0;
    for (std::size_t i = 0; i < size / 64; ++i) {
        result += static_cast<unsigned char>(bytes[i * 64]) % 255;
    }
    return result;
}

bool ListDirectory(const fs::path &path, std::vector<fs::path> &paths) {
    std::error_code        error;
    fs::directory_iterator iter(path, error);
    fs::directory_iterator end;
    if (error == std::errc::no_such_file_or_directory) {
        return true;
    }
    if (error) {
        return false;
    }
    while (iter != end) {
        paths.push_back(iter->path());
        iter.increment(error);
        if (error) {
            return false;
        }
    }
    return true;
}

bool IsJson(const fs::path &path) {
    return path.extension() == kJson;
}

SaveSlotState JsonState(SaveJsonError error) {
    switch (error) {
        case SaveJsonError::None:
            return SaveSlotState::Ready;
        case SaveJsonError::UnsupportedVersion:
            return SaveSlotState::WrongVersion;
        case SaveJsonError::BadChecksum:
            return SaveSlotState::BadChecksum;
        case SaveJsonError::NotJson:
        case SaveJsonError::WrongSchema:
        case SaveJsonError::BadValue:
            break;
    }
    return SaveSlotState::Invalid;
}

// Files too large to be a save are refused before they are read.
SaveSlotState ReadJsonText(const fs::path &path, std::uintmax_t size, std::string &text) {
    if (size > kSaveJsonMaxBytes) {
        return SaveSlotState::WrongSize;
    }
    text.resize(static_cast<std::size_t>(size));
    if (FilesRead(path, text.data(), text.size()) != text.size()) {
        return SaveSlotState::Unreadable;
    }
    return SaveSlotState::Ready;
}

// Reads a legacy image of the port's host layout and converts it as loading it would: a Ver2 image's cards through
// the retail routine, and the towns' layouts out of their records.
constexpr size_t inventoryGrowth = ExtraBagSlots * sizeof(CGameDataUsed);
SaveSlotState ReadImage(const fs::path &path, std::uintmax_t size, SaveDocument &document) {
    if (size != sizeof(SAVEDATA_FORMAT) && size != sizeof(SAVEDATA_FORMAT) - inventoryGrowth) {
        return SaveSlotState::WrongSize;
    }
    auto image = std::make_unique<SAVEDATA_FORMAT>();
    const size_t growth = sizeof(*image) - size;
    if (FilesRead(path, image.get(), size) != size) {
        return SaveSlotState::Unreadable;
    }
    const bool old_version = std::memcmp(image->version, kVersion2, sizeof(kVersion2)) == 0;
    if (!old_version && std::memcmp(image->version, kVersion4, sizeof(kVersion4)) != 0) {
        return SaveSlotState::WrongVersion;
    }
    if (image->incomplete) {
        return SaveSlotState::Incomplete;
    }
    // Retail accepts Ver2 without check digits, and older images with zero digits.
    const char *data = reinterpret_cast<const char *>(&image->save_data);
    if (!old_version && ((image->check_digit && image->check_digit != CheckDigit(data, sizeof(CSaveData) - growth)) ||
                         (image->check_digit_half && image->check_digit_half != CheckDigit(data, (sizeof(CSaveData) - growth) / 2)))) {
        return SaveSlotState::BadChecksum;
    }
    // Verify the original byte stream first. Only the bag grew, so move the
    // remaining fields as one block before interpreting character or town data.
    if (growth) {
        auto *bytes = reinterpret_cast<unsigned char *>(image.get());
        auto *gap = reinterpret_cast<unsigned char *>(&image->save_data.user_data.used_data[LegacyBagSlots]);
        const size_t offset = gap - bytes;
        std::memmove(gap + growth, gap, size - offset);
        std::memset(gap, 0, growth);
    }
    document.progress = "{}";
    std::memcpy(static_cast<void *>(&document.image), image.get(), sizeof(*image));
    // A Ver2 header grants no unlocks, debug code or newest-save priority until the converted save is saved again.
    if (old_version) {
        TranslateInventUserData(image->save_data.GetUserDataManager()->GetInventUserData(),
                                document.image.save_data.GetUserDataManager()->GetInventUserData());
        std::memcpy(document.image.version, kVersion4, sizeof(kVersion4));
        document.image.unique_counter = 0;
        document.image.omake_flag = 0;
        document.image.costume_bit = 0;
        document.image.debug_code = 0;
    }
    for (std::size_t i = 0; i < document.towns.size(); ++i) {
        document.towns[i] = TownLayoutFromRecord(image->save_data.edit_data[i]);
        document.image.save_data.edit_data[i].InitPlaceData();
    }
    for (auto &photo : document.image.save_data.GetUserDataManager()->GetInventUserData()->photo) {
        photo.image = nullptr;
    }
    document.spawn.reset();
    return SaveSlotState::Ready;
}

SaveSlotState ReadImageHeader(const fs::path &path, std::uintmax_t size, SAVEDATA_INFO &info) {
    if (size != sizeof(SAVEDATA_FORMAT) && size != sizeof(SAVEDATA_FORMAT) - inventoryGrowth) {
        return SaveSlotState::WrongSize;
    }
    std::ifstream file(path, std::ios::binary);
    auto          image = std::make_unique<SAVEDATA_FORMAT>();
    // Read the retail header and only the two payload fields needed by the list.
    file.read(reinterpret_cast<char *>(image.get()), offsetof(SAVEDATA_FORMAT, save_data));
    file.seekg(offsetof(SAVEDATA_FORMAT, save_data) + offsetof(CSaveData, play_time));
    file.read(reinterpret_cast<char *>(&image->save_data.play_time), sizeof(image->save_data.play_time));
    file.seekg(offsetof(SAVEDATA_FORMAT, save_data) + offsetof(CSaveData, game_progress));
    file.read(reinterpret_cast<char *>(&image->save_data.game_progress), sizeof(image->save_data.game_progress));
    if (!file) {
        return SaveSlotState::Unreadable;
    }
    if (std::memcmp(image->version, kVersion4, sizeof(kVersion4)) != 0 &&
        std::memcmp(image->version, kVersion2, sizeof(kVersion2)) != 0) {
        return SaveSlotState::WrongVersion;
    }
    if (image->incomplete) {
        return SaveSlotState::Incomplete;
    }
    // Ver2 can be loaded and converted, but its raw header must not grant
    // unlocks, debug codes or newest-save priority before that conversion.
    info.state = std::memcmp(image->version, kVersion4, sizeof(kVersion4)) == 0 ? 1 : 0;
    info.map_no = static_cast<s16>(image->map_no);
    info.program_loop_no = static_cast<s16>(image->program_loop_no);
    info.dungeon_no = static_cast<s16>(image->dungeon_no);
    info.floor_id = static_cast<s16>(image->floor_id);
    info.progress = static_cast<s16>(image->save_data.game_progress);
    info.play_time = image->save_data.play_time;
    info.unique_counter = info.state ? image->unique_counter : 0;
    info.omake_flag = info.state ? image->omake_flag : 0;
    info.costume_bit = info.state ? image->costume_bit : 0;
    info.debug_code = info.state ? image->debug_code : 0;
    info.fish_num = image->fish_num;
    return SaveSlotState::Ready;
}

// Recovery files are siblings of saves/, outside both slot and legacy discovery.
fs::path RecoveryFile(const fs::path &path) {
    return path.parent_path().parent_path() / "save-recovery" / path.filename();
}

struct SlotLock {
    HANDLE handle;
    explicit SlotLock(const fs::path &backup)
        : handle(CreateFileW((backup.wstring() + L".lock").c_str(), GENERIC_WRITE | DELETE, 0,
                             nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr)) {}
    SlotLock(const SlotLock &) = delete;
    ~SlotLock() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
    explicit operator bool() const { return handle != INVALID_HANDLE_VALUE; }
};

bool ReadVerified(const fs::path &path, std::string &bytes, SaveDocument &document, bool primary = false) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return false;
    const auto size = fs::file_size(path, ec);
    return !ec && ReadJsonText(path, size, bytes) == SaveSlotState::Ready &&
           (primary ? SaveJsonRead(bytes, document) : dc2::save::ReadVerifiedCopy(bytes, document)) ==
               SaveJsonError::None;
}

// A missing mod or newer document must never send a player back in time.
// Only malformed JSON and checksum failures can use a previous generation.
SaveJsonError ReadRecoverable(const fs::path &path, std::string &bytes, SaveDocument &document) {
    const auto error = SaveJsonRead(bytes, document);
    if (path.parent_path() != SaveSlotsRoot() ||
        (error != SaveJsonError::BadChecksum && error != SaveJsonError::NotJson)) return error;
    std::string previous;
    if (!ReadVerified(RecoveryFile(path), previous, document)) return error;
    CT_LOG_WARN(Save, "Using previous verified save for {}. Damaged primary retained.", PathsDisplay(path));
    bytes.swap(previous);
    return SaveJsonError::None;
}

SaveSlotState ReadHeader(const fs::path &path, std::uintmax_t size, SAVEDATA_INFO &info, bool &plus) {
    if (!IsJson(path)) {
        return ReadImageHeader(path, size, info);
    }
    std::string text;
    if (const auto state = ReadJsonText(path, size, text); state != SaveSlotState::Ready) {
        return state;
    }
    std::error_code ec;
    if (path.parent_path() == SaveSlotsRoot() && fs::is_regular_file(RecoveryFile(path), ec)) {
        const auto state = dc2::save::CheckedHeader(text, info, &plus);
        if (state != SaveJsonError::BadChecksum && state != SaveJsonError::NotJson) return JsonState(state);
        auto document = std::make_unique<SaveDocument>();
        if (!ReadVerified(RecoveryFile(path), text, *document)) return JsonState(state);
    }
    return JsonState(SaveJsonReadHeader(text, info, &plus));
}

struct CachedHeader {
    std::uintmax_t     size{};
    fs::file_time_type modified;
    SaveSlotState      state{};
    SAVEDATA_INFO      info{};
    bool plus = false;
};

std::map<fs::path, CachedHeader> header_cache;

SaveSlotState CachedInfo(const fs::path &path, SAVEDATA_INFO &info, bool *plus = nullptr) {
    std::error_code error;
    if (!fs::is_regular_file(path, error)) {
        return SaveSlotState::Unreadable;
    }
    const auto size = fs::file_size(path, error);
    if (error) {
        return SaveSlotState::Unreadable;
    }
    const auto modified = fs::last_write_time(path, error);
    if (error) {
        return SaveSlotState::Unreadable;
    }
    const auto old = header_cache.find(path);
    if (old != header_cache.end() && old->second.size == size && old->second.modified == modified) {
        if (plus) *plus = old->second.plus;
        info = old->second.info;
        return old->second.state;
    }
    bool active = false;
    const auto state = ReadHeader(path, size, info, active);
    if (plus) *plus = active;
    if (state != SaveSlotState::Unreadable) {
        header_cache[path] = {.size = size, .modified = modified, .state = state, .info = info, .plus = active};
    }
    return state;
}


/**
 * A legacy save: a flat image in saves/, or the payload of an entry on a card.
 */
struct LegacySave {
    fs::path source;      /**< The image itself. */
    int      number{};    /**< File number of its name. */
    bool     second_card; /**< From mc1, or named as from it. */

    [[nodiscard]] bool Flat() const {
        return source.parent_path() == SaveSlotsRoot();
    }

    // A flat image moves alone; a card entry moves whole, icons included.
    [[nodiscard]] fs::path Moved() const {
        return Flat() ? source : source.parent_path();
    }

    [[nodiscard]] std::string_view Group() const {
        if (Flat()) {
            return "flat";
        }
        return second_card ? "mc1" : "mc0";
    }
};

bool Archive(const LegacySave &legacy) {
    // Only the archive directories are created. Originals move whole, on the same filesystem, without a replace or
    // delete fallback.
    const auto base = PathsSaveRoot() / "imported";
    const auto group = base / legacy.Group();
    const auto moved = legacy.Moved();
    if (FilesCreateDirectory(base) == FilesResult::kFailed || FilesCreateDirectory(group) == FilesResult::kFailed) {
        return false;
    }
    for (unsigned suffix = 0;; ++suffix) {
        auto target = group / moved.filename();
        if (suffix) {
            target += "." + std::to_string(suffix);
        }
        if (!ImportStep(SaveSlotImportStage::BeforeArchive, moved, target)) {
            return false;
        }
        const bool done = MoveFileExW(moved.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
        const auto error = done ? ERROR_SUCCESS : GetLastError();
        const bool exists = error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS;
        if (exists) {
            continue;
        }
        if (!done) {
            return false;
        }
        bool synced = ImportStep(SaveSlotImportStage::Archived, moved, target);
        if (!synced) {
            CT_LOG_WARN(Save, "save import: archive moved but directory sync failed: {}", PathsDisplay(target));
        }
        // A reported sync failure after publication cannot roll back the move.
        // Both a persisted move and its pre-move state are recoverable on scan.
        return true;
    }
}

int FirstFree(const std::set<int> &occupied) {
    int number = 0;
    for (int used : occupied) {
        if (used == number) {
            ++number;
        } else if (used > number) {
            break;
        }
    }
    return number < 1000000000 ? number : -1;
}

/**
 * What the list shows of a converted save, to recognise it among the JSON saves.
 */
auto Identity(const SAVEDATA_INFO &info) {
    return std::tuple{info.unique_counter, info.play_time, info.progress, info.map_no, info.program_loop_no,
                      info.dungeon_no, info.floor_id, info.fish_num};
}

SAVEDATA_INFO ConvertedInfo(const SAVEDATA_FORMAT &image) {
    SAVEDATA_INFO info{};
    info.map_no = static_cast<s16>(image.map_no);
    info.program_loop_no = static_cast<s16>(image.program_loop_no);
    info.dungeon_no = static_cast<s16>(image.dungeon_no);
    info.floor_id = static_cast<s16>(image.floor_id);
    info.progress = static_cast<s16>(image.save_data.game_progress);
    info.play_time = image.save_data.play_time;
    info.unique_counter = image.unique_counter;
    info.fish_num = image.fish_num;
    return info;
}

/**
 * Whether a JSON save already holds a legacy save: one whose listed header is the converted save's.
 */
bool AlreadyConverted(const std::map<std::pair<int, bool>, fs::path> &entries, const SAVEDATA_INFO &converted) {
    return std::ranges::any_of(entries | std::views::values, [&](const fs::path &path) {
        SAVEDATA_INFO info{};
        return IsJson(path) && CachedInfo(path, info) == SaveSlotState::Ready && Identity(info) == Identity(converted);
    });
}

/**
 * Converts a legacy save into a new JSON save once and archives it; a legacy save that stays is listed itself.
 */
void ImportLegacy(const LegacySave &legacy, SaveSlotList &list, std::map<std::pair<int, bool>, fs::path> &entries) {
    auto document = std::make_unique<SaveDocument>();
    if (SaveSlotRead(legacy.source, *document) == SaveSlotState::Ready) {
        bool imported = AlreadyConverted(entries, ConvertedInfo(document->image));
        if (!imported && !list.read_failed) {
            auto key = std::make_pair(legacy.number, legacy.second_card);
            if (entries.contains(key)) {
                const int number = FirstFree(list.occupied);
                if (number < 0) {
                    return;
                }
                key.first = number;
                list.occupied.insert(number);
            }
            const auto target = SaveSlotPath(key.first, key.second);
            imported = FilesCreateDirectory(SaveSlotsRoot()) != FilesResult::kFailed &&
                       SaveSlotWrite(target, *document, false) == FilesResult::kWritten &&
                       ImportStep(SaveSlotImportStage::Published, legacy.source, target);
            std::error_code error;
            // Publication may have succeeded before a reported failure, or a competitor took the name. Keep either.
            if (fs::exists(target, error)) {
                entries[key] = target;
            }
        }
        if (imported && Archive(legacy)) {
            return;
        }
    }
    // An unconverted or unarchived legacy save stays a row of its own, at its number when that is free.
    auto key = std::make_pair(legacy.number, legacy.second_card);
    if (entries.contains(key)) {
        const int number = FirstFree(list.occupied);
        if (number < 0) {
            return;
        }
        key.first = number;
        list.occupied.insert(number);
    }
    entries[key] = legacy.source;
}

// The legacy autosave becomes the JSON autosave unless one exists, which is newer; either way it is archived.
void ImportLegacyAutosave() {
    const LegacySave legacy{.source = SaveSlotsRoot() / kAutosave, .number = -1, .second_card = false};
    std::error_code  error;
    if (!fs::is_regular_file(legacy.source, error)) {
        return;
    }
    if (!fs::exists(SaveSlotAutosavePath(), error)) {
        auto document = std::make_unique<SaveDocument>();
        if (SaveSlotRead(legacy.source, *document) != SaveSlotState::Ready ||
            SaveSlotWrite(SaveSlotAutosavePath(), *document, false) != FilesResult::kWritten) {
            return;
        }
    }
    Archive(legacy);
}
} // namespace

void SaveSlotSetPendingSpawn(std::optional<AutosaveSpawn> spawn) {
    pending_spawn = spawn && ValidSpawn(*spawn) ? spawn : std::nullopt;
}

std::optional<AutosaveSpawn> SaveSlotTakePendingSpawn(int map_no) {
    auto spawn = std::exchange(pending_spawn, std::nullopt);
    if (spawn && spawn->map_no == map_no) {
        return spawn;
    }
    return std::nullopt;
}

fs::path SaveSlotsRoot() { return PathsSaveRoot() / "saves"; }

fs::path SaveSlotPath(int number, bool second_card) {
    return SaveSlotsRoot() / (std::string(kPrefix) + std::to_string(number) + (second_card ? kSecondCard : "") + kJson);
}

fs::path SaveSlotAutosavePath() { return SaveSlotsRoot() / (std::string(kAutosave) + kJson); }

int SaveSlotNumber(const std::string &name, bool &second_card) {
    std::string_view text(name);
    if (text.ends_with(kJson)) {
        text.remove_suffix(sizeof(kJson) - 1);
    }
    second_card = text.ends_with(kSecondCard);
    if (second_card) {
        text.remove_suffix(sizeof(kSecondCard) - 1);
    }
    if (!text.starts_with(kPrefix)) {
        return -1;
    }
    text.remove_prefix(sizeof(kPrefix) - 1);
    if (text.empty() || text.size() > 9 || (text.size() > 1 && text.front() == '0')) {
        return -1;
    }
    int number = 0;
    for (char c : text) {
        if (c < '0' || c > '9') {
            return -1;
        }
        number = number * 10 + c - '0';
    }
    return number;
}

int SaveSlotFirstFree(const SaveSlotList &list) {
    return list.first_free;
}

int SaveSlotRows(const SaveSlotList &list, bool saving) {
    return static_cast<int>(list.saves.size()) + (saving && list.first_free >= 0 ? 1 : 0);
}

bool SaveSlotIsNew(const SaveSlotList &list, int row, bool saving) {
    return saving && list.first_free >= 0 && std::cmp_equal(row, list.saves.size());
}

const char *SaveSlotStatus(SaveSlotState state) {
    switch (state) {
        case SaveSlotState::Ready:
            return "";
        case SaveSlotState::Unreadable:
            return "Cannot read save";
        case SaveSlotState::WrongSize:
            return "Unusable save (size)";
        case SaveSlotState::WrongVersion:
            return "Unsupported save version";
        case SaveSlotState::Incomplete:
            return "Incomplete save";
        case SaveSlotState::BadChecksum:
            return "Corrupt save";
        case SaveSlotState::Invalid:
            return "Unusable save (contents)";
    }
    return "Unusable save";
}

namespace {

SaveSlotState ReadDocument(const fs::path &path, SaveDocument &document) {
    std::error_code error;
    if (!fs::is_regular_file(path, error)) {
        return SaveSlotState::Unreadable;
    }
    const auto size = fs::file_size(path, error);
    if (error) {
        return SaveSlotState::Unreadable;
    }
    if (!IsJson(path)) {
        const auto state = ReadImage(path, size, document);
        if (state == SaveSlotState::Ready && !dc2::catalog::ValidInventory(document)) return SaveSlotState::Invalid;
        return state;
    }
    std::string text;
    if (const auto state = ReadJsonText(path, size, text); state != SaveSlotState::Ready) {
        return state;
    }
    return JsonState(ReadRecoverable(path, text, document));
}

} // namespace

bool dc2::catalog::ValidInventory(const SaveDocument &document) {
    // Standalone format readers and legacy import tools can run without game data.
    if (!Ready()) return true;
    const auto &user = document.image.save_data.user_data;
    auto check = [](const auto &items, const char *section, int family = 0) {
        int slot = 0;
        for (const auto &item : items) {
            if (!ValidItem(item) || (family && item.used_type && item.used_type != family)) {
                CT_LOG_DEBUG(Save, "save: invalid {} slot {} item {} type {} family {}",
                             section, slot, item.item_no, item.item_type, item.used_type);
                return false;
            }
            ++slot;
        }
        return true;
    };
    for (size_t i = 0; i < std::size(user.robo_data.parts); ++i) {
        const auto &part = user.robo_data.parts[i];
        if (part.used_type && !dc2::gameplay::FitsEquipment(USER_CHARA_ROBO, i, part)) return false;
    }
    for (size_t i = 0; i < std::size(user.chara_data); ++i) {
        const auto &character = user.chara_data[i];
        for (size_t slot = 0; slot < std::size(character.equip); ++slot) {
            const auto &item = character.equip[slot];
            if (item.used_type && !dc2::gameplay::FitsEquipment(i, slot, item)) return false;
        }
        if (!check(character.equip, "equipment") || !check(character.active_item, "quick items")) return false;
    }
    return check(user.used_data, "bag") && check(user.esa, "bait") &&
           check(user.robo_data.parts, "Ridepod", USED_ITEM_TYPE_ROBO_PART) &&
           check(user.aquarium.fish_tank, "tank", USED_ITEM_TYPE_FISH) &&
           check(user.aquarium.sub_tank, "sub tank", USED_ITEM_TYPE_FISH) &&
           check(user.aquarium.breed_tank, "breeding tank", USED_ITEM_TYPE_FISH);
}

SaveSlotState SaveSlotRead(const fs::path &path, SaveDocument &document) {
    const SaveSlotState state = ReadDocument(path, document);
    CT_LOG_DEBUG(Save, "save slots: read {}: {}", PathsDisplay(path),
                 state == SaveSlotState::Ready ? "ready" : SaveSlotStatus(state));
    return state;
}

// A complete, flushed pending file is the only evidence of an interrupted
// publication. Never resurrect a slot from an ordinary backup after deletion.
static bool RecoverPending(SaveSlotList &list) {
    const auto folder = RecoveryFile(SaveSlotAutosavePath()).parent_path();
    std::vector<fs::path> paths;
    if (!ListDirectory(folder, paths)) return false;
    for (const auto &pending : paths) {
        if (pending.extension() != ".pending") continue;
        const auto name = pending.stem();
        bool second = false;
        if (name != SaveSlotAutosavePath().filename() &&
            (!IsJson(name) || SaveSlotNumber(name.string(), second) < 0)) continue;
        const auto path = SaveSlotsRoot() / name;
        // Reserve an interrupted manual name even if recovery is blocked by
        // missing content or a concurrent writer. Other slots remain usable.
        if (name != SaveSlotAutosavePath().filename())
            list.occupied.insert(SaveSlotNumber(name.string(), second));
        const SlotLock guard(RecoveryFile(path));
        if (!guard) continue;
        std::error_code ec;
        if (fs::exists(path, ec)) {
            // The rename never took place. The primary wins, even if older.
            if (!fs::is_regular_file(path, ec)) continue;
            auto current = std::make_unique<SaveDocument>();
            std::string bytes;
            if (ReadVerified(path, bytes, *current, true)) fs::remove(pending, ec);
            continue;
        }
        if (ec) continue;
        auto recovered = std::make_unique<SaveDocument>();
        std::string bytes;
        if (!ReadVerified(pending, bytes, *recovered) ||
            FilesCreateDirectory(SaveSlotsRoot()) == FilesResult::kFailed ||
            !MoveFileExW(pending.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) {
            CT_LOG_WARN(Save, "Cannot publish interrupted save, retained {}", PathsDisplay(pending));
            continue;
        }
        header_cache.erase(path);
        CT_LOG_WARN(Save, "Recovered interrupted save {}", PathsDisplay(path));
    }
    return true;
}

static SaveSlotList ScanSlots(bool include_autosave, bool reserve_autosave) {
    SaveSlotList                             list;
    std::map<std::pair<int, bool>, fs::path> entries;
    std::vector<LegacySave>                  legacy;
    std::vector<fs::path>                    paths;
    const bool recovered = RecoverPending(list);
    list.read_failed = !ListDirectory(SaveSlotsRoot(), paths) || !recovered;
    std::ranges::sort(paths);
    for (const auto &path : paths) {
        bool second = false;
        int  number = SaveSlotNumber(path.filename().string(), second);
        if (number < 0) {
            continue;
        }
        list.occupied.insert(number);
        if (IsJson(path)) {
            entries[{number, second}] = path;
        } else {
            legacy.push_back({.source = path, .number = number, .second_card = second});
        }
    }
    for (int card = 0; card < 2; ++card) {
        paths.clear();
        if (!ListDirectory(PathsSaveRoot() / (card ? "mc1" : "mc0"), paths)) {
            list.read_failed = true;
        }
        std::ranges::sort(paths);
        for (const auto &dir : paths) {
            bool second = false;
            int  number = SaveSlotNumber(dir.filename().string(), second);
            if (number < 0 || second || IsJson(dir)) {
                continue;
            }
            // Every legacy name reserves its number before any conversion picks one. The archive is never listed.
            list.occupied.insert(number);
            legacy.push_back({.source = dir / dir.filename(), .number = number, .second_card = card != 0});
        }
    }
    for (const auto &save : legacy) {
        ImportLegacy(save, list, entries);
    }
    ImportLegacyAutosave();
    std::set<fs::path> seen;
    if (include_autosave) {
        SaveSlot slot;
        slot.number = -1;
        slot.autosave = true;
        slot.path = SaveSlotAutosavePath();
        std::error_code error;
        if (!fs::exists(slot.path, error) && fs::exists(SaveSlotsRoot() / kAutosave, error)) {
            slot.path = SaveSlotsRoot() / kAutosave;
        }
        seen.insert(slot.path);
        slot.state = CachedInfo(slot.path, slot.info, &slot.new_game_plus);
        if (reserve_autosave && slot.state == SaveSlotState::Unreadable && !error) {
            // Only a confirmed missing file gets the empty placeholder.
            if (!fs::exists(slot.path, error) && !error) slot.path.clear();
        }
        if (reserve_autosave || slot.state != SaveSlotState::Unreadable) {
            slot.info.file_no = slot.number;
            list.saves.push_back(slot);
        }
    }
    for (const auto &[key, path] : entries) {
        SaveSlot slot;
        slot.number = key.first;
        slot.second_card = key.second;
        slot.path = path;
        seen.insert(path);
        slot.state = CachedInfo(path, slot.info, &slot.new_game_plus);
        if (slot.state == SaveSlotState::Unreadable) {
            continue;
        }
        slot.info.file_no = slot.number;
        list.saves.push_back(slot);
    }
    std::erase_if(header_cache, [&](const auto &entry) { return !seen.contains(entry.first); });
    list.first_free = list.read_failed ? -1 : FirstFree(list.occupied);
    return list;
}

SaveSlotList SaveSlotScan(bool include_autosave) {
    return ScanSlots(include_autosave, false);
}

SaveSlotList SaveSlotMenuList() {
    return ScanSlots(true, true);
}

// Never rotate away the first pre-upgrade file. Recovery copies live outside the slot scanner.
// Hold the autosave slot lock while choosing the oldest recovery generation.
static bool ArchiveAutosave(const fs::path &rolling, const std::string &bytes, int count) {
    const auto folder = rolling.parent_path() / "autosave-history";
    if (FilesCreateDirectory(folder) == FilesResult::kFailed) return false;
    std::error_code ec;
    fs::path target;
    auto oldest = fs::file_time_type::max();
    for (int i = 1; i <= count; ++i) {
        const auto candidate = folder / ("autosave-" + std::to_string(i) + ".json");
        if (!fs::exists(candidate, ec)) {
            if (ec) return false;
            target = candidate;
            break;
        }
        const auto time = fs::last_write_time(candidate, ec);
        if (ec) return false;
        if (time < oldest) {
            oldest = time;
            target = candidate;
        }
    }
    if (target.empty()) return false;
    const fs::path pending = target.wstring() + L".pending";
    if (FilesWrite(pending, bytes.data(), bytes.size(), true) != FilesResult::kWritten) return false;
    auto check = std::make_unique<SaveDocument>();
    std::string actual;
    if (!ReadVerified(pending, actual, *check) || actual != bytes) return false;
    return MoveFileExW(pending.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING);
}

static bool ProtectSlot(const fs::path &path, const fs::path &rolling) {
    std::error_code ec;
    if (!fs::exists(path, ec)) return !ec;
    const auto folder = path.parent_path().parent_path() / ("before-progress-v" + std::to_string(kProgressVersion));
    const auto backup = folder / path.filename();
    auto previous = std::make_unique<SaveDocument>();
    std::string bytes;
    const auto size = fs::file_size(path, ec);
    if (ec || ReadJsonText(path, size, bytes) != SaveSlotState::Ready) return false;
    const auto status = SaveJsonRead(bytes, *previous);
    if (status == SaveJsonError::UnsupportedVersion ||
        (status == SaveJsonError::BadValue && !dc2::catalog::ValidInventory(*previous))) return false;
    if (FilesCreateDirectory(folder) == FilesResult::kFailed) return false;
    const auto result = FilesWrite(backup, bytes.data(), bytes.size(), false);
    if (result != FilesResult::kWritten &&
        !(result == FilesResult::kExists && fs::is_regular_file(backup, ec))) return false;
    // Never rotate a corrupt primary over a good recovery copy.
    if (status != SaveJsonError::None) return true;
    // Canonicalize older, possibly checksum-free JSON only for the recovery
    // generation. The immutable archive above always contains the exact input.
    const auto verified = SaveJsonWrite(*previous);
    if (verified.size() > kSaveJsonMaxBytes) return false;
    if (const int count = balance::Get().qol_backups; count && path == SaveSlotAutosavePath() &&
        !ArchiveAutosave(rolling, verified, count)) {
        std::fprintf(stderr, "GeoraMod: autosave history unavailable, retaining normal recovery.\n");
    }
    return
           FilesWrite(rolling, verified.data(), verified.size(), true) == FilesResult::kWritten;
}

void dc2::save::SetWriteObserver(WriteObserver observer) { write_observer = observer; }

FilesResult SaveSlotWrite(const fs::path &path, const SaveDocument &document, bool replace) {
    using enum dc2::save::WriteStage;
    if (!dc2::catalog::ValidInventory(document)) return FilesResult::kFailed;
    const std::string text = SaveJsonWrite(document);
    if (text.size() > kSaveJsonMaxBytes) return FilesResult::kFailed;

    const auto backup = RecoveryFile(path);
    const fs::path pending = backup.wstring() + L".pending";
    if (FilesCreateDirectory(backup.parent_path()) == FilesResult::kFailed) return FilesResult::kFailed;
    const SlotLock guard(backup);
    if (!guard) return FilesResult::kFailed;
    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    if (ec) return FilesResult::kFailed;
    if (exists && !replace) return FilesResult::kExists;
    if (!exists) {
        // Do not overwrite an interrupted first save or inherit a deleted slot's history.
        if (fs::exists(pending, ec) || ec) return FilesResult::kFailed;
        if (FilesWrite(backup, text.data(), text.size(), true) != FilesResult::kWritten)
            return FilesResult::kFailed;
    } else if (!ProtectSlot(path, backup)) {
        return FilesResult::kFailed;
    }
    if (write_observer) write_observer(Protected);

    // FilesWrite flushes to disk before making the staged file visible.
    if (FilesWrite(pending, text.data(), text.size(), true) != FilesResult::kWritten)
        return FilesResult::kFailed;
    std::string staged;
    auto check = std::make_unique<SaveDocument>();
    if (!ReadVerified(pending, staged, *check) || staged != text) {
        fs::remove(pending, ec);
        return FilesResult::kFailed;
    }
    if (write_observer) write_observer(Prepared);
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
    if (!MoveFileExW(pending.c_str(), path.c_str(), flags)) {
        const auto error = GetLastError();
        fs::remove(pending, ec);
        return !replace && (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS)
                   ? FilesResult::kExists : FilesResult::kFailed;
    }
    header_cache.erase(path);
    if (write_observer) write_observer(Published);
    CT_LOG_DEBUG(Save, "save slots: wrote {}", PathsDisplay(path));
    return FilesResult::kWritten;
}

FilesResult SaveSlotWrite(const SaveSlot &slot, const SaveDocument &document) {
    const auto target = SaveSlotPath(slot.number, slot.second_card);
    if (slot.path == target) {
        return SaveSlotWrite(target, document, true);
    }
    // A still-listed legacy row is replaced only through a new JSON file. The original remains recoverable even when
    // its move fails.
    if (FilesCreateDirectory(SaveSlotsRoot()) == FilesResult::kFailed) {
        return FilesResult::kFailed;
    }
    const auto result = SaveSlotWrite(target, document, false);
    if (result == FilesResult::kWritten) {
        Archive({.source = slot.path, .number = slot.number, .second_card = slot.second_card});
    }
    return result;
}

void SaveSlotSetImportHook(SaveSlotImportHook hook) {
    import_hook = std::move(hook);
}
