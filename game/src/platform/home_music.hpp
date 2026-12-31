#pragma once
#include <filesystem>
#include <string>

namespace dc2::home_music {
struct Result { int added = 0, existing = 0, failed = 0; };
Result Import(const std::filesystem::path &source, const std::filesystem::path &profile);
void Choose();
std::string Status();
}
