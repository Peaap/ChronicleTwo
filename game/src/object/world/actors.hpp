#pragma once

#include "object/world/entity_handle.hpp"
#include "object/world/monster_combat.hpp"
#include <optional>
#include "platform/gameplay_events.hpp"
#include "scenesnd.hpp"

#include <vector>

namespace dc2::world {

// Game-thread only. Records borrow scene assignments. They never extend a
// model, script stack or arena lifetime. Slot numbers remain script-compatible.
enum class ActorState { Absent, Active, Suspended, Retiring };

class Actors {
    struct Record {
        EntityHandle id;
        scene::CharacterView binding;
        ActorState state = ActorState::Absent;
        EntityHandle target;
        int villager = -1;
        std::optional<MonsterCombat> combat{};
    };
    CScene &owner;
    std::vector<Record> slots;

    Record *Find(EntityHandle id) {
        if (!id || static_cast<size_t>(id.slot) >= slots.size()) return nullptr;
        auto &record = slots[id.slot];
        return record.id == id ? &record : nullptr;
    }

public:
    explicit Actors(CScene &scene) : owner(scene) {}
    Actors(const Actors &) = delete;
    Actors &operator=(const Actors &) = delete;

    EntityHandle Spawn(int slot, scene::CharacterResource resource, std::string_view name) {
        if (slot < 0 || slot >= owner.chara_num || static_cast<size_t>(slot) >= std::size(owner.chara))
            return {};
        if (!owner.chara[slot].AssignData(std::move(resource), name)) return {};
        return Capture(slot);
    }

    // A villager schedule cannot be inherited by a temporary event character
    // that happens to reuse the same slot.
    bool AttachVillager(EntityHandle id, int villager) {
        if (!Resolve(id)) return false;
        slots[id.slot].villager = villager;
        return true;
    }
    CCharacter2 *Villager(int slot, int villager) {
        if (slot < 0 || static_cast<size_t>(slot) >= slots.size() || villager < 0 ||
            slots[slot].villager != villager) return nullptr;
        return Resolve(slots[slot].id);
    }

    // Also covers direct slot copies performed by event and monster scripts.
    EntityHandle Capture(int slot) {
        if (slot < 0 || slot >= owner.chara_num || static_cast<size_t>(slot) >= std::size(owner.chara)) return {};
        if (static_cast<size_t>(slot) < slots.size()) {
            auto &existing = slots[slot];
            if (existing.binding.Get()) return existing.state == ActorState::Retiring ? EntityHandle{} : existing.id;
        }
        auto view = owner.GetCharacterView(slot);
        if (!view.Get()) return {};
        if (static_cast<size_t>(slot) >= slots.size()) slots.resize(slot + 1);
        auto &record = slots[slot];
        record = {NewHandle(slot), view, ActorState::Active, {}};
        return record.id;
    }

    ActorState State(EntityHandle id) {
        auto *r = Find(id);
        return r && id.slot < owner.chara_num && r->binding.Get() ? r->state : ActorState::Absent;
    }
    CCharacter2 *Resolve(EntityHandle id) {
        auto *r = Find(id);
        return r && id.slot < owner.chara_num && r->state == ActorState::Active ? r->binding.Get() : nullptr;
    }
    void Suspend(EntityHandle id, bool paused) {
        if (auto *r = Find(id); r && r->state != ActorState::Retiring)
            r->state = paused ? ActorState::Suspended : ActorState::Active;
    }
    // Bind only after the scene assignment is live and before the init script.
    bool BindMonster(EntityHandle id, MonsterCombat combat);
    const MonsterCombat *Combat(EntityHandle id) {
        if (!Resolve(id)) return nullptr;
        const auto &component = slots[id.slot].combat;
        return component ? &*component : nullptr;
    }
    void Retire(EntityHandle id) {
        if (auto *r = Find(id)) {
            r->combat.reset();
            r->state = ActorState::Retiring;
        }
    }
    void Target(EntityHandle actor, EntityHandle target) {
        if (auto *r = Find(actor)) r->target = target;
    }
    EntityHandle Target(EntityHandle actor) {
        auto *r = Find(actor);
        return r ? r->target : EntityHandle{};
    }
};

// Publish committed bindings at the simulation boundary. Do not invoke
// arbitrary subscribers from a model destructor or a half-finished spawn.
struct ActorChanges {
    std::vector<EntityHandle> previous;
    void Sync(CScene *scene);
};
} // namespace dc2::world
