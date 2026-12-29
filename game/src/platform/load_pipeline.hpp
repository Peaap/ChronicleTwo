#pragma once

#include <cstdlib>
#include <future>
#include <string_view>
#include <system_error>

namespace dc2::loading {
inline bool PipelineEnabled() {
    static const bool enabled = [] {
        const auto *value = std::getenv("DC2_ASYNC_READS");
        return !value || std::string_view(value) != "0";
    }();
    return enabled;
}

// One outstanding batch per registration. A future from launch::async joins
// on unwind, before any borrowed catalog entries leave scope.
template<class Work>
std::future<void> LookAhead(Work work) {
    try {
        return std::async(std::launch::async, work);
    } catch (const std::system_error &) {
        work();
        return {};
    }
}
} // namespace dc2::loading
