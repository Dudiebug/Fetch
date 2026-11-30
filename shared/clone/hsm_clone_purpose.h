// What the clone is for, moment to moment (clone_purpose=1; docs/CLONE.md, "Purpose"). The replay clone picks the recorded
// moment that looks most like now, and nothing tells it why the player was doing what they did there: a run across the arena to
// a weapon and a run to nowhere look alike for most of their length. So each row of a recording is given a purpose by hindsight,
// from what came of it in the seconds after: closing on the foe, fighting, fetching a weapon, getting up, holding off, or
// finishing a foe who is down. In a fight the clone's purpose is what it sees where that settles it (it is on the ground; the
// foe is; the foe is in reach), and otherwise the purpose of the recorded moment that fits best now. It then stays with that
// purpose for about as long as the player stayed with it at a time, and rows of another purpose cost more (kOffLabel): it
// does not start for the foe and stop a third of a second later because another moment fits a little better. A purpose that
// gets nowhere is given up for a while, and the clone then plays as it would without any of this. Pure logic;
// hsm_clone_rework.h's Driver runs it.
#pragma once
#include "hsm_clone.h"
#include <array>
#include <vector>

namespace hsm::clone {

// Holding: staying off the foe, standing or moving, without closing. Finishing and Sparing: a foe on the ground near, whom the
// player hurt before it was up, or did not (where the recording's events say; where they do not, it is Finishing as before).
// None: not labelled, or no purpose now (nothing is gated).
enum class Purpose : uint8_t { None, Closing, Fighting, Fetching, Recovering, Holding, Finishing, Sparing };
constexpr int kPurposes = 8;
constexpr int kFoePlace = 17;               // Features: the foe's place ahead of the camera, x then y (Brain::SetAim)
constexpr float kFightM = 2.5f;             // nearer than this to a standing foe the player is fighting (as kWalkOffM)
constexpr float kPurposeAheadMs = 4000.f;   // hindsight: how far ahead in a row's stretch of play what came of it is read (as kReachMs)
constexpr float kPurposeBlinkMs = 500.f;    // closing or holding off for less than this, between two runs of the other, is not a choice
constexpr float kCloseGainM = .5f;          // closing: the foe got this much nearer in that time, or inside kFightM
constexpr uint32_t kPurposeMinRows = 200;   // a purpose the recording shows in fewer rows than this is not chosen (about 10 s of play)
constexpr float kProgressMs = 3000.f;       // closing or fetching that got no nearer in this long is given up
constexpr float kGiveUpMs = 8000.f;         // and no purpose is chosen for this long: the clone plays as it did without one

inline const char* PurposeName(Purpose p) {
    static const char* const names[kPurposes] = {"none", "closing", "fighting", "fetching", "getting up", "holding off", "finishing", "letting a downed foe be"};
    return size_t(p) < size_t(kPurposes) ? names[size_t(p)] : "none";
}
inline bool Armed(const float* row) { return row[13] > .5f || row[14] > .5f; }
inline bool LooseThere(const float* row) { return row[kLoose + 3] > .5f; }
inline float LooseMetres(const float* row) { const float r = std::hypot(row[kLoose], row[kLoose + 1]); return r <= 3.f ? r : 3.f + (r - 3.f) / .25f; }
inline bool Stepping(const float* row) { return row[35] + row[36] + row[37] + row[38] > .5f; }

// The purposes a row may have for the clone to play it while it has purpose p, a bit each (Brain::SetAllow).
inline uint32_t AllowedFor(Purpose p) {
    auto bit = [](Purpose x) { return 1u << uint32_t(x); };
    switch (p) {
        case Purpose::Closing: return bit(Purpose::Closing) | bit(Purpose::Fighting);
        case Purpose::Fighting: return bit(Purpose::Fighting) | bit(Purpose::Closing);
        case Purpose::Fetching: return bit(Purpose::Fetching);
        case Purpose::Recovering: return bit(Purpose::Recovering);
        case Purpose::Holding: return bit(Purpose::Holding);
        case Purpose::Finishing: return bit(Purpose::Finishing);
        case Purpose::Sparing: return bit(Purpose::Sparing);
        default: return ~0u;
    }
}

// Each row's purpose, by hindsight, and what the player's choices came to.
struct Purposes {
    std::vector<uint8_t> label;                 // a Purpose a row
    std::array<uint32_t, kPurposes> rows{};     // how many rows of each
    std::array<float, kPurposes> runMs{};       // how long the player stayed with each at a time, on average
    float fetchShare = 0;                       // with empty hands and a weapon lying there: the share of the time they went for it
    float finishShare = 0;                      // with a foe on the ground near: the share of the time they were finishing it
    float closeShare = 0;                       // far from a standing foe: the share of the time they were closing
    Purposes() = default;
    explicit Purposes(const Db& db) {
        const uint32_t n = db.rows();
        label.assign(n, uint8_t(Purpose::None));
        // How long each row's clip is, and whether its stretch of play ends in it.
        std::vector<float> ms(n, 0.f);
        std::vector<uint8_t> last(n, 0);
        for (uint32_t r = 0; r < n; ++r) {
            const uint32_t to = r + 1 < n ? db.start(r + 1) : db.samples();
            for (uint32_t s = db.start(r); s < to; ++s) { ms[r] += db.sample(s).dtMs; last[r] = last[r] || db.sample(s).end; }
        }
        uint32_t bare = 0;
        for (uint32_t r = 0; r < n; ++r) {
            const float* f = db.row(r);
            if (db.LeftOut(r) != Out::Played) continue;   // the clone does not play it: it says nothing of the player's choices either
            Purpose p = Purpose::None;
            if (MeDown(f)) p = Purpose::Recovering;
            else if (FoeDown(f)) p = FoeMetres(f) <= kWalkOffM ? Purpose::Finishing : Purpose::None;
            else {
                // What came of it: the rows of the same stretch in the next kPurposeAheadMs.
                const float m = FoeMetres(f);
                const bool empty = !Armed(f) && LooseThere(f);
                bool gotWeapon = false, gotNearer = false;
                float ahead = 0;
                for (uint32_t q = r; !last[q] && q + 1 < n && ahead < kPurposeAheadMs;) {
                    ahead += ms[q];
                    const float* g = db.row(++q);
                    gotWeapon = gotWeapon || Armed(g);
                    gotNearer = gotNearer || (!FoeDown(g) && (FoeMetres(g) < kFightM || FoeMetres(g) <= m - kCloseGainM));
                }
                if (empty) ++bare;
                if (empty && gotWeapon) p = Purpose::Fetching;
                else if (m < kFightM) p = Purpose::Fighting;
                else p = Stepping(f) && gotNearer ? Purpose::Closing : Purpose::Holding;
            }
            label[r] = uint8_t(p);
        }
        // Closing or holding off for under kPurposeBlinkMs, between two runs of the other: a key let go for a moment on the way
        // in, or a step taken while holding off. Not a change of mind.
        auto away = [](uint8_t l) { return l == uint8_t(Purpose::Closing) || l == uint8_t(Purpose::Holding); };
        for (uint32_t r = 1; r < n;) {
            uint32_t q = r;
            float run = 0;
            while (q < n && label[q] == label[r] && !last[q]) run += ms[q++];
            const bool whole = q < n && label[q] != label[r];   // the run ended by changing, not with its stretch
            if (whole && away(label[r]) && run < kPurposeBlinkMs && !last[r - 1] && away(label[r - 1]) && label[r - 1] != label[r] && label[q] == label[r - 1])
                for (uint32_t k = r; k < q; ++k) label[k] = label[r - 1];
            r = q > r ? q : r + 1;
        }
        // A foe on the ground near, and the events known: finishing only if the player hurt it again before it was up.
        {
            const std::vector<FightEvent>& ev = db.events();
            size_t e = 0;
            for (uint32_t r = 0; r < n;) {
                if (label[r] != uint8_t(Purpose::Finishing)) { ++r; continue; }
                uint32_t q = r;
                do ++q; while (q < n && label[q] == uint8_t(Purpose::Finishing) && !last[q - 1]);
                const uint32_t from = db.start(r), to = q < n ? db.start(q) : db.samples();
                while (e < ev.size() && ev[e].sample <= from) ++e;   // the blow that put it down is not one
                bool hurt = false;
                for (size_t k = e; k < ev.size() && ev[k].sample < to; ++k) hurt = hurt || (ev[k].kind == uint8_t(Ev::Damage) && ev[k].who == kFoe);
                if (db.EventsKnown(from) && !hurt) std::fill(label.begin() + std::ptrdiff_t(r), label.begin() + std::ptrdiff_t(q), uint8_t(Purpose::Sparing));
                r = q;
            }
        }
        for (uint32_t r = 0; r < n; ++r) ++rows[label[r]];
        const uint32_t downed = rows[size_t(Purpose::Finishing)] + rows[size_t(Purpose::Sparing)];
        finishShare = downed ? float(rows[size_t(Purpose::Finishing)]) / float(downed) : 0.f;
        fetchShare = bare ? float(rows[size_t(Purpose::Fetching)]) / float(bare) : 0.f;
        const uint32_t farRows = rows[size_t(Purpose::Closing)] + rows[size_t(Purpose::Holding)];
        closeShare = farRows ? float(rows[size_t(Purpose::Closing)]) / float(farRows) : 0.f;
        // How long a run of one purpose lasts.
        std::array<double, kPurposes> total{}, runs{};
        for (uint32_t r = 0; r < n;) {
            uint32_t q = r;
            float run = 0;
            bool ended = false;
            for (; q < n && label[q] == label[r] && !ended; ++q) { run += ms[q]; ended = last[q] != 0; }
            total[label[r]] += run; runs[label[r]] += 1;
            r = q;
        }
        for (size_t x = 0; x < size_t(kPurposes); ++x) runMs[x] = runs[x] > 0 ? float(total[x] / runs[x]) : 0.f;
    }
    bool Has(Purpose p) const { return rows[size_t(p)] >= kPurposeMinRows; }
};

// The clone's purpose in a fight, chosen at each look.
class Chooser {
public:
    Chooser() = default;
    explicit Chooser(const Purposes* p) : p_(p) {}
    bool on() const { return p_ != nullptr; }
    void Reset(uint32_t seed) {
        rng_ = seed * 2654435761u + 12345u;
        now_ = Purpose::None; heldMs_ = dwellMs_ = clockMs_ = checkMs_ = 0; noneUntilMs_ = -1;
        fetchDrawn_ = fetch_ = false; gaveUp_ = 0; startM_ = 0;
        downDrawn_ = false; down_ = Purpose::Finishing;
    }
    // seen: what the clone sees now. ms: since the look before. natural(): the purpose of the recorded moment that fits best now
    // with no purpose asked of it (Brain::Peek), called only when the choice is open.
    template <class Natural>
    Purpose Choose(const float* seen, float ms, Natural&& natural) {
        if (!p_) return Purpose::None;
        clockMs_ += ms; heldMs_ += ms; checkMs_ += ms;
        const bool empty = !Armed(seen) && LooseThere(seen);
        if (!empty) fetchDrawn_ = false;   // armed again, or nothing to fetch: the next time is a new choice
        if (!FoeDown(seen)) downDrawn_ = false;
        Purpose want;
        if (MeDown(seen)) want = Purpose::Recovering;
        else if (FoeDown(seen) && FoeMetres(seen) > kWalkOffM) want = Purpose::None;
        else if (FoeDown(seen)) {
            if (!downDrawn_) {   // once each time the foe goes down: finish it, or let it be
                downDrawn_ = true;
                const Purpose fits = natural();
                down_ = fits == Purpose::Finishing || fits == Purpose::Sparing ? fits : Rand() < p_->finishShare ? Purpose::Finishing : Purpose::Sparing;
                if (!p_->Has(down_)) down_ = down_ == Purpose::Finishing ? Purpose::Sparing : Purpose::Finishing;
            }
            want = down_;
        }
        else {
            if (empty && !fetchDrawn_) {   // once each time its hands are empty with a weapon there
                fetchDrawn_ = true;
                const Purpose fits = natural();
                fetch_ = fits == Purpose::Fetching || (fits == Purpose::None && Rand() < p_->fetchShare);
            }
            if (empty && fetch_) want = Purpose::Fetching;
            else if (FoeMetres(seen) < kFightM) want = Purpose::Fighting;
            else if ((now_ == Purpose::Closing || now_ == Purpose::Holding) && heldMs_ < dwellMs_) want = now_;   // far: it stays with its choice a while
            else {
                want = natural();
                // The best fit is something else (a fight at arm's length, say): the player's own odds far from a foe.
                if (want != Purpose::Closing && want != Purpose::Holding) want = Rand() < p_->closeShare ? Purpose::Closing : Purpose::Holding;
                if (!p_->Has(want)) want = want == Purpose::Closing ? Purpose::Holding : Purpose::Closing;
                // as long as the player stayed with it at a time, give or take half
                if (want != now_ || heldMs_ >= dwellMs_) { dwellMs_ = p_->runMs[size_t(want)] * (.5f + Rand()); if (want == now_) heldMs_ = 0; }
            }
        }
        if (!p_->Has(want)) want = Purpose::None;   // the recording does not show it: nothing is gated
        if (clockMs_ < noneUntilMs_ && (want == Purpose::Closing || want == Purpose::Fetching)) want = Purpose::None;
        const float goal = want == Purpose::Fetching ? LooseMetres(seen) : FoeMetres(seen);
        if (want != now_) { now_ = want; heldMs_ = checkMs_ = 0; startM_ = goal; }
        else if ((want == Purpose::Closing || want == Purpose::Fetching) && checkMs_ >= kProgressMs) {
            if (goal > startM_ - kCloseGainM) {   // it got nowhere
                ++gaveUp_;
                noneUntilMs_ = clockMs_ + kGiveUpMs;
                now_ = Purpose::None; heldMs_ = 0;
            } else { checkMs_ = 0; startM_ = goal; }   // it is getting there: the next stretch is checked afresh
        }
        return now_;
    }
    Purpose now() const { return now_; }
    uint32_t allow() const { return AllowedFor(now_); }
    // What the camera is turned to (Brain::SetAim): the weapon it is going for, else the foe.
    int aim() const { return now_ == Purpose::Fetching ? kLoose : kFoePlace; }
    uint32_t gaveUp() const { return gaveUp_; }
private:
    float Rand() { rng_ = rng_ * 1664525u + 1013904223u; return float(rng_ >> 8) / float(1u << 24); }
    const Purposes* p_ = nullptr;
    uint32_t rng_ = 1, gaveUp_ = 0;
    Purpose now_ = Purpose::None;
    float heldMs_ = 0, dwellMs_ = 0, clockMs_ = 0, checkMs_ = 0, noneUntilMs_ = -1, startM_ = 0;
    bool fetchDrawn_ = false, fetch_ = false, downDrawn_ = false;
    Purpose down_ = Purpose::Finishing;
};

}  // namespace hsm::clone
