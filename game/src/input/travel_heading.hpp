#pragma once

class mgCCameraFollow;

namespace dc2::input {
// Camera collision can move the eye while the player is holding forward.
// Only user steering should feed that movement back into locomotion.
float TravelHeading(mgCCameraFollow *camera);
void ResetTravelHeading();
} // namespace dc2::input
