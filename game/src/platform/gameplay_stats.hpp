#pragma once
#include <filesystem>

// Game-thread instrumentation. Only the developer launch flag opens a local log.
namespace gameplay_stats {
bool Begin(const std::filesystem::path &root);
void Record(const char *event, double amount = 1, int item = -1, int companion = -1,
            int monster = -1, int level = -1, int target = -1);
void Enter(int stage, int floor, int companion);
void Leave();
void End();
}
