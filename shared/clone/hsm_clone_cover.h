// What a recording covers, said in a few lines as a clone loads (and by training/lab/cover.cpp): how much play there is with each
// weapon type and at each range, how much of it is against a foe on the ground, and how much of it knows what an older Fetch
// did not record (the foe's armour, the fight's events, the camera lock and the other fighters). A clone can only do what its
// recording shows: this says where it is thin, so the player knows what to record more of. Pure logic.
#pragma once
#include "hsm_clone.h"
#include "hsm_clone_drill.h"
#include <array>
#include <cstdio>
#include <string>
#include <vector>

namespace hsm::clone {

constexpr float kThinSeconds = 120.f;   // a weapon type with less play than this is thin (kCloneGroupSeconds is the least it plays at all)

struct Readout {
    double seconds = 0;                           // of play the clone copies
    std::array<float, kWeaponGroups> group{};     // seconds with each weapon type (GroupName)
    float inReach = 0, midRange = 0, farOff = 0;             // shares of it: a standing foe within 2.5 m, to 4 m, beyond
    float foeDown = 0, meDown = 0;                // a foe on the ground or out; the player on the ground
    float armour = 0, events = 0, seen = 0;       // it knows: the foe's armour, the fight's events, what hsm_clone_seen.h keeps
    float lockOn = 0, crowd = 0;                  // of the play that knows: the camera lock was on; other fighters were in the fight
    uint32_t foeDeaths = 0, myDeaths = 0, foeGaveUp = 0, iGaveUp = 0;   // how fights ended, where the events say
};

inline Readout ReadoutOf(const Db& db) {
    Readout c;
    double seenMs = 0, lockMs = 0, crowdMs = 0, total = 0;
    double part[8] = {};   // near, mid, far, foeDown, meDown, armour, events, (unused)
    for (uint32_t r = 0; r < db.rows(); ++r) {
        if (db.LeftOut(r) != Out::Played) continue;
        const uint32_t from = db.start(r), to = r + 1 < db.rows() ? std::max(db.start(r + 1), from) : db.samples();
        double ms = 0;
        for (uint32_t i = from; i < to && i < db.samples(); ++i) { ms += db.sample(i).dtMs; if (db.sample(i).end) break; }
        const float* f = db.row(r);
        total += ms;
        const uint8_t g = WeaponGroupOf(f);
        if (g < kWeaponGroups) c.group[g] += float(ms / 1000);
        const float m = FoeMetres(f);
        if (MeDown(f)) part[4] += ms;
        else if (FoeDown(f)) part[3] += ms;
        else part[m < 2.5f ? 0 : m < 4 ? 1 : 2] += ms;
        if (f[kArmorKnown] > .5f) part[5] += ms;
        if (db.EventsKnown(from)) part[6] += ms;
        const RowSeen& s = db.Seen(r);
        if (s.known) { seenMs += ms; if (s.LockOn()) lockMs += ms; if (s.fighters) crowdMs += ms; }
    }
    c.seconds = total / 1000;
    auto share = [&](double x, double of) { return of > 0 ? float(x / of) : 0.f; };
    c.inReach = share(part[0], total); c.midRange = share(part[1], total); c.farOff = share(part[2], total);
    c.foeDown = share(part[3], total); c.meDown = share(part[4], total);
    c.armour = share(part[5], total); c.events = share(part[6], total); c.seen = share(seenMs, total);
    c.lockOn = share(lockMs, seenMs); c.crowd = share(crowdMs, seenMs);
    for (const FightEvent& e : db.events()) {
        if (e.kind == uint8_t(Ev::Death)) ++(e.who == kFoe ? c.foeDeaths : c.myDeaths);
        if (e.kind == uint8_t(Ev::GiveUp)) ++(e.who == kFoe ? c.foeGaveUp : c.iGaveUp);
    }
    return c;
}

// The readout, a line each.
inline std::vector<std::string> ReadoutLines(const Readout& c) {
    std::vector<std::string> out;
    char b[320];
    std::string types, thin;
    for (uint8_t g = 0; g < kWeaponGroups; ++g) {
        if (c.group[g] < 1) continue;
        if (c.group[g] < 60) std::snprintf(b, sizeof b, "%s%s under 1 min", types.empty() ? "" : ", ", GroupName(g));
        else std::snprintf(b, sizeof b, "%s%s %.0f min", types.empty() ? "" : ", ", GroupName(g), double(c.group[g]) / 60);
        types += b;
        if (c.group[g] < kThinSeconds) thin += std::string(thin.empty() ? "" : ", ") + GroupName(g);
    }
    std::snprintf(b, sizeof b, "%.0f min of play: %s", c.seconds / 60, types.empty() ? "none" : types.c_str());
    out.push_back(b);
    if (!thin.empty()) out.push_back("thin (under " + std::to_string(int(kThinSeconds / 60)) + " min): " + thin + ". Record more with these for the clone to fight well with them");
    std::snprintf(b, sizeof b, "the foe within 2.5 m %.0f%%, to 4 m %.0f%%, further %.0f%%; on the ground %.0f%%; the player on the ground %.0f%%", double(c.inReach) * 100,
                  double(c.midRange) * 100, double(c.farOff) * 100, double(c.foeDown) * 100, double(c.meDown) * 100);
    out.push_back(b);
    std::snprintf(b, sizeof b, "it knows the foe's armour in %.0f%% of the play, the fight's events in %.0f%%, the camera lock and the other fighters in %.0f%%",
                  double(c.armour) * 100, double(c.events) * 100, double(c.seen) * 100);
    out.push_back(b);
    if (c.seen > 0) {
        std::snprintf(b, sizeof b, "where it knows: the camera lock was on in %.0f%%, and other fighters were in the fight in %.0f%%", double(c.lockOn) * 100, double(c.crowd) * 100);
        out.push_back(b);
    }
    if (c.events > 0) {
        std::snprintf(b, sizeof b, "how fights ended, where the events say: foes killed %u, foes that gave up %u; the player killed %u, gave up %u", c.foeDeaths, c.foeGaveUp,
                      c.myDeaths, c.iGaveUp);
        out.push_back(b);
    }
    return out;
}

}  // namespace hsm::clone
