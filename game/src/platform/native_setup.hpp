#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

struct Config;
struct SDL_Window;
namespace vfs { class Mount; }

namespace dc2::setup {
struct Installation {
    std::filesystem::path root;
    std::shared_ptr<const vfs::Mount> mount;
    std::string error;
    explicit operator bool() const { return bool(mount); }
};

class Import {
public:
    Import() = default;
    Import(const Import &) = delete;
    Import &operator=(const Import &) = delete;
    ~Import();
    bool Start(const std::filesystem::path &profile, const std::filesystem::path &source);
    bool Running() const;
    std::uintmax_t BytesWritten() const;
    int Percent() const;
    Installation Finish();
    void Cancel();
private:
    void *process = nullptr;
    std::filesystem::path staging;
};

Installation Inspect(std::filesystem::path root);
Installation Resolve(const std::filesystem::path &requested, const std::filesystem::path &profile);
bool Remember(const std::filesystem::path &profile, const std::filesystem::path &requested, const Installation &data);
Installation Run(SDL_Window *window, const std::filesystem::path &requested, const std::filesystem::path &profile,
                 std::string error);
void Index(Installation data);
Config SafeDisplay(Config config);
void WatchGraphicsStartup(bool enable);
} // namespace dc2::setup
