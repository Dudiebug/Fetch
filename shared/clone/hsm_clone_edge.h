// arena_edge (docs/CLONE.md, "The arena's edge"): a recording keeps where its fighters were, not where the walls, fences and
// drops of the level were, so a clone plays its player's footwork as if the floor went on for ever, and backs into a wall the
// player would have turned from. With arena_edge on, the client looks round the clone twice a second (eight ways from where
// its camera faces, Clearance) and a moment whose footwork steps towards something near costs more (EdgeTable), so the feet
// pick footwork that goes the open way. Replay stays first: it plays nothing of its own, and with nothing near it changes
// nothing. Pure logic: the client does the looking (traces in the game). Unit-tested in test_hsm_clone_edge.cpp.
#pragma once
#include "hsm_clone.h"
#include "hsm_clone_feetnet.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr int kSortEdge = 2;              // its Mind::sorts slot
constexpr int kEdgeDirs = 8;              // ahead, ahead right, right, back right, back, back left, left, ahead left
constexpr float kEdgeLookM = 3.f;         // how far each way it looks
constexpr float kEdgeNearM = 1.5f;        // something nearer than this that way: a step that way costs more, the nearer the more
constexpr float kEdgeMost = 1.f;          // arena_edge 1: a step straight into it costs this much more (twice as much)
constexpr float kEdgeDropUu = 100.f;      // the floor this much lower than under the clone (or none) is a drop
constexpr uint32_t kEdgeEveryMs = 500;    // how often it looks round

// What a way is: 0 ahead, then on to the right by 45 degrees each.
inline const char* EdgeDirName(int d) {
    static const char* const n[kEdgeDirs] = {"ahead", "ahead right", "right", "back right", "back", "back left", "left", "ahead left"};
    return d >= 0 && d < kEdgeDirs ? n[d] : "?";
}
// The way a footwork (FootWayName) takes the fighter, as one of the eight; -1 for stand.
inline int FootWayDir(int way) {
    static const int d[kFootWays] = {-1, 0, 4, 6, 2, 7, 1, 5, 3};
    return way >= 0 && way < kFootWays ? d[way] : -1;
}
// Each row's footwork (FootWayAt its clip).
inline std::vector<uint8_t> FootWays(const Db& db) {
    std::vector<uint8_t> w(db.rows());
    for (uint32_t r = 0; r < db.rows(); ++r) w[r] = FootWayAt(db, db.start(r));
    return w;
}

// How far it is open each way, in metres (kEdgeLookM: as far as it looks, or further), and what closes it.
struct Clearance {
    std::array<float, kEdgeDirs> m{};
    std::array<bool, kEdgeDirs> drop{};   // a drop, not a wall
    bool known = false;
    Clearance() { m.fill(kEdgeLookM); }
    void Set(int d, float metres, bool isDrop) {
        if (d < 0 || d >= kEdgeDirs) return;
        const float v = std::isfinite(metres) ? std::clamp(metres, 0.f, kEdgeLookM) : kEdgeLookM;
        if (v < m[size_t(d)]) { m[size_t(d)] = v; drop[size_t(d)] = isDrop; }
        known = true;
    }
    int Nearest() const {
        int n = 0;
        for (int d = 1; d < kEdgeDirs; ++d) if (m[size_t(d)] < m[size_t(n)]) n = d;
        return n;
    }
};
// The way to look, in degrees of yaw (the game's: + to the right), for a way d with the camera at yaw.
inline float EdgeYawDeg(float yaw, int d) { return std::remainder(yaw + 45.f * float(d), 360.f); }

// What a moment of each footwork (FootWayName) costs, times, now: 1 for stand and for a way open past kEdgeNearM, up to
// 1 + strength * kEdgeMost for a way closed right at the clone. A diagonal step goes partly each side, so it also counts
// half of how near the ways either side of it are.
inline void EdgeTable(const Clearance& c, float strength, float* out) {
    const float s = std::clamp(std::isfinite(strength) ? strength : 0.f, 0.f, 1.f);
    auto shut = [&](int d) { return std::clamp((kEdgeNearM - c.m[size_t((d + kEdgeDirs) % kEdgeDirs)]) / kEdgeNearM, 0.f, 1.f); };
    for (int w = 0; w < kFootWays; ++w) {
        const int d = FootWayDir(w);
        float n = 0;
        if (d >= 0 && c.known) {
            n = shut(d);
            if (d % 2) n = std::max(n, .5f * std::max(shut(d - 1), shut(d + 1)));
        }
        out[w] = 1.f + s * kEdgeMost * n;
    }
}

// For Fetch.log, when what is nearest changes: "edge: a wall 0.8 m back left; a step that way costs 1.47 times".
inline std::string EdgeLine(const Clearance& c, float strength) {
    char b[160];
    if (!c.known) return "edge: not looked round yet";
    const int d = c.Nearest();
    if (!(c.m[size_t(d)] < kEdgeNearM)) {
        std::snprintf(b, sizeof b, "edge: open %.1f m round it; the feet pick as without it", double(c.m[size_t(d)]));
        return b;
    }
    float t[kFootWays];
    EdgeTable(c, strength, t);
    int way = 0;
    for (int w = 0; w < kFootWays; ++w) if (FootWayDir(w) == d) way = w;
    std::snprintf(b, sizeof b, "edge: a %s %.1f m %s; a step that way costs %.2f times", c.drop[size_t(d)] ? "drop" : "wall",
                  double(c.m[size_t(d)]), EdgeDirName(d), double(t[way]));
    return b;
}

}  // namespace hsm::clone
