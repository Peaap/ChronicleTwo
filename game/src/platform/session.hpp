#pragma once

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "campaign_save.hpp"

namespace audio { struct PendingTrack; }
namespace dc2::session {
void LogProcessMemory();
inline constexpr float arrival_duration = 0.85f;
enum class Outcome { ReturnHome, LoadFailed, Restart, Quit, StartupFailed };

// The title mode has a parameterless callback. Only the game thread submits
// and consumes requests, including when the host pumps during a load.
struct Request {
    std::string filename;
};

struct Control {
    bool home = false;
    bool resume_menu = false;
    float arrival_seconds = 0;
    // Shared by title sequence restarts until the next campaign returns to Home.
    std::string home_recording;
    std::weak_ptr<const ::audio::PendingTrack> home_track;
    std::string home_song, home_artist;
    int initial_language = 0;
    std::optional<Request> pending;
    std::optional<Outcome> outcome;

    bool stopping = false;
    bool failed_init = false;

    bool ReturningHome() const {
        return home && stopping && (outcome == Outcome::ReturnHome || outcome == Outcome::LoadFailed);
    }

    void Stop(Outcome reason) {
        // A single close during mode cleanup must survive the Home reset.
        if (stopping && !(ReturningHome() && (reason == Outcome::Quit || reason == Outcome::Restart))) return;
        stopping = true;
        pending.reset();
        outcome = reason;
    }

    void Select(Request request) {
        if (stopping) return;
        pending = std::move(request);
        outcome.reset();
    }
    bool Continue(campaign::Destination &target);
};

inline Control active;
} // namespace dc2::session
