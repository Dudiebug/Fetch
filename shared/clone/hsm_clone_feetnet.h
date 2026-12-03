// feet_net (docs/CLONE.md, "A net for the feet"): a small net, trained on the recording as the clone loads, says from what the
// fighter sees which way the player's feet would go in the next 300 ms. It plays nothing itself: replay stays first, and the net
// only makes moments of the footwork it thinks unlikely cost a little more, so the feet's pick (the feet brain of a split, or
// the one brain) leans to the footwork the net expects. Pure logic, no threads: client/Fetch trains it on its worker thread as
// the clone loads, training/lab on the training part only. Deterministic: the same recording gives the same net every load.
// Unit-tested in test_hsm_clone_feetnet.cpp.
#pragma once
#include "hsm_clone.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr int kSortFeet = 1;              // its Mind::sorts slot
constexpr int kFootWays = 9;              // stand, and the eight ways: forward or back or neither, times left or right or neither
constexpr float kFootMs = 300.f;          // how far ahead a row's footwork is read
constexpr float kFootKey = .3f;           // a key held this share of that time (or more, less the opposite key's) counts
constexpr int kFeetHidden = 32;
constexpr uint32_t kFeetMinRows = 2000;   // fewer moments the clone plays than this: no net (about 100 s of fighting)
constexpr uint32_t kFeetMaxRows = 120000; // trained on at most this many, spread evenly over the recording
constexpr int kFeetEpochs = 6;            // passes over the rows, or more to make kFeetMinSteps
constexpr int kFeetMinSteps = 800;        // steps at the least, for a short recording
constexpr float kFeetNetMost = .3f;       // feet_net 1: a moment of the footwork the net thinks least likely costs this much more
// What the net sees: the fighter's own movement, where the foe is, how it moves, which way it faces and how long its weapon is,
// the weapon's speed, the mouse of late and the guards. Not the keys and run the fighter holds now: with them it learned to say
// "the same again" (on the val recordings it got 6 to 19% of the changes of footwork right and kept the old keys in 68 to 90% of
// them), which only held the feet where they were. From 0.7.1.
constexpr std::array<int, 23> kFeetInputs = {9, 10, 11, 17, 18, 19, 20, 21, 22, 23, 31, 76, 77, 78, 44, 45, 3, 4, 5, 33, 34, 39, 40};
constexpr int kFeetIn = int(kFeetInputs.size());

inline const char* FootWayName(int w) {
    static const char* const n[kFootWays] = {"stand", "forward", "back", "left", "right", "forward left", "forward right", "back left", "back right"};
    return w >= 0 && w < kFootWays ? n[w] : "?";
}
// Which way the feet went in the kFootMs from a sample (W S A D held, as shares of the time), inside its stretch of play.
inline uint8_t FootWayAt(const Db& db, uint32_t from) {
    float ms = 0, k[4] = {};
    for (uint32_t i = from; i < db.samples() && ms < kFootMs; ++i) {
        const Sample& s = db.sample(i);
        for (int b = 0; b < 4; ++b) if (s.buttons >> (kKeyBit + b) & 1u) k[b] += s.dtMs;
        ms += s.dtMs;
        if (s.end) break;
    }
    if (!(ms > 0)) return 0;
    const float fwd = (k[0] - k[1]) / ms, right = (k[3] - k[2]) / ms;
    const int f = fwd >= kFootKey ? 1 : fwd <= -kFootKey ? 2 : 0, r = right >= kFootKey ? 2 : right <= -kFootKey ? 1 : 0;
    static const uint8_t way[3][3] = {{0, 3, 4}, {1, 5, 6}, {2, 7, 8}};
    return way[f][r];
}

