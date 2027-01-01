#pragma once

#include "platform/datapacks.hpp"
#include <atomic>
#include "platform/georamod_rules.hpp"
#include <map>

namespace datapacks::manager {
using Order = std::vector<std::string>; // Highest priority first, including original ZIP suffixes.
struct Draft {
    std::filesystem::path directory;
    Order original;
    Order priority;
    Order disabled;
    void Toggle(size_t row);
    void Move(size_t row, int delta);
    void DisableAll();
};

struct Conflict {
    std::string path, winner, overridden;
};
struct ReportLine {
    std::string title, summary, description;
};
struct Asset {
    std::string pack, path;
    vfs::Ref file, original;
    std::string summary;
};
struct Thumbnail {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;
    std::string caption;
};
Thumbnail Preview(const vfs::Ref &file, bool cover = false);
struct ScanProgress {
    enum Phase { Files, Headers, Textures, Finishing };
    std::atomic<Phase> phase{Files};
    std::atomic_size_t done{0}, total{0};
};
struct Review {
    size_t cached_files = 0;
    Order priority;
    std::filesystem::path directory;
    std::vector<std::string> errors, warnings;
    std::vector<Conflict> conflicts;
    std::vector<ReportLine> dependencies, items;
    std::vector<Asset> assets;
    // Discard a review when a ZIP, loose file or containing directory changes.
    std::map<std::filesystem::path, std::filesystem::file_time_type> modified;
    std::size_t files = 0, textures = 0, recordings = 0;
    bool complete = false;
};

// Reading never rewrites a profile. Preserve missing configured packs for repair.
std::filesystem::path Directory();
std::filesystem::path TextureDirectory(const std::filesystem::path &directory);
std::string PartyProvider(const std::filesystem::path &directory);
Order ReadOrder(const std::filesystem::path &directory);
struct Listing {
    balance::Package package;
    std::string issue;
    bool asset_pack = false;
    size_t files = 0, textures = 0;
    uint64_t bytes = 0;
    size_t recordings = 0;
    std::int64_t modified = 0;
    vfs::Ref cover;
};
std::vector<Listing> Browse(const Draft &draft, const std::atomic_bool &cancel);
Draft Discover(const std::filesystem::path &directory);
bool SafeMode();
void ImportLegacy(const std::filesystem::path &directory, const std::atomic_bool &cancel);
std::vector<Replacement> Uploaded();
// Worker uses private mounts. Only startup can publish assets, definitions or modules.
Review Validate(const Draft &draft, std::shared_ptr<const vfs::Mount> originals,
                const std::atomic_bool &cancel, ScanProgress *progress = nullptr);
void Save(Draft &draft, const Review &review);
void CompareItems(Review &review, const std::shared_ptr<const vfs::Mount> &originals,
                  const std::atomic_bool &cancel);
} // namespace datapacks::manager
