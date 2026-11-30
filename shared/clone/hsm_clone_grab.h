// keep_weapon (docs/CLONE.md, "Whole swings"): the replay clone does not drop, throw or sheathe its own weapon by playing a grab
// press that a cut of the recording made, and it does throw, drop and sheathe as the player did. The game reads a grab key by
// when it is let go (Willie_BP InpActEvt_Grab_Left/Right and the 0.25 s RetriggerableDelay after the press): with something in the
// hand, let go within 0.25 s throws it (Set Up Left/Right Hand Weapon with nothing, Just Thrown set: it flies on and can hurt),
// held longer sheathes it; with an empty hand, let go within 0.25 s grabs what is in reach (a weapon, an arm), held longer draws
// a sheathed weapon. A weapon knocked out of the hand is no input at all (ReceiveTick: the grip's constraint force beat its
// strength, Set Up ... Hand Weapon with Dropped With no Damage), so this never stops that, and the hand is empty after it.
// The clone jumps between moments of the recording about three times a second, so a press is cut to a tap, or starts half way,
// or a pick-up the player made with an empty hand is played by a hand that holds: each throws what it holds.
// So, for each hand: a press plays only from its recorded start, and then for exactly as long as it was recorded, whatever the
// clone plays meanwhile; the tail of a press, a clip that starts with the key already down, never plays; and a hand that holds
// something plays a press only if the player's hand held something as it began, so the player's own throws, drops and
// sheathes are played and a pick-up is never turned into a throw. An empty hand plays every whole press (a pick-up, a grab, a
// draw, or what was a throw for the player: with nothing in hand it grabs).
// Pure logic; the Brain says where a recorded press began (Brain::TakeGrabRises), the Driver filters with it.
// Unit-tested in test_hsm_clone_grab.cpp.
#pragma once
#include "hsm_clone.h"
#include <array>
#include <cstdint>

namespace hsm::clone {

constexpr int kGrabHands = 2;           // 0 the right hand (Action::GrabRight, weapons[0], kMyReach), 1 the left
inline uint32_t GrabBit(int hand) { return 1u << uint32_t(hand == 0 ? Action::GrabRight : Action::GrabLeft); }
constexpr uint32_t kGrabBits = (1u << uint32_t(Action::GrabRight)) | (1u << uint32_t(Action::GrabLeft));
class GrabGuard {
public:
    void Reset() { left_.fill(0); fresh_.fill(true); holds_.fill(false); hidden_ = played_ = letGo_ = 0; }
    // At each look: what the hands hold now. A hand that has just played a press is not known again until this says. Between
    // looks the hand is taken to hold what it last held, so a pick-up begun in the few hundred ms after a knock-out, before the
    // next look, is kept back.
    void See(const float* seen) {
        for (int h = 0; h < kGrabHands; ++h) { holds_[size_t(h)] = HandHolds(seen, h); fresh_[size_t(h)] = true; }
    }
    // One frame. buttons: what the brain plays; rises: for each hand, the recorded press the brain came to the start of in this
    // frame (ms 0: none began). Gives the buttons with the grab bits as the guard has them.
    uint32_t Filter(uint32_t buttons, const std::array<GrabRise, kGrabHands>& rises, float dtMs) {
        for (int h = 0; h < kGrabHands; ++h) {
            const size_t i = size_t(h);
            bool on = false;
            if (left_[i] > dtMs * .5f) { on = true; left_[i] -= dtMs; }        // a press playing its recorded length
            else {
                left_[i] = 0;
                const GrabRise& r = rises[i];
                if (r.ms > 0) {
                    // Kept back: the hand's state is not known since the last press, or it holds something and the player's
                    // did not (a pick-up of theirs would throw what the clone holds).
                    if (!fresh_[i] || (holds_[i] && !r.held)) ++hidden_;
                    else {
                        on = true; left_[i] = r.ms - dtMs; fresh_[i] = false; ++played_;
                        if (holds_[i]) ++letGo_;
                    }
                }
            }
            buttons = on ? buttons | GrabBit(h) : buttons & ~GrabBit(h);
        }
        return buttons;
    }
    // Lets go: the fighter is down or leaves, or the clone stops.
    void Release() { left_.fill(0); }
    bool pressing(int hand) const { return left_[size_t(hand)] > 0; }
    bool holds(int hand) const { return holds_[size_t(hand)]; }
    uint32_t hidden() const { return hidden_; }   // presses not played, since Reset
    uint32_t played() const { return played_; }   // presses played whole, since Reset
    uint32_t letGo() const { return letGo_; }     // of those, played with something in the hand: the player's throws, drops, sheathes
private:
    std::array<float, kGrabHands> left_{};
    std::array<bool, kGrabHands> fresh_{true, true}, holds_{};
    uint32_t hidden_ = 0, played_ = 0, letGo_ = 0;
};

}  // namespace hsm::clone
