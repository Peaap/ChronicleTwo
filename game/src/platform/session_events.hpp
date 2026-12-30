#pragma once

#include "platform/session.hpp"
#include "platform/window.hpp"

namespace dc2::session {
// Any host or mouse poll can consume the only close event. Finish the frame
// and leave teardown to the owner of the mode loop.
inline void PollWindowEvents() {
    if (!WindowPollEvents()) active.Stop(Outcome::Quit);
}
} // namespace dc2::session
