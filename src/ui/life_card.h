// The life card (life_card=1, 0.6.0): for a few seconds after a life of a Fetch brain ends (the clone's, the pilot's or the hired
// Fetch's), a small card at the bottom left with its figures: how long it lasted, the damage dealt and taken, the share of it
// armed and within reach, the moves played whole, and how it ended. Game thread.
#pragma once
#include <cstdint>
#include <string>

namespace fetch::ui {

struct LifeCardView {
    std::string title;   // "THE CLONE, LIFE 3"
    std::string who;     // the recording's name
    std::string figures; // "41 s   dealt 63   taken 120"
    std::string shares;  // "armed 88%   in reach 41%   moves 27"
    std::string how;     // how it ended
};

// show: the card on (made the first time on each HUD), with view; off: hidden.
void LifeCardTick(bool show, const LifeCardView& view);

}  // namespace fetch::ui
