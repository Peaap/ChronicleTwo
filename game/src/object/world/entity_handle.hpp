#pragma once

#include <atomic>
#include <cstdint>

namespace dc2::world {

// Values only. Serial numbers are process-wide so a new scene cannot
// accidentally accept an old handle, even at the same address.
struct EntityHandle {
    int slot = -1;
    std::uint64_t generation = 0;
    explicit operator bool() const { return slot >= 0 && generation != 0; }
    bool operator==(const EntityHandle &) const = default;
};

inline EntityHandle NewHandle(int slot) {
    static std::atomic<std::uint64_t> next{1};
    return {slot, next.fetch_add(1, std::memory_order_relaxed)};
}

class Actors;
} // namespace dc2::world
