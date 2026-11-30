// The overlay that shows the clone thinking (show_mind=1, the menu's "Show the clone thinking"). 0.6.1 (mind_style=new, the
// default): top right, what the clone plays and where in its recording, why, the foe on a half disc in front of it, and the
// cheapest moments it weighed with their cost (for a trained model, the odds of its next kinds of move). mind_style=old: 0.5.x's
// panel on the left, with the match map. shared/clone/hsm_clone_mind.h works it out; this only draws it. docs/CLONE.md.
// Game thread.
#pragma once
#include "clone/hsm_clone_mind.h"
#include <cstdint>
#include <string>
#include <vector>

namespace fetch::ui {

// A moment the clone weighed, on the match map (hsm_clone_mind.h MapPoint). colour: SourceColour, the player it came from.
struct MindDot { hsm::clone::MapPoint at; int colour = 0; bool picked = false; };
// A bar: a moment's cost (shorter fits better), or a kind of move's odds. share 0..1; colour -1: the accent.
// at: where in the recording the moment is ("14:02"), empty for a model's; fit: the new panel's bar (hsm_clone_mind.h FitOf).
struct MindBar { std::string label, value; float share = 0; int colour = -1; bool picked = false; std::string at; float fit = 0; };

struct MindView {
    uint32_t seq = 0;               // one more each look: the map and bars change only then
    bool model = false;             // a trained model: odds bars, no map
    std::string playing, detail;    // "W+A guard R, longsword"; "from Ana   1.4 s   best match"
    hsm::clone::MapPoint foe;       // where the foe is now
    bool foeKnown = false;
    std::vector<MindDot> dots;      // at most kTraceTop
    std::vector<MindBar> bars;      // at most kMindBars
    std::vector<std::string> sources;   // a merged clone's players, in their colours (at most kSourceColours); one: none shown
    // The new panel (0.6.1).
    bool oldStyle = false;          // mind_style=old: the panel above
    std::string hideKey;            // "=": the key that hides it; empty: none
    std::string plays, move, why;   // "Plays Ana, 14:02 in"; "W+A guard R, longsword, 1.4 s into it"; "Purpose: fighting · foe 2.1 m, ahead and left"
    hsm::clone::RadarPoint radar;   // the foe, with foeKnown
};

constexpr int kMindBars = hsm::clone::kTraceTop > int(hsm::clone::kOddsShown) ? hsm::clone::kTraceTop : int(hsm::clone::kOddsShown);

// Draws the overlay (show) or hides it. Made the first time it shows on each HUD.
void MindTick(bool show, const MindView& view);

}  // namespace fetch::ui
