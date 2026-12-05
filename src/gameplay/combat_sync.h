// Severed-parts reader for Willie_BP ("Dismembered Parts Map"). Game thread only.
#pragma once
#include "session/hsm_combat.h"
#include "ue/engine.h"
#include <cstdint>

namespace hsm::game {

uint32_t ReadSeveredMask(ue::UObject* willie);

}  // namespace hsm::game
