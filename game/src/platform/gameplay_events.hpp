#pragma once

#include <type_traits>
#include <cstdint>

namespace dc2::events {
enum class Kind {
    FloorEnter,
    FloorExit,
    FloorClear,
    MonsterHpLost,
    LethalHit,
    MonsterDefeated,
    CharacterDamaged,
    HitKo,
    Death,
    ItemAcquired,
    ItemRemoved,
    EquipmentChanged,
    RewardGranted,
    ExpeditionSent,
    ExpeditionCollected,
    BackRoomClaimed,
    FusionGained,
    FusionSpent,
    SpecialistFusion,
    WeaponLevel,
    BuildUp,
    WeaponAbs,
    Wear,
    RepairUsed,
    Fp,
    SphedaLoss,
    SphedaWin,
    SphedaMedal,
    SphedaUnfinished,
    SphedaRetry,
    SphedaRevisit,
    SphedaCourseReady,
    SphedaPlayStopped,
    SphedaStrokesConsumed,
    AutosaveSucceeded,
    AutosaveFailed,
    ActorSpawned,
    ActorRetired,
};

// A fact about a completed operation, never a request to perform one.
// IDs are values. No pointers into the current scene, inventory or profile.
struct Event {
    Kind kind;
    double amount = 1;
    int item = -1, companion = -1, monster = -1, level = -1, target = -1;
    int stage = -1, floor = -1, character = -1, slot = -1, job = -1;
    bool credited = false;
    std::uint64_t generation = 0;
};

// Boot and language setup construct temporary loadouts through the same
// setters as live play. These are not actions taken by the player.
class LoadoutSetup {
    inline static thread_local unsigned depth = 0;
public:
    LoadoutSetup() noexcept { ++depth; }
    ~LoadoutSetup() { --depth; }
    LoadoutSetup(const LoadoutSetup &) = delete;
    LoadoutSetup &operator=(const LoadoutSetup &) = delete;
    static bool Active() noexcept { return depth != 0; }
};

// The game thread owns subscriptions. Callbacks run synchronously, newest
// first. Keep the callback alive longer than the nonmovable subscription.
// Worker threads cannot deliver notifications into the game thread.
class Subscription {
    struct Cursor {
        Subscription *next;
        Cursor *outer;
    };
    inline static thread_local Subscription *head = nullptr;
    inline static thread_local Cursor *active = nullptr;
    Subscription *next = head;
    void *context;
    void (*invoke)(void *, const Event &) noexcept;

public:
    static unsigned ListenerCount() noexcept {
        unsigned count=0;
        for (auto *it=head; it; it=it->next) ++count;
        return count;
    }
    template<class F>
    explicit Subscription(F &callback) noexcept
        : context(&callback), invoke([](void *p, const Event &event) noexcept {
              (*static_cast<F *>(p))(event);
          }) {
        static_assert(std::is_nothrow_invocable_v<F &, const Event &>);
        head = this;
    }
    Subscription(const Subscription &) = delete;
    Subscription &operator=(const Subscription &) = delete;

    ~Subscription() {
        // A callback may remove itself or a pending listener, including
        // during a nested emission. New listeners start with the next event.
        for (auto *cursor = active; cursor; cursor = cursor->outer)
            if (cursor->next == this) cursor->next = next;
        auto **link = &head;
        while (*link && *link != this) link = &(*link)->next;
        if (*link) *link = next;
    }

    friend void Publish(Event event) noexcept;
};

inline void Publish(Event event) noexcept {
    if (!Subscription::head || LoadoutSetup::Active()) return;
    Subscription::Cursor cursor{Subscription::head, Subscription::active};
    Subscription::active = &cursor;
    while (auto *listener = cursor.next) {
        cursor.next = listener->next;
        listener->invoke(listener->context, event);
    }
    Subscription::active = cursor.outer;
}
} // namespace dc2::events
