#pragma once

class CActiveMonster;

namespace model_assets {
// Called on the owner thread before reusing a monster address.
void ForgetReservations(CActiveMonster &monster);
void RetireModeAssets();
}

namespace dc2::runtime {
// Run after the outgoing mode has finished its last use of these resources.
// Campaign and floor checkpoint data deliberately survive this boundary.
void RetireModeResources();
}
