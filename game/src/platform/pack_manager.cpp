#include "platform/pack_manager.hpp"
#include "platform/paths.hpp"
#include "platform/profile_document.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <unordered_set>

namespace datapacks::manager {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;

Json Document(const fs::path &directory) {
    const auto path = directory / "datapacks.json";
    if (!fs::exists(path)) return Json{{"schema_version", 1}, {"load_order", Json::array()}};
    auto doc = dc2::profile::ReadObject(path);
    if (!doc || !doc->contains("schema_version") || !doc->at("schema_version").is_number_integer() ||
        doc->at("schema_version") != 1 || !doc->contains("load_order") || !doc->at("load_order").is_array())
        throw std::runtime_error("Check datapacks.json. Expected schema 1 and a load_order array.");
    return std::move(*doc);
}

Order Priority(const Json &doc) {
    Order result;
    for (const auto &item : doc.at("load_order")) {
        if (!item.is_string()) throw std::runtime_error("Expected a pack name in load_order.");
        const auto &name = item.get_ref<const std::string &>();
        if (!vfs::SafeRelative(name) || name.find('/') != std::string::npos)
            throw std::runtime_error("Unsafe pack name in datapacks.json.");
        result.push_back(name);
    }
    std::ranges::reverse(result);
    return result;
}

std::string Key(const std::string &name) {
    auto key = vfs::FoldKey(name);
    if (key.ends_with(".zip")) key.resize(key.size() - 4);
    return key;
}
} // namespace

bool SafeMode() {
    const auto *value = std::getenv("DC2_DISABLE_MODS");
    return value && std::string_view(value) == "1";
}

Order ReadOrder(const fs::path &directory) {
    return Priority(Document(directory));
}

Draft Discover(const fs::path &directory) {
    if (directory.empty()) throw std::runtime_error("Game data location unavailable.");
    Draft draft;
    draft.directory = directory;
    draft.original = draft.priority = ReadOrder(directory);
    std::unordered_set<std::string> seen;
    for (const auto &name : draft.priority) seen.insert(Key(name));
    if (fs::exists(directory)) {
        for (const auto &entry : fs::directory_iterator(directory)) {
            auto name = PathsDisplay(entry.path().filename());
            if (entry.is_regular_file() && vfs::FoldKey(name).ends_with(".zip")) name.resize(name.size() - 4);
            else if (!entry.is_directory()) continue;
            if (vfs::SafeRelative(name) && seen.insert(Key(name)).second) draft.disabled.push_back(name);
        }
    }
    std::ranges::sort(draft.disabled, {}, Key);
    return draft;
}

void Draft::Toggle(size_t row) {
    const bool enabled = row < priority.size();
    if (!enabled) row -= priority.size();
    auto &from = enabled ? priority : disabled;
    auto &to = enabled ? disabled : priority;
    if (row >= from.size()) return;
    to.push_back(std::move(from[row]));
    from.erase(from.begin() + row);
}

void Draft::Move(size_t row, int delta) {
    if (row >= priority.size()) return;
    if (delta == -1 && row) std::swap(priority[row], priority[row - 1]);
    if (delta == 1 && row + 1 < priority.size()) std::swap(priority[row], priority[row + 1]);
}

void Draft::DisableAll() {
    disabled.insert(disabled.begin(), priority.begin(), priority.end());
    priority.clear();
}

void Save(Draft &draft, const Review &review) {
    if (!review.complete || !review.errors.empty() || review.directory != draft.directory ||
        review.priority != draft.priority)
        throw std::runtime_error("Validate this order before saving.");
    auto doc = Document(draft.directory);
    if (Priority(doc) != draft.original)
        throw std::runtime_error("Order changed outside Home. Reopen Mods.");
    if (draft.priority == draft.original) return;
    for (const auto &[path, time] : review.modified) {
        std::error_code ec;
        if (fs::last_write_time(path, ec) != time || ec)
            throw std::runtime_error("Pack files changed. Validate again.");
    }
    doc["load_order"] = Order(draft.priority.rbegin(), draft.priority.rend());
    if (doc.dump(4).size() >= 1024 * 1024 ||
        !dc2::profile::WriteObject(draft.directory / "datapacks.json", doc))
        throw std::runtime_error("Could not save datapacks.json.");
    draft.original = draft.priority;
}
} // namespace datapacks::manager
