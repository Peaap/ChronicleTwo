#pragma once
#include "georamod_wasm.h"
#include <memory>
#include <vector>

namespace dc2::plugins {
class Guest {
public:
    virtual ~Guest() = default;
    // Copy out only the state and one proposed command after successful return.
    virtual void Invoke(gm_exchange &box) = 0;
};
std::unique_ptr<Guest> OpenGuest(std::vector<unsigned char> bytes);
} // namespace dc2::plugins
