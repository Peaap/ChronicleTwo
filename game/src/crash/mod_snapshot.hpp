#pragma once

#include <array>
#include <atomic>
#include <string_view>

namespace crash_detail {
// Publish on the game thread. A crash must never block on an interrupted
// publisher, allocate, or traverse a pack or plugin whose lifetime is ending.
class ModSnapshot {
    std::array<char, 4096> bytes{};
    std::size_t length{};
    mutable std::atomic_flag busy = ATOMIC_FLAG_INIT;
public:
    void Set(std::string_view text) noexcept {
        if (busy.test_and_set(std::memory_order_acquire)) return;
        length = 0;
        for (unsigned char ch : text) {
            if (length == bytes.size()) {
                bytes[length-3] = bytes[length-2] = bytes[length-1] = '.';
                break;
            }
            bytes[length++] = ch < 32 || ch == 127 ? '?' : static_cast<char>(ch);
        }
        busy.clear(std::memory_order_release);
    }

    template<class Sink>
    void Read(Sink &&sink) const noexcept {
        if (busy.test_and_set(std::memory_order_acquire)) {
            sink("updating");
            return;
        }
        sink(length ? std::string_view(bytes.data(), length) : std::string_view("-"));
        busy.clear(std::memory_order_release);
    }
};

inline ModSnapshot active_packs, active_plugins, starting_plugin;
} // namespace crash_detail
