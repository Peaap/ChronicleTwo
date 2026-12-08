#pragma once

#include <cstdlib>
#include <string_view>

namespace native60 {

inline constexpr float FieldSeconds = 1.0f / 60.0f;

inline bool Enabled() {
    static const bool enabled = [] {
        const char *value = std::getenv("DC2_NATIVE_60");
        if (value != nullptr && *value != '\0') {
            return std::string_view(value) == "1";
        }
#ifdef __SWITCH__
        return false;
#else
        return true;
#endif
    }();
    return enabled;
}

// Keep the authored step duration even when the host emits one frame per field.
inline int authored_fields = 2;
inline int FieldsPerFrame(int fields) {
    authored_fields = fields;
    return Enabled() ? 1 : fields;
}

inline float AuthoredStepSeconds() {
    return authored_fields * FieldSeconds;
}

inline thread_local float simulation_scale = 1.0f;

// Lets a preview that historically stepped every other update animate at its original speed on every field.
class ScopedSimulationScale {
    float previous = simulation_scale;

public:
    explicit ScopedSimulationScale(float scale) { simulation_scale *= scale; }
    ~ScopedSimulationScale() { simulation_scale = previous; }

    ScopedSimulationScale(const ScopedSimulationScale &) = delete;
    ScopedSimulationScale &operator=(const ScopedSimulationScale &) = delete;
};

inline float SimulationStepSeconds() {
    return (Enabled() ? FieldSeconds : AuthoredStepSeconds()) * simulation_scale;
}

inline float StepFraction() {
    return SimulationStepSeconds() / AuthoredStepSeconds();
}

} // namespace native60