class FeetNet {
public:
    std::vector<uint8_t> way;   // each row's footwork (FootWayAt its clip)
    FeetNet() = default;
    // Trains on the rows the clone plays. Too few: not trained (on() is false), and the rows' ways are still known.
    FeetNet(const Db& db, float strength) : strength_(std::clamp(strength, 0.f, 1.f)) {
        const auto t0 = std::chrono::steady_clock::now();
        const uint32_t n = db.rows();
        way.resize(n);
        std::vector<uint32_t> use;
        for (uint32_t r = 0; r < n; ++r) {
            way[r] = FootWayAt(db, db.start(r));
            if (db.LeftOut(r) == Out::Played) use.push_back(r);
        }
        played_ = uint32_t(use.size());
        if (use.size() < kFeetMinRows || !(strength_ > 0)) return;
        if (use.size() > kFeetMaxRows) {   // evenly spread: the same rows every time
            std::vector<uint32_t> few(kFeetMaxRows);
            for (uint32_t i = 0; i < kFeetMaxRows; ++i) few[i] = use[size_t(uint64_t(i) * use.size() / kFeetMaxRows)];
            use.swap(few);
        }
        // Each input put to mean 0 and spread 1 over the rows trained on.
        std::array<double, kFeetIn> sum{}, sq{};
        for (uint32_t r : use) for (int k = 0; k < kFeetIn; ++k) { const double v = db.row(r)[kFeetInputs[size_t(k)]]; sum[size_t(k)] += v; sq[size_t(k)] += v * v; }
        for (int k = 0; k < kFeetIn; ++k) {
            const double m = sum[size_t(k)] / use.size(), var = sq[size_t(k)] / use.size() - m * m;
            mean_[size_t(k)] = float(m); inv_[size_t(k)] = var > 1e-8 ? float(1 / std::sqrt(var)) : 0.f;
        }
        for (uint32_t r : use) ++count_[way[r]];
        Train(db, use);
        trained_ = true;
        ms_ = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }
    bool on() const { return trained_; }
    float ms() const { return ms_; }               // how long training took
    float accuracy() const { return accuracy_; }   // of the rows trained on, the share whose way it put first
    uint32_t played() const { return played_; }
    // Each way's odds, from what the fighter sees.
    std::array<float, kFootWays> Odds(const float* seen) const {
        std::array<float, kFeetIn> x;
        for (int k = 0; k < kFeetIn; ++k) x[size_t(k)] = Clean((seen[kFeetInputs[size_t(k)]] - mean_[size_t(k)]) * inv_[size_t(k)]);
        std::array<float, kFeetHidden> h;
        std::array<float, kFootWays> y;
        Forward(x.data(), h.data(), y.data());
        return y;
    }
    // What a moment of each way costs, times, now: 1 for the likeliest, up to 1 + strength * kFeetNetMost for one the net gives
    // no chance.
    void Table(const float* seen, float* out) const {
        const auto p = Odds(seen);
        float most = 0;
        for (float v : p) most = std::max(most, v);
        for (int w = 0; w < kFootWays; ++w) out[w] = most > 0 ? 1.f + strength_ * kFeetNetMost * (1.f - p[size_t(w)] / most) : 1.f;
    }
    std::string Line() const {
        char b[200];
        if (!trained_) {
            std::snprintf(b, sizeof b, "feet net: not trained (%u moments the clone plays; it wants %u); the feet pick as without it", played_, kFeetMinRows);
            return b;
        }
        uint32_t all = 0;
        int top = 0;
        for (int w = 0; w < kFootWays; ++w) { all += count_[size_t(w)]; if (count_[size_t(w)] > count_[size_t(top)]) top = w; }
        std::snprintf(b, sizeof b, "feet net: trained in %.0f ms on %u moments; it puts the player's way first %.0f%% of the time (always \"%s\" would be %.0f%%)",
                      double(ms_), all, double(accuracy_) * 100, FootWayName(top), all ? 100.0 * count_[size_t(top)] / all : 0.0);
        return b;
    }
private:
    static float Clean(float v) { return std::isfinite(v) ? std::clamp(v, -8.f, 8.f) : 0.f; }
    void Forward(const float* x, float* h, float* y) const {
        for (int j = 0; j < kFeetHidden; ++j) {
            float a = b1_[size_t(j)];
            for (int k = 0; k < kFeetIn; ++k) a += w1_[size_t(j * kFeetIn + k)] * x[k];
            h[j] = a > 0 ? a : 0;
        }
        float most = -1e30f;
        for (int o = 0; o < kFootWays; ++o) {
            float a = b2_[size_t(o)];
            for (int j = 0; j < kFeetHidden; ++j) a += w2_[size_t(o * kFeetHidden + j)] * h[j];
            y[o] = a; most = std::max(most, a);
        }
        float s = 0;
        for (int o = 0; o < kFootWays; ++o) { y[o] = std::exp(y[o] - most); s += y[o]; }
        for (int o = 0; o < kFootWays; ++o) y[o] /= s;
    }
    // Softmax cross-entropy, Adam, minibatches in an order of its own seed.
    void Train(const Db& db, std::vector<uint32_t> use) {
        uint32_t seed = 0x2545F491u;
        auto next = [&] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; };
        auto uni = [&] { return float(next() >> 8) / 16777216.f * 2 - 1; };
        const float s1 = std::sqrt(6.f / (kFeetIn + kFeetHidden)), s2 = std::sqrt(6.f / (kFeetHidden + kFootWays));
        for (float& w : w1_) w = uni() * s1;
        for (float& w : w2_) w = uni() * s2;
        constexpr size_t P = size_t(kFeetHidden) * kFeetIn + kFeetHidden + size_t(kFootWays) * kFeetHidden + kFootWays;
        std::vector<float> g(P), m1(P, 0.f), m2(P, 0.f);
        auto param = [&](size_t i) -> float& {
            if (i < w1_.size()) return w1_[i];
            i -= w1_.size();
            if (i < b1_.size()) return b1_[i];
            i -= b1_.size();
            if (i < w2_.size()) return w2_[i];
            return b2_[i - w2_.size()];
        };
        constexpr size_t kBatch = 256;
        constexpr float lr = 3e-3f, c1 = .9f, c2 = .999f;
        int t = 0;
        std::array<float, kFeetIn> x;
        std::array<float, kFeetHidden> h, dh;
        std::array<float, kFootWays> y;
        uint32_t right = 0, seen = 0;
        const size_t perEpoch = (use.size() + kBatch - 1) / kBatch;
        const int epochs = std::max<int>(kFeetEpochs, int((kFeetMinSteps + perEpoch - 1) / perEpoch));
        for (int epoch = 0; epoch < epochs; ++epoch) {
            for (size_t i = use.size(); i > 1; --i) std::swap(use[i - 1], use[next() % i]);
            const bool last = epoch + 1 == epochs;
            for (size_t b0 = 0; b0 < use.size(); b0 += kBatch) {
                std::fill(g.begin(), g.end(), 0.f);
                const size_t b1 = std::min(use.size(), b0 + kBatch);
                for (size_t q = b0; q < b1; ++q) {
                    const float* f = db.row(use[q]);
                    for (int k = 0; k < kFeetIn; ++k) x[size_t(k)] = Clean((f[kFeetInputs[size_t(k)]] - mean_[size_t(k)]) * inv_[size_t(k)]);
                    Forward(x.data(), h.data(), y.data());
                    const int target = way[use[q]];
                    if (last) { ++seen; if (std::max_element(y.begin(), y.end()) - y.begin() == target) ++right; }
                    // the output layer
                    float* gw2 = &g[w1_.size() + b1_.size()];
                    float* gb2 = gw2 + w2_.size();
                    dh.fill(0.f);
                    for (int o = 0; o < kFootWays; ++o) {
                        const float d = y[size_t(o)] - (o == target ? 1.f : 0.f);
                        gb2[o] += d;
                        for (int j = 0; j < kFeetHidden; ++j) { gw2[o * kFeetHidden + j] += d * h[size_t(j)]; dh[size_t(j)] += d * w2_[size_t(o * kFeetHidden + j)]; }
                    }
                    float* gb1 = &g[w1_.size()];
                    for (int j = 0; j < kFeetHidden; ++j) {
                        if (!(h[size_t(j)] > 0)) continue;
                        gb1[j] += dh[size_t(j)];
                        for (int k = 0; k < kFeetIn; ++k) g[size_t(j * kFeetIn + k)] += dh[size_t(j)] * x[size_t(k)];
                    }
                }
                ++t;
                const float scale = 1.f / float(b1 - b0), k1 = 1.f - std::pow(c1, float(t)), k2 = 1.f - std::pow(c2, float(t));
                for (size_t i = 0; i < P; ++i) {
                    const float gi = g[i] * scale;
                    m1[i] = c1 * m1[i] + (1 - c1) * gi; m2[i] = c2 * m2[i] + (1 - c2) * gi * gi;
                    param(i) -= lr * (m1[i] / k1) / (std::sqrt(m2[i] / k2) + 1e-7f);
                }
            }
        }
        accuracy_ = seen ? float(right) / float(seen) : 0.f;
    }
    float strength_ = 0, ms_ = 0, accuracy_ = 0;
    bool trained_ = false;
    uint32_t played_ = 0;
    std::array<uint32_t, kFootWays> count_{};
    std::array<float, kFeetIn> mean_{}, inv_{};
    std::array<float, size_t(kFeetHidden) * kFeetIn> w1_{};
    std::array<float, kFeetHidden> b1_{};
    std::array<float, size_t(kFootWays) * kFeetHidden> w2_{};
    std::array<float, kFootWays> b2_{};
};

}  // namespace hsm::clone
