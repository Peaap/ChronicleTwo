#pragma once

namespace desktop_ui {
// The title and pause menus open this dialog from their Quit to Desktop rows.
enum class HomeAction { None, NewGame, Load, Title, Spheda, FreeRace };
void ResetHome(int unlocks, bool return_to_extras = false);
int HomeTitleSelection();
HomeAction RunHome();
void DrawHome(int alpha, bool interactive);
void DrawHomeMusic(float logo_visibility, int alpha);
void DrawLabStatus();
bool CanQuit();
void OpenQuit();
bool HomeConfirmed();
bool RunQuit(bool enabled);
void DrawQuit();
// The pause menu opens the permanent-upgrade journal as a modal.
void OpenUpgrades();
bool UpgradesOpen();
bool RunUpgrades(bool enabled);
void DrawUpgrades();
void FloorSelectionDrawn();
void StepUpgradeNotice(bool in_game);
// Requests an orderly shutdown followed by a new Windows game process.
void RequestRestart();
bool RestartRequested();
// Called with the real synchronous autosave result; never claims an unwritten save succeeded.
void AutosaveCompleted(bool success);
struct SaveNotice;
void LoadAutosaveArt();
void ReleaseAutosaveArt();
void DrawAutosave(const SaveNotice &notice, double now);
void DrawAutosave();
} // namespace desktop_ui
