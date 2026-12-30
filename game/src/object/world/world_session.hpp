#pragma once

#include "object/world/actors.hpp"

#include <memory>
#include <optional>
#include <utility>

class CScene;
namespace dc2::scene { class MapReadStorage; }

namespace dc2::world {

// Only the game thread drives a transition. The scene owns the bytes and the
// stack lifetime. A recycled slot (even at the same address) is not a ticket.
enum class Progress { Idle, Loading, Ready, Failed, Retired };

class SubmapRequest {
public:
    int Destination() const { return destination; }
    int Slot() const { return slot; }
    void Begin(CScene &scene, int parent, int target);
    Progress Advance(CScene &scene, int parent, bool wait);
    void Cancel(CScene &scene);

private:
    bool Owns(const CScene &scene) const;
    const CScene *owner = nullptr;
    std::weak_ptr<scene::MapReadStorage> storage;
    int origin = -1;
    int destination = -1;
    int slot = -1;
};

struct Town {
    int exterior = -1;
    int submap = -1;
    int interior = -1;
    int previousInterior = -1;
    int returnSubmap = -1;
    SubmapRequest pending;

    void Enter(int id) {
        previousInterior = interior;
        interior = id;
    }
};

// One visit per playable floor, independent of the autosave preference.
// Re-entering the same floor after mode teardown starts a fresh visit.
struct Arrivals {
    using Floor = std::pair<int, int>;
    std::optional<Floor> floor;
    std::optional<int> town;

    std::optional<Floor> Leave() {
        town.reset();
        Saved();
        return std::exchange(floor, std::nullopt);
    }

    void Begin(Floor id, bool capture) {
        floor = id;
        pending = capture;
        delay = 0;
    }

    bool Pending() const { return pending; }
    bool Due() { return pending && (delay == 0 || --delay == 0); }
    void Retry() { delay = 180; }
    void Saved() { pending = false; delay = 0; }

private:
    bool pending = false;
    int delay = 0;
};

// The engine runs one playable world at a time. No scene-owned resource
// survives through this interface. Save files keep their original fields.
struct WorldSession {
    Town town;
    Arrivals arrivals;
    ActorChanges actors;
};

inline WorldSession &Session() {
    static WorldSession session;
    return session;
}

void CancelSubmap(CScene &scene);
Progress AdvanceSubmap(CScene &scene, bool wait);
} // namespace dc2::world

namespace dc2::io {
void FinishBackgroundReads();
}
