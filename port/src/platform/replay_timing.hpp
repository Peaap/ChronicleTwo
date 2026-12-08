#pragma once

#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace replay_timing {

inline std::string_view Scenario() {
    static const std::string_view scenario = [] {
        const char *value = std::getenv("DC2_TIMING_REPLAY");
        return value ? std::string_view(value) : std::string_view{};
    }();
    return scenario;
}

inline bool TracesCampaign() {
    return Scenario() == "campaign" || Scenario() == "campaign-griffon";
}

inline bool TracesEventCamera() {
    return Scenario() == "opening" || TracesCampaign();
}

inline int simulation_fields = 0;
inline int origin = -1;

inline void Advance(int fields) {
    if (!Scenario().empty()) {
        simulation_fields += fields;
    }
}

inline void Ready() {
    if (origin < 0) {
        origin = simulation_fields;
        std::fprintf(stderr, "timing ready %d\n", origin);
    }
}

inline int Elapsed() {
    return origin < 0 ? -1 : simulation_fields - origin;
}

} // namespace replay_timing
