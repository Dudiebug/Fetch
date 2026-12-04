// anticipation (0.7.4): a foe's blade reaches a fighter in about 200 ms, a person reacts in about 240, so a fighter reads what
// the foe has been doing, not only where it is. A row of the recording is one moment; two rows with the foe's weapon held wide
// look the same whether it is winding up or has just missed. FoeHist gives each row the foe's last moments as four values:
//   closing    how much nearer the foe came in the last kClosingMs (metres; negative: it backed off), within +-kClosingMost
//   swung      1 when its weapon tip went faster than kSwungFast m/s between kSwungFromMs and kHistMs ago and is now slower than
//              kSwungSlow (it has just swung: an opening), else 0
//   tip x, y   how its weapon tip moved in the last kTipMs, in the fighter's view now (the camera's turn taken out), metres
// worked out the same way from the rows of any recording at load (nothing is added to the file) and from the clone's own
// frames during play (FoeHistLive), from points interpolated at fixed times back, so a 30 Hz recording and a 60 Hz game agree.
// With it on, a row whose four differ from the clone's costs anticipation x kAnticipWeight x their squared difference more. A
// row, or a clone, without kHistMs of play behind it (the start of a fight, a gap over kHistGapMs) adds nothing.
// Pure logic. Unit-tested in test_hsm_clone_anticip.cpp.
#pragma once
#include "hsm_clone.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace hsm::clone {

constexpr float kHistMs = 400.f;        // how far back it reads
constexpr float kClosingMs = 300.f, kClosingMost = 1.5f;
constexpr float kTipMs = 150.f;
constexpr float kSwungFromMs = 120.f, kSwungStepMs = 40.f, kSwungFast = 3.5f, kSwungSlow = 2.f;
constexpr float kHistGapMs = 150.f;     // points further apart than this: the history is broken there
constexpr float kAnticipWeight = .5f;   // each value's weight at anticipation 1

// One moment of the foe as the fighter saw it: when (ms, any clock), the fighter's camera yaw (degrees), how far the foe was,
// and where its weapon tip was (in the fighter's view) and how fast it went.
struct FoePoint { float ms = 0, yaw = 0, metres = 0, tipX = 0, tipY = 0, tipSpeed = 0; };

// From a row of Features: the foe's distance (FoeMetres), its tip's place (24, 25) and speed (27..29 are m/s / 4).
inline FoePoint FoePointOf(const float* row, float ms, float yawDeg) {
    return {ms, yawDeg, FoeMetres(row), row[24], row[25], 4.f * std::sqrt(row[27] * row[27] + row[28] * row[28] + row[29] * row[29])};
}
// From the two fighters' poses, as Features would put them (the foe's distance as FoeMetres reads it back, to 11 m).
inline FoePoint FoePointOf(const sync::PoseFrame& me, const sync::PoseFrame& foe, float ms, float yawDeg) {
    const double r = double(yawDeg) * 3.14159265358979323846 / 180.0, c = std::cos(r), s = std::sin(r);
    const sync::V3 o = me.bones[kPelvis].pos, fp = foe.bones[kPelvis].pos;
    const double fx = ((fp.x - o.x) * c + (fp.y - o.y) * s) / 100, fy = (-(fp.x - o.x) * s + (fp.y - o.y) * c) / 100;
    const detail::Tip t = detail::TipOf(foe);
    FoePoint p;
    p.ms = ms; p.yaw = yawDeg;
    p.metres = float(std::min(std::hypot(fx, fy), 11.0));
    p.tipX = float(((t.at.x - o.x) * c + (t.at.y - o.y) * s) / 100);
    p.tipY = float((-(t.at.x - o.x) * s + (t.at.y - o.y) * c) / 100);
    p.tipSpeed = float(std::sqrt(double(t.vel.x) * t.vel.x + double(t.vel.y) * t.vel.y + double(t.vel.z) * t.vel.z) / 100);
    return p;
}

