#pragma once
#include <cstdint>
#include <string>
class CUserDataManager;

namespace campaign {
struct Destination {
    int loop, map, dungeon, floor, tree;
};

void OnDungeonEvent(int event);
bool CanOfferPlus();
int CreatePlusAfterCredits(); // One-based new slot number, or zero on failure.
bool SourceProtected(int row);
bool BeginPlus();
int LatestRow(bool manual_only = false);
int SizeKiB(int loop);
bool Save(int &row, bool create, int loop, bool menu_list = false);
bool Load(int row, Destination &destination);
void ResetProgress();
void BindPlugins();
bool PendingStarterItems();
void GrantStarterItems(CUserDataManager &user);
int TrialBest(const std::string &key);
bool RestoreTrial(std::string &checkpoint, const std::string &key, int fields, int reward, bool crest, int hero, int &bonus);
// In-memory rollback for a suspended floor. Does not publish a slot or change autosave state.
std::string DungeonCheckpoint();
std::string WithExcursionRewards(const std::string &parent);
bool RestoreDungeonCheckpoint(const std::string &text);
} // namespace campaign
