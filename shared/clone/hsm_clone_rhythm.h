// 5-second Rhythm Brain (rhythm=0..1, hsm_clone_rhythm.h): a slow-timescale layer that reads the last 5 seconds of a fight's
// tempo — stamina drain/recovery for both fighters, attack/sprint activity, pressure trend, and recent damage exchange — worked
// out identically on load for every recorded row and live during play (zero recording format changes; works on all .hsmclone files).
// Two mechanisms, both 100% learned from the player's own recording:
//   1. Macro-tempo matching (Mind::rhythm): squared-error cost on the 6 normalized 5-second features so after a 5 s flurry the
//      clone matches moments where the player had just finished a flurry (not fresh-stamina openers).
//   2. RhythmNet (Mind::sorts[kSortRhythm]): a tiny on-load classifier trained on the player's own transitions (8 inputs -> 4 macro
//      postures: Press, Trade, Reset, Circle) that nudges row selection toward the posture the player chooses in this 5 s state.
// Pure logic. Unit-tested in test_hsm_clone_rhythm.cpp.
#pragma once
#include "hsm_clone.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace hsm::clone {

constexpr int kSortRhythm = 6;              // Mind::sorts slot
constexpr int kRhythmPostures = 4;          // Press, Trade, Reset, Circle
constexpr int kRhythmNetIn = kRhythmFeats + 2;   // 6 macro features + current myStam + current foeM/4
constexpr float kRhythmMs = 5000.f;         // 5-second lookback window
constexpr float kRhythmMinMs = 2000.f;      // need at least 2 s of continuous fight before matching
constexpr float kRhythmGapMs = 1000.f;      // gap longer than this breaks the rolling window
constexpr float kRhythmAheadMs = 1500.f;    // how far ahead in the recording a row's posture is labeled
constexpr float kRhythmWeight = .35f;       // per-feature weight at rhythm=1
constexpr float kRhythmPostureMost = .30f;  // posture mismatch multiplier at rhythm=1 (up to 1.30x)
constexpr uint32_t kRhythmMinTrain = 200;   // minimum labeled rows to enable RhythmNet

enum class RhythmPosture : uint8_t { Press = 0, Trade = 1, Reset = 2, Circle = 3 };

inline const char* RhythmPostureName(RhythmPosture p) {
    static const char* const kNames[kRhythmPostures] = {"press", "trade", "reset", "circle"};
    return size_t(p) < size_t(kRhythmPostures) ? kNames[size_t(p)] : "?";
}

struct RhythmPoint {
    float ms = 0;
    float myStam = 0, foeStam = 0;
    float myHealth = 0, foeHealth = 0;
    float foeM = 0;
    bool myActive = false, foeActive = false;
    bool moveFwd = false, moveBack = false, moveSide = false, sprinting = false;
};

inline RhythmPoint RhythmPointOf(const float* row, float ms) {
    RhythmPoint p;
    p.ms = ms;
    p.myStam = std::clamp(row[15], 0.f, 1.f);
    p.foeStam = std::clamp(row[63], 0.f, 1.f);
    float mh = 0, fh = 0;
    for (int k = 1; k <= kParts; ++k) { mh += row[kMyHealth + k]; fh += row[kFoeHealth + k]; }
    p.myHealth = mh / float(kParts);
    p.foeHealth = fh / float(kParts);
    p.foeM = std::clamp(FoeMetres(row), 0.f, 8.f);
    const float myTipSpd = 4.f * std::sqrt(row[3] * row[3] + row[4] * row[4] + row[5] * row[5]);
    const float foeTipSpd = 4.f * std::sqrt(row[27] * row[27] + row[28] * row[28] + row[29] * row[29]);
    p.moveFwd = row[35] > .5f;
    p.moveBack = row[36] > .5f;
    p.moveSide = row[37] > .5f || row[38] > .5f;
    p.sprinting = row[41] > .5f;
    p.myActive = myTipSpd > 2.5f || p.sprinting;
    p.foeActive = foeTipSpd > 2.5f;
    return p;
}

