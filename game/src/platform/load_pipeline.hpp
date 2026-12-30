#pragma once

#include "platform/jobs.hpp"

#include <cstdlib>
#include <string_view>

namespace dc2::loading {
inline bool PipelineEnabled() {
    static const bool enabled = [] {
        const auto *value = std::getenv("DC2_ASYNC_READS");
        return !value || std::string_view(value) != "0";
    }();
    return enabled;
}

template<class Work>
jobs::Job LookAhead(Work work) {
    return jobs::LookAhead().Submit(std::move(work));
}
} // namespace dc2::loading
