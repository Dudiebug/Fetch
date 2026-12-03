// What the replay clone takes in past the rows' distance (0.7.1, docs/CLONE.md):
//   combat_looks  the game's own flags and contacts say the clone is grabbed, a hand of its stuck, or blades met: it looks again at
//                 once (Brain::Jolt), and a whole swing it holds (clone_intent) is let go. On unless set to 0.
//   recall_lives  a move the clone was hurt playing costs more in its later lives too: up to kLifeRecallMost more, halved with each
//                 new life. Recall (hsm_clone.h) forgets within a life; this is across them. Off unless set to 1.
//   hands_vel     the hands of a split see the fighter's own movement at half of it times the value (0 to 1); off by default.
//   std_weights   within each group of features that share a weight, each is weighed by how little it varies over the file, the
//                 group's total kept: a feature that hardly moves is not drowned by one that swings wide. Off by default.
//   situ_weights  in a fight in reach, with the foe down and when hurt, the features that matter there count more (SituWeights).
//                 Off by default.
// Pure logic. Unit-tested in test_hsm_clone_aware.cpp.
#pragma once
#include "hsm_clone.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

namespace hsm::clone {

// combat_looks: whether an event of the clone's own fight (the clone is kMe) is one it looks again on.
inline bool JoltsOn(const FightEvent& e) {
    if (e.who != kMe) return false;
    const Ev k = Ev(e.kind);
    return k == Ev::GrabbedOn || k == Ev::StuckOn || k == Ev::Clash;
}

// recall_lives: a per-row multiplier, 1 + kLifeRecallMost x the weight of the nearest move it was hurt playing (rows within
// kSameRows of it are the same move), on top of a base multiplier (Notes::mult, or 1).
constexpr float kLifeRecallMost = .25f, kLifeRecallGone = .05f;
class LifeRecall {
public:
    void Bind(uint32_t rows, const std::vector<float>& base) {
        base_ = base.size() == rows ? base : std::vector<float>(rows, 1.f);
        mult_ = base_; hurt_.clear();
    }
    bool bound() const { return !mult_.empty(); }
    const float* data() const { return mult_.data(); }
    // A new life: what the last ones taught counts half.
    void NewLife() {
        std::vector<uint32_t> gone;
        for (auto& [row, w] : hurt_) { w *= .5f; if (w < kLifeRecallGone) gone.push_back(row); }
        for (uint32_t r : gone) hurt_.erase(r);
        for (uint32_t r = 0; r < mult_.size(); ++r) if (mult_[r] != base_[r]) Redo(r);
        for (const auto& [row, w] : hurt_) Around(row);
    }
    // The move playing at this row lost health.
    void Hurt(uint32_t row) {
        if (row >= mult_.size()) return;
        hurt_[row] = 1.f;
        ++hurts_;
        Around(row);
    }
    float Extra(uint32_t row) const { return row < mult_.size() ? mult_[row] / base_[row] : 1.f; }
    size_t moves() const { return hurt_.size(); }
    uint32_t hurts() const { return hurts_; }
private:
    void Around(uint32_t row) {
        const uint32_t from = row > kSameRows ? row - kSameRows : 0, to = std::min<uint32_t>(uint32_t(mult_.size()) - 1, row + kSameRows);
        for (uint32_t r = from; r <= to; ++r) Redo(r);
    }
    void Redo(uint32_t r) {
        float w = 0;
        const auto lo = hurt_.lower_bound(r > kSameRows ? r - kSameRows : 0);
        for (auto it = lo; it != hurt_.end() && it->first <= r + kSameRows; ++it) w = std::max(w, it->second);
        mult_[r] = base_[r] * (1.f + kLifeRecallMost * w);
    }
    std::vector<float> base_, mult_;
    std::map<uint32_t, float> hurt_;
    uint32_t hurts_ = 0;
};

// std_weights: each weighted feature of a group sharing one weight gets that weight times its own 1 / variance over the mean
// 1 / variance of its group, so the group's total stays (a variance is taken no smaller than kStdFloor).
constexpr float kStdFloor = 1e-4f;
inline std::array<float, kFeatures> StdWeights(const Db& db, const float* base) {
    std::array<float, kFeatures> w{};
    std::copy(base, base + kFeatures, w.begin());
    if (!db.rows()) return w;
    std::array<double, kFeatures> mu{}, var{};
    uint32_t n = 0;
    const uint32_t step = std::max(1u, db.rows() / 50000);
    for (uint32_t r = 0; r < db.rows(); r += step, ++n) {
        const float* f = db.row(r);
        for (int k = 0; k < kFeatures; ++k) if (base[k] > 0) { mu[size_t(k)] += f[k]; var[size_t(k)] += double(f[k]) * f[k]; }
    }
    std::map<float, std::vector<int>> groups;
    for (int k = 0; k < kFeatures; ++k) {
        if (!(base[k] > 0)) continue;
        mu[size_t(k)] /= n;
        var[size_t(k)] = std::max(var[size_t(k)] / n - mu[size_t(k)] * mu[size_t(k)], double(kStdFloor));
        groups[base[k]].push_back(k);
    }
    for (const auto& [g, ks] : groups) {
        double inv = 0;
        for (int k : ks) inv += 1 / var[size_t(k)];
        inv /= double(ks.size());
        for (int k : ks) w[size_t(k)] = float(g * (1 / var[size_t(k)]) / inv);
    }
    return w;
}

// situ_weights: the situation the clone is in now, and the features each adds weight to.
enum class Situ : uint8_t { None, Melee, FoeDown, Hurt };
constexpr int kSitus = 4;
inline Situ SituOf(const float* q) {
    if (FoeDown(q)) return Situ::FoeDown;
    float least = 1;
    for (int k = 1; k <= kParts; ++k) least = std::min(least, q[kMyHealth + k]);
    if (least < .5f) return Situ::Hurt;
    if (!MeDown(q) && FoeMetres(q) < 3 && (q[13] > .5f || q[14] > .5f)) return Situ::Melee;
    return Situ::None;
}
// Melee: the foe's reach (44, 45), its own grip (46 to 48), the foe's facing (78). The foe down: its head (19 to 21), its facing.
// Hurt: its own wounds (80 to 86). Each at the weight the lab found best on half of the val recordings; on the other half it did
// no better than without (docs/CLONE.md, "Weights, measured"), so it is off unless asked for.
constexpr float kSituMelee = .5f, kSituDown = 1.f, kSituHurt = 1.f;
struct SituFeatures { int k[7]; int n; float w; };
inline const SituFeatures& SituWeights(Situ s) {
    static const SituFeatures none{{}, 0, 0}, melee{{44, 45, 46, 47, 48, 78}, 6, kSituMelee}, down{{19, 20, 21, 78}, 4, kSituDown},
        hurt{{80, 81, 82, 83, 84, 85, 86}, 7, kSituHurt};
    return s == Situ::Melee ? melee : s == Situ::FoeDown ? down : s == Situ::Hurt ? hurt : none;
}
inline void AddSitu(float* w, Situ s) {
    const SituFeatures& f = SituWeights(s);
    for (int i = 0; i < f.n; ++i) w[f.k[i]] += f.w;
}

}  // namespace hsm::clone
