#pragma once
#include <filesystem>
#include <string>

namespace discord_presence {
bool Start(const std::filesystem::path &profile);
std::string Dungeon(int stage, int floor, bool back_room);
bool Due();
std::string DungeonArt(int stage);
std::string MapArt(int map, int area);
void Update(std::string details, std::string state, std::string location = {}, int actor = -1);
void Stop();
}