// Summarizes a rolling window (up to kRhythmMs) into kRhythmFeats normalized values.
inline bool RhythmSummarize(const std::deque<RhythmPoint>& win, std::array<float, kRhythmFeats>& out) {
    if (win.size() < 2 || win.back().ms - win.front().ms < kRhythmMinMs) return false;
    const RhythmPoint& old = win.front();
    const RhythmPoint& now = win.back();
    int myAct = 0, foeAct = 0;
    for (const RhythmPoint& p : win) {
        if (p.myActive) ++myAct;
        if (p.foeActive) ++foeAct;
    }
    const float n = float(win.size());
    out[0] = std::clamp((now.myStam - old.myStam) * 2.f, -1.f, 1.f);
    out[1] = std::clamp((now.foeStam - old.foeStam) * 2.f, -1.f, 1.f);
    out[2] = float(myAct) / n;
    out[3] = float(foeAct) / n;
    out[4] = std::clamp((old.foeM - now.foeM) / 2.5f, -1.f, 1.f);
    out[5] = std::clamp(((old.foeHealth - now.foeHealth) - (old.myHealth - now.myHealth)) * 4.f, -1.f, 1.f);
    return true;
}

// Live 5-second rolling tracker fed during play.
class RhythmLive {
public:
    void Clear() { win_.clear(); known_ = false; now_.fill(0.f); }
    void Push(const RhythmPoint& p) {
        if (!win_.empty() && (p.ms < win_.back().ms || p.ms - win_.back().ms > kRhythmGapMs)) win_.clear();
        win_.push_back(p);
        while (win_.size() > 2 && p.ms - win_[1].ms > kRhythmMs) win_.pop_front();
        known_ = RhythmSummarize(win_, now_);
    }
    bool known() const { return known_; }
    const float* now() const { return now_.data(); }
private:
    std::deque<RhythmPoint> win_;
    std::array<float, kRhythmFeats> now_{};
    bool known_ = false;
};

// Precomputed 5-second rhythm state + macro posture + tiny on-load RhythmNet for a recording.
struct RhythmModel {
    std::vector<float> rows;         // rows * kRhythmFeats
    std::vector<uint8_t> known;      // 1 when the row has >= kRhythmMinMs of continuous history
    std::vector<uint8_t> posture;    // RhythmPosture for each row (labeled from the next kRhythmAheadMs)
    std::array<float, kRhythmPostures * (kRhythmNetIn + 1)> w{};   // linear softmax weights [c * (in + 1) + j]
    bool netOn = false;
    uint32_t knownCount = 0;

    RhythmModel() = default;
    explicit RhythmModel(const Db& db) {
        const uint32_t n = db.rows();
        if (!n) return;
        rows.assign(size_t(n) * kRhythmFeats, 0.f);
        known.assign(n, 0);
        posture.assign(n, uint8_t(RhythmPosture::Trade));
        // Walk samples once to get each row's timestamp and stretch breaks.
        std::vector<float> rowMs(n, 0.f);
        std::vector<uint8_t> broke(n, 0);
        float ms = 0;
        for (uint32_t r = 0, s = 0; r < n; ++r) {
            bool cut = false;
            for (; s < db.start(r) && s < db.samples(); ++s) {
                ms += db.sample(s).dtMs;
                if (db.sample(s).end) cut = true;
            }
            rowMs[r] = ms;
            broke[r] = cut ? 1 : 0;
        }
        // Build 5-second rolling summary for every row.
        std::vector<RhythmPoint> pts(n);
        RhythmLive live;
        for (uint32_t r = 0; r < n; ++r) {
            if (broke[r]) live.Clear();
            pts[r] = RhythmPointOf(db.row(r), rowMs[r]);
            live.Push(pts[r]);
            if (live.known()) {
                known[r] = 1;
                ++knownCount;
                std::copy(live.now(), live.now() + kRhythmFeats, &rows[size_t(r) * kRhythmFeats]);
            }
        }
        // Label each row's macro posture from what the player does over the next kRhythmAheadMs.
        for (uint32_t r = 0; r < n; ++r) {
            uint32_t end = r;
            int act = 0, fwd = 0, back = 0, side = 0, cnt = 0;
            for (uint32_t q = r; q < n; ++q) {
                if (q > r && (broke[q] || rowMs[q] - rowMs[r] > kRhythmAheadMs)) break;
                end = q;
                ++cnt;
                if (pts[q].myActive) ++act;
                if (pts[q].moveFwd) ++fwd;
                if (pts[q].moveBack) ++back;
                if (pts[q].moveSide) ++side;
            }
            const float dDist = pts[end].foeM - pts[r].foeM;      // + opened space, - closed in
            const float dStam = pts[end].myStam - pts[r].myStam;  // + recovered stamina
            const float actShare = cnt ? float(act) / float(cnt) : 0.f;
            if ((dDist > .45f || dStam > .08f) && actShare < .25f && fwd <= back)
                posture[r] = uint8_t(RhythmPosture::Reset);
            else if (dDist < -.35f || (actShare >= .40f && fwd >= back))
                posture[r] = uint8_t(RhythmPosture::Press);
            else if (side > fwd && side > back && std::fabs(dDist) <= .55f && actShare < .35f)
                posture[r] = uint8_t(RhythmPosture::Circle);
            else
                posture[r] = uint8_t(RhythmPosture::Trade);
        }
        if (knownCount < kRhythmMinTrain) return;
        // Train tiny softmax classifier (8 inputs + bias -> 4 postures), subsampled to <= 4000 rows for instant load.
        const uint32_t stride = std::max(1u, (knownCount + 3999u) / 4000u);
        std::vector<uint32_t> train;
        train.reserve(std::min(knownCount, 4096u));
        uint32_t seen = 0;
        for (uint32_t r = 0; r < n; ++r)
            if (known[r] && db.LeftOut(r) == Out::Played && (seen++ % stride == 0)) train.push_back(r);
        if (train.size() < kRhythmMinTrain) return;
        w.fill(0.f);
        constexpr int kEpochs = 6;
        constexpr float kLr = .04f, kDecay = 1e-4f;
        for (int ep = 0; ep < kEpochs; ++ep) {
            const float lr = kLr / (1.f + .25f * float(ep));
            for (uint32_t r : train) {
                float x[kRhythmNetIn + 1];
                for (int k = 0; k < kRhythmFeats; ++k) x[k] = rows[size_t(r) * kRhythmFeats + size_t(k)];
                x[kRhythmFeats] = pts[r].myStam;
                x[kRhythmFeats + 1] = std::clamp(pts[r].foeM / 4.f, 0.f, 1.f);
                x[kRhythmNetIn] = 1.f;
                float p[kRhythmPostures];
                Predict(x, p);
                const int y = posture[r];
                for (int c = 0; c < kRhythmPostures; ++c) {
                    const float g = p[c] - (c == y ? 1.f : 0.f);
                    float* wc = &w[size_t(c * (kRhythmNetIn + 1))];
                    for (int j = 0; j <= kRhythmNetIn; ++j) wc[j] -= lr * (g * x[j] + kDecay * wc[j]);
                }
            }
        }
        netOn = true;
    }

