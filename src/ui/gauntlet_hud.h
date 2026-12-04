// The lab gauntlet's line (lab_gauntlet=, hsm_clone_gauntlet.h): "LAB GAUNTLET: 12/40 - F8 stops", top centre, while it runs.
// Game thread.
#pragma once
#include <string>

namespace fetch::ui {

// show: the line on (made the first time on each HUD), saying text; off: hidden.
void GauntletHudTick(bool show, const std::string& text);

}  // namespace fetch::ui
