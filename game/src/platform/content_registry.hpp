#pragma once

#include <span>

class CGameDataUsed;
struct SaveDocument;

namespace dc2::catalog {
// Load during startup, before exposing any save to gameplay. Views are borrowed
// until the next successful catalog load, including the debug menu reload.
bool LoadCampaign();
bool Ready();
std::span<const int> ItemIds();
bool ValidInventory(const SaveDocument &document);
bool ValidItem(const CGameDataUsed &item);
}