    bool on() const { return knownCount > 0; }
    const float* rowData() const { return rows.data(); }
    const uint8_t* knownRows() const { return known.data(); }
    const uint8_t* postureOf() const { return posture.data(); }

    void Predict(const float* x, float* outProb) const {
        float m = -1e30f;
        for (int c = 0; c < kRhythmPostures; ++c) {
            float z = 0;
            const float* wc = &w[size_t(c * (kRhythmNetIn + 1))];
            for (int j = 0; j <= kRhythmNetIn; ++j) z += wc[j] * x[j];
            outProb[c] = z;
            if (z > m) m = z;
        }
        float s = 0;
        for (int c = 0; c < kRhythmPostures; ++c) { outProb[c] = std::exp(outProb[c] - m); s += outProb[c]; }
        for (int c = 0; c < kRhythmPostures; ++c) outProb[c] = s > 0 ? outProb[c] / s : .25f;
    }

    // Cost multipliers (>= 1.0f) for Mind::sorts[kSortRhythm], given live 5 s rhythm features + current stamina & distance.
    RhythmPosture Table(const float* rhythmNow, float myStam, float foeM, float strength, float* outMult) const {
        for (int c = 0; c < kRhythmPostures; ++c) outMult[c] = 1.f;
        if (!netOn || !(strength > 0)) return RhythmPosture::Trade;
        float x[kRhythmNetIn + 1];
        for (int k = 0; k < kRhythmFeats; ++k) x[k] = rhythmNow[k];
        x[kRhythmFeats] = std::clamp(myStam, 0.f, 1.f);
        x[kRhythmFeats + 1] = std::clamp(foeM / 4.f, 0.f, 1.f);
        x[kRhythmNetIn] = 1.f;
        float p[kRhythmPostures];
        Predict(x, p);
        int best = 0;
        for (int c = 1; c < kRhythmPostures; ++c) if (p[c] > p[best]) best = c;
        const float pMax = std::max(p[best], 1e-3f);
        const float s = kRhythmPostureMost * std::clamp(strength, 0.f, 1.f);
        for (int c = 0; c < kRhythmPostures; ++c) outMult[c] = 1.f + s * (1.f - p[c] / pMax);
        return RhythmPosture(best);
    }
};

}  // namespace hsm::clone
