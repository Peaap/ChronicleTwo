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

    void Stop(Outcome reason) {
        if (stopping) return;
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
