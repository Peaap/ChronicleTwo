#include "platform/player_profile.hpp"
#include "platform/profile_document.hpp"
#include "platform/files.hpp"
#include "platform/paths.hpp"
#include <cstdlib>
#include <string>

namespace dc2::profile {
namespace fs = std::filesystem;
using Json = nlohmann::json;

fs::path Root() {
    return (PathsSaveRoot() / "..").lexically_normal();
}

std::optional<Json> ReadObject(const fs::path &path) {
    std::error_code error;
    const auto status = fs::status(path, error);
    if (status.type() == fs::file_type::not_found) return Json::object();
    if (error || !fs::is_regular_file(status)) return std::nullopt;
    const auto size = fs::file_size(path, error);
    if (error || size == 0 || size > 1024 * 1024) return std::nullopt;
    std::string bytes(size + 1, '\0');
    if (FilesRead(path, bytes.data(), bytes.size()) != size) return std::nullopt;
    bytes.resize(size);
    auto document = Json::parse(bytes, nullptr, false);
    if (!document.is_object()) return std::nullopt;
    return document;
}

bool WriteObject(const fs::path &path, const Json &document) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error || !document.is_object()) return false;
    const auto text = document.dump(4) + "\n";
    return FilesWrite(path, text.data(), text.size(), true) == FilesResult::kWritten;
}

bool DiscordEnabled() {
    const auto doc = ReadObject(Root() / "launcher.json");
    return doc && doc->contains("discord_enabled") && doc->at("discord_enabled") == true;
}

bool SetDiscordEnabled(bool enabled) {
    const auto path = Root() / "launcher.json";
    auto doc = ReadObject(path);
    if (!doc) return false;
    (*doc)["discord_enabled"] = enabled;
    return WriteObject(path, *doc);
}

int Language() {
    const auto doc = ReadObject(Root() / "launcher.json");
    if (doc && doc->contains("language")) {
        const auto &value = doc->at("language");
        if (value.is_number_integer() && value >= 0 && value <= 5) return value.get<int>();
    }
    return 1;
}

bool SetLanguage(int language) {
    if (language < 0 || language > 5) return false;
    const auto path = Root() / "launcher.json";
    auto doc = ReadObject(path);
    if (!doc) return false;
    (*doc)["language"] = language;
    if (!WriteObject(path, *doc)) return false;
    // A graphics restart inherits the launcher's environment. Drop its old override.
    _putenv_s("DC2_LAUNCH_LANGUAGE", "");
    return true;
}
} // namespace dc2::profile
