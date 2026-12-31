#pragma once
#include "georamod_wasm.h"
#include <memory>
#include <vector>

namespace dc2::plugins {
class Guest {
public:
    virtual ~Guest() = default;
    // Copy out only the state and one proposed command after successful return.
    // The same remaining tick allowance pays for both events and results.
    virtual void Invoke(gm_exchange &box, unsigned &fuel) = 0;
};
std::unique_ptr<Guest> OpenGuest(std::vector<unsigned char> bytes);
} // namespace dc2::plugins
