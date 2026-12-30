#pragma once

#include <optional>
#include <string>
#include <utility>

#include "campaign_save.hpp"

namespace dc2::session {
enum class Outcome { ReturnHome, LoadFailed, Restart, Quit, StartupFailed };

// The title mode has a parameterless callback. Only the game thread submits
// and consumes requests, including when the host pumps during a load.
struct Request {
    std::string filename;
};

struct Control {
    bool home = false;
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
