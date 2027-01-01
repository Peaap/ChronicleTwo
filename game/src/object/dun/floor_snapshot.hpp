#pragma once
#include <memory>
#include <string>

struct INIT_LOOP_ARG;
class CMapParts;
namespace dc2::floor {
struct Snapshot;
// Game thread. Neither the original scene nor its arena may be retained.
bool SuspendParent();
bool ReturnToParent(INIT_LOOP_ARG &next);
void ResetSession();
bool Tracking();
bool HasParent();
bool BackFloor();
bool InTrial();
int TrialTier();
int TrialEvent(int event);
bool RedirectTrialExit(INIT_LOOP_ARG &next);
bool TrialLoadoutLocked();
void TrialWeaponUse(int slot, float wear);
bool SelectingTrial();
bool AtTrialGate();
void FinishTrialExit();
void OnScriptStart(int event);
bool CacheBlocked();
// -1 outside the bonus chest script. Otherwise the actual number granted.
int GrantCache(int item, int count);
bool UnclaimedCache();
bool ClaimedCache();
int BackPreset(int choice, int floor, int count);
void InstallBackExit();
bool IsBackExit(const CMapParts *part);
bool IsBackExitEvent(int part);
bool GateLocked();
bool GeneratedRoutes(int mask);
bool HasBackGate();
bool NearEntrance();
bool CanUseGate();
void FinishGateSelection(int selected);
bool RequestGateAction();
void MonsterDefeated();
bool BackStep(INIT_LOOP_ARG &next);
std::string BackNotice();
void LeaveDungeon(bool nextDungeon);
bool WriteSession(std::string &progress);
bool ReadSession(std::string &progress, int stage, int floor);
void ResumeStep();
void BindLoadedCampaign();
std::shared_ptr<const Snapshot> Capture();
bool Restore(const Snapshot &snapshot);
bool Matches(const Snapshot &snapshot);
void PrepareReturn(const Snapshot &snapshot, INIT_LOOP_ARG &next);
void OnRoomSetup();
void PrepareAreas();
bool BuildingBackArea();
bool ReplayStep(INIT_LOOP_ARG &next);
bool PartyReplay(int loop, INIT_LOOP_ARG &next);
unsigned RandomState();
}