// The four values from points oldest first, the last now. false: they do not reach kHistMs back unbroken.
inline bool FoeHist(const FoePoint* p, size_t n, float* out) {
    if (n < 2) return false;
    const FoePoint& now = p[n - 1];
    const float from = now.ms - kHistMs;
    if (p[0].ms > from) return false;
    size_t first = n - 1;
    while (first > 0 && p[first].ms > from) --first;
    for (size_t i = first; i + 1 < n; ++i) if (!(p[i + 1].ms - p[i].ms <= kHistGapMs)) return false;
    auto at = [&](float t) {
        size_t i = first;
        while (i + 2 < n && p[i + 1].ms <= t) ++i;
        const FoePoint& a = p[i]; const FoePoint& b = p[i + 1];
        const float u = b.ms > a.ms ? std::clamp((t - a.ms) / (b.ms - a.ms), 0.f, 1.f) : 1.f;
        FoePoint q;
        q.ms = t;
        q.yaw = a.yaw + detail::Wrap(b.yaw - a.yaw) * u;
        q.metres = a.metres + (b.metres - a.metres) * u;
        q.tipX = a.tipX + (b.tipX - a.tipX) * u; q.tipY = a.tipY + (b.tipY - a.tipY) * u;
        q.tipSpeed = a.tipSpeed + (b.tipSpeed - a.tipSpeed) * u;
        return q;
    };
    out[0] = std::clamp(at(now.ms - kClosingMs).metres - now.metres, -kClosingMost, kClosingMost);
    float fastest = 0;
    for (float back = kSwungFromMs; back <= kHistMs + 1e-3f; back += kSwungStepMs) fastest = std::max(fastest, at(now.ms - back).tipSpeed);
    out[1] = fastest > kSwungFast && now.tipSpeed < kSwungSlow ? 1.f : 0.f;
    // Where the tip was kTipMs ago, turned into the view now: the camera's own turn is not the tip moving.
    const FoePoint was = at(now.ms - kTipMs);
    const double d = double(detail::Wrap(now.yaw - was.yaw)) * 3.14159265358979323846 / 180.0, c = std::cos(d), s = std::sin(d);
    out[2] = now.tipX - float(was.tipX * c + was.tipY * s);
    out[3] = now.tipY - float(-was.tipX * s + was.tipY * c);
    for (int k = 0; k < kFoeHist; ++k) if (!std::isfinite(out[k])) return false;
    return true;
}

// Every row's four, worked out at load from the rows before it in the same stretch of play (Sample::end ends one).
class FoeHistRows {
public:
    FoeHistRows() = default;
    template <class DbT> explicit FoeHistRows(const DbT& db) {
        const uint32_t n = db.rows();
        if (!n) return;
        hist_.assign(size_t(n) * kFoeHist, 0.f);
        known_.assign(n, 0);
        std::deque<FoePoint> back;
        double ms = 0, yaw = 0;
        uint32_t s = 0;
        std::vector<FoePoint> buf;
        for (uint32_t r = 0; r < n; ++r) {
            bool broke = r == 0;
            for (const uint32_t to = db.start(r); s < to && s < db.samples(); ++s) {
                const Sample& x = db.sample(s);
                ms += x.dtMs; yaw += x.dyaw;
                if (x.end) broke = true;
            }
            if (broke) back.clear();
            const FoePoint p = FoePointOf(db.row(r), float(ms), float(yaw));
            back.push_back(p);
            while (back.size() > 2 && back[1].ms <= p.ms - kHistMs) back.pop_front();
            buf.assign(back.begin(), back.end());
            if (FoeHist(buf.data(), buf.size(), &hist_[size_t(r) * kFoeHist])) { known_[r] = 1; ++count_; }
            else std::fill_n(&hist_[size_t(r) * kFoeHist], kFoeHist, 0.f);
        }
        if (!count_) { hist_.clear(); known_.clear(); }
    }
    bool on() const { return count_ > 0; }
    uint32_t known() const { return count_; }
    const float* rows() const { return hist_.empty() ? nullptr : hist_.data(); }
    const uint8_t* knownRows() const { return known_.empty() ? nullptr : known_.data(); }
    const float* at(uint32_t r) const { return &hist_[size_t(r) * kFoeHist]; }
private:
    std::vector<float> hist_;
    std::vector<uint8_t> known_;
    uint32_t count_ = 0;
};

// The clone's own: its foe as it saw it, frame by frame (Push), and the four now.
class FoeHistLive {
public:
    void Clear() { back_.clear(); known_ = false; }
    void Push(const FoePoint& p) {
        if (!back_.empty() && p.ms < back_.back().ms) back_.clear();   // a clock gone back: a new life
        if (!back_.empty() && p.ms == back_.back().ms) back_.back() = p;
        else back_.push_back(p);
        while (back_.size() > 2 && back_[1].ms <= p.ms - kHistMs) back_.pop_front();
        buf_.assign(back_.begin(), back_.end());
        known_ = FoeHist(buf_.data(), buf_.size(), now_.data());
    }
    bool known() const { return known_; }
    const float* now() const { return now_.data(); }
private:
    std::deque<FoePoint> back_;
    std::vector<FoePoint> buf_;
    std::array<float, kFoeHist> now_{};
    bool known_ = false;
};

}  // namespace hsm::clone
