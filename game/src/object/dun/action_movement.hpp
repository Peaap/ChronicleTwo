#pragma once

#include <cmath>

#include "first_person_walk.hpp"
#ifndef KZ_PORT_RASTER_ONLY
#include "mainloop.hpp"
#endif

namespace dc2::action {

struct HorizontalMovement {
    float x;
    float z;
};

inline auto MovementStick() {
#ifdef KZ_PORT_RASTER_ONLY
    return PortMovementStick();
#else
    return InputKeyboardMovement{GamePad__2.GetLXf(), GamePad__2.GetLYf()};
#endif
}

inline HorizontalMovement CameraRelativeMovement(float camera_angle) {
    const auto stick = MovementStick();
    const float cos_angle = std::cos(camera_angle);
    const float sin_angle = std::sin(camera_angle);
    return {stick.x * cos_angle + stick.y * sin_angle,
            -stick.x * sin_angle + stick.y * cos_angle};
}

} // namespace dc2::action
