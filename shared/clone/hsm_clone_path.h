// clone_path (docs/CLONE.md, "Finding its way"): a recording's fights were mostly in the open, so its moves for a foe far off
// are walks straight at it. With a wall or fence between them the clone walks into it. With clone_path on, when the foe is
// further than kPathFromM and not in clear sight, the client asks the game's own navigation (the navmesh its AI walks on) for a
// path, and the clone sees the foe as if it stood along that path: the foe's place (and its head's, its movement's and its
// weapon's, turned with it) is put the way the path goes, as far off as the path is long. It then plays its player's own
// moves for closing on a foe that way, and its camera turns down the path as the player's did running at someone. Replay stays
// first: it plays nothing of its own. Pure logic: the client asks for the path. Unit-tested in test_hsm_clone_path.cpp.
#pragma once
#include "hsm_clone.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr float kPathFromM = 3.f;         // the foe further than this and not in clear sight: a path is asked for
constexpr float kPathAheadM = 1.5f;       // the point it steers at: this far on along the path from where it is
constexpr float kPathDetour = 1.1f;       // a path this much longer than the straight line, or more, goes round something
constexpr uint32_t kPathEveryMs = 500;    // how often it asks
constexpr uint32_t kPathKeepMs = 1500;    // a path older than this is not used
constexpr size_t kPathMaxPoints = 256;

struct PathPoint { double x = 0, y = 0; };   // world units, the floor's plane
// Where along a path to steer, from `at`: `ok`, the point kPathAheadM on from the nearest place on it, and how far the path
// goes on from there to its end, in metres.
struct PathSteer { bool ok = false; PathPoint aim; float leftM = 0; float lengthM = 0; };
inline PathSteer SteerOnPath(const std::vector<PathPoint>& pts, PathPoint at) {
    PathSteer s;
    if (pts.size() < 2 || pts.size() > kPathMaxPoints) return s;
    for (const PathPoint& p : pts) if (!std::isfinite(p.x) || !std::isfinite(p.y)) return s;
    // The nearest place on the path to `at`: segment i, t along it.
    size_t best = 0;
    double bestT = 0, bestD = 1e300;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const double ex = pts[i + 1].x - pts[i].x, ey = pts[i + 1].y - pts[i].y, ll = ex * ex + ey * ey;
        const double t = ll > 0 ? std::clamp(((at.x - pts[i].x) * ex + (at.y - pts[i].y) * ey) / ll, 0.0, 1.0) : 0.0;
        const double px = pts[i].x + ex * t - at.x, py = pts[i].y + ey * t - at.y, d = px * px + py * py;
        if (d < bestD) { bestD = d; best = i; bestT = t; }
    }
    double total = 0;
    for (size_t i = 0; i + 1 < pts.size(); ++i) total += std::hypot(pts[i + 1].x - pts[i].x, pts[i + 1].y - pts[i].y);
    // Walk on from there.
    double want = kPathAheadM * 100.0, left = 0;
    PathPoint from{pts[best].x + (pts[best + 1].x - pts[best].x) * bestT, pts[best].y + (pts[best + 1].y - pts[best].y) * bestT};
    s.aim = pts.back();
    bool placed = false;
    for (size_t i = best; i + 1 < pts.size(); ++i) {
        const PathPoint a = i == best ? from : pts[i], b = pts[i + 1];
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        left += len;
        if (!placed && len >= want && len > 0) { s.aim = {a.x + (b.x - a.x) * want / len, a.y + (b.y - a.y) * want / len}; placed = true; }
        else if (!placed) want -= len;
    }
    s.ok = true;
    s.leftM = float(left / 100.0);
    s.lengthM = float(total / 100.0);
    return s;
}
// Whether the path goes round something: longer than the straight line from start to end by kPathDetour.
inline bool PathDetours(const std::vector<PathPoint>& pts) {
    if (pts.size() < 3) return false;
    double total = 0;
    for (size_t i = 0; i + 1 < pts.size(); ++i) total += std::hypot(pts[i + 1].x - pts[i].x, pts[i + 1].y - pts[i].y);
    const double straight = std::hypot(pts.back().x - pts.front().x, pts.back().y - pts.front().y);
    return total >= straight * kPathDetour && total > 0;
}
// The way to a point in the view of a fighter at `at` with its camera at yawDeg: degrees off straight ahead, + to the right
// (as FoeBearingDeg).
inline float BearingTo(PathPoint at, PathPoint to, float yawDeg) {
    const double r = double(yawDeg) * 3.14159265358979323846 / 180.0, c = std::cos(r), s = std::sin(r);
    const double dx = to.x - at.x, dy = to.y - at.y;
    return float(std::atan2(-dx * s + dy * c, dx * c + dy * s) * 57.29577951308232);
}

// The foe as if it stood along the path: what Features said of where the foe is and how it and its weapon move, turned about
// the fighter to bearingDeg, and its place put metres off (squeezed past 3 m as Features does).
constexpr int kFoeTurned[] = {19, 22, 24, 27};   // x of: its head's place, its movement, its weapon tip's place and movement
inline void SeeAlong(float* seen, float bearingDeg, float metres) {
    const float turn = (bearingDeg - FoeBearingDeg(seen)) / 57.29578f, c = std::cos(turn), s = std::sin(turn);
    for (int k : kFoeTurned) {
        const float x = seen[k], y = seen[k + 1];
        seen[k] = x * c - y * s; seen[k + 1] = x * s + y * c;
    }
    const double d = std::max(0.f, metres), reach = std::min(d, 3.0) + 0.25 * std::max(0.0, std::min(d - 3, 8.0));
    const double b = double(bearingDeg) / 57.29577951308232;
    seen[17] = float(std::cos(b) * reach); seen[18] = float(std::sin(b) * reach);
}

// For Fetch.log, when it starts or stops going by a path.
inline std::string PathLine(bool on, const PathSteer& s, float foeM, float bearingDeg) {
    char b[200];
    if (on) std::snprintf(b, sizeof b, "path: the foe is %.1f m off and out of sight; it goes round by the game's navigation, %.1f m, now %.0f degrees %s",
                          double(foeM), double(s.lengthM), double(std::abs(bearingDeg)), bearingDeg >= 0 ? "right" : "left");
    else std::snprintf(b, sizeof b, "path: the foe is in sight (or near); it goes straight at it, as recorded");
    return b;
}

}  // namespace hsm::clone
