#pragma once

#include "save_json.hpp"

namespace dc2::save {
// Legacy primaries may be hand edited. Automatically selected sidecars must be checksummed.
SaveJsonError ReadVerifiedCopy(std::string_view text, SaveDocument &document);
SaveJsonError CheckedHeader(std::string_view text, SAVEDATA_INFO &info, bool *plus);

// Test instrumentation only. Never activated by settings or environment variables in the client.
enum class WriteStage { Protected, Prepared, Published };
using WriteObserver = void (*)(WriteStage);
void SetWriteObserver(WriteObserver observer);
} // namespace dc2::save
