#!/usr/bin/env python3
"""Hold a Fetch against its player: strength and style figures of a player's .hsmclone beside a clone_seat recording of the
Fetch that plays it (Clones/seat/<name>[-pilot][-<key>-off|-on].seat.hsmclone), and a summary of the lab gauntlet's CSV.

  lab_compare.py HUMAN.hsmclone SEAT.hsmclone [SEAT2.hsmclone]   human against one seat file, or against blind_ab's two sides
  lab_compare.py --csv Fetch.gauntlet.csv [--run RUN]            the gauntlet's rounds by blind_ab side (the newest run by default)
  (both together print both)

Strength: kills, damage dealt and taken, self-falls (falls with more than 80 health). Style: kicks, grabs, thrusts, clashes,
sprint, crouch, W/S/A/D, where its blows landed, and the mouse's 90th percentile over 125 ms windows of play times the
sensitivity it was played at, so a 133 Hz recording and a 60 Hz clone compare like for like. A seat file from before
clone_seat kept events has none: what needs them says n/a. docs/CLONE.md, "Lab gauntlet". The files hold a person's play:
keep them out of the repository.
"""
import argparse, csv, math, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hsmclone as hc

HIT, CLASH, DAMAGE, SEVER, THRUST, KICK, GRAB_ON, FALL, DEATH, GIVE_UP = 1, 2, 3, 4, 7, 8, 9, 17, 19, 24
# What the recorder reads off both fighters' health at each row (shared/clone/hsm_clone.h Collector::Row), so every file with play
# has them, a seat file from before 0.7.4-beta1's watch events too. Any other kind comes from the fight's watch.
FROM_HEALTH = {DAMAGE, SEVER, GIVE_UP}
ME, FOE = 0, 1
# shared/protocol/hsm_protocol.h Action: the button bits
B_GRAB_L, B_GRAB_R, B_THRUST, B_CROUCH_KEY, B_CROUCH_HOLD, B_RUN, B_W, B_S, B_A, B_D = 0, 1, 4, 7, 8, 9, 12, 13, 14, 15
# shared/clone/hsm_clone.h: a row's health (all, then the seven parts, as shares of 100)
FOE_HEALTH, MY_HEALTH, PARTS = 54, 79, 7
PART_NAMES = ["head", "upper body", "lower body", "right arm", "left arm", "right leg", "left leg"]
SELF_FALL_HP = 80.0                  # shared/clone/hsm_clone_gauntlet.h kSelfFallHp
WINDOW_MS = 125.0
ROW_BYTES = hc.FEATURES * 4 + 4
SAMPLE = struct.Struct("<3f10f2I")


class Play:
    def __init__(self, d):
        rows, count = struct.unpack_from("<2I", d)
        self.rows = []   # (start sample, my health, foe parts' health)
        for k in range(rows):
            at = 8 + k * ROW_BYTES
            f = struct.unpack_from(f"<{hc.FEATURES}f", d, at)
            start = struct.unpack_from("<I", d, at + hc.FEATURES * 4)[0]
            self.rows.append((start, f[MY_HEALTH] * 100.0, [f[FOE_HEALTH + 1 + i] for i in range(PARTS)], [f[MY_HEALTH + 1 + i] for i in range(PARTS)]))
        self.samples = list(SAMPLE.iter_unpack(d[8 + rows * ROW_BYTES:8 + rows * ROW_BYTES + count * SAMPLE.size]))
        self.count = count
        self.sens = None
        self.events = None   # None: the file keeps none for this play

    def health_at(self, sample):
        h = None
        for start, mine, _, _ in self.rows:
            if start > sample:
                break
            h = mine
        return h


def read(path):
    """A recording's plays, its name, and whether any of it keeps events."""
    with open(path, "rb") as f:
        data = f.read()
    plays, name, last = [], "?", None
    for kind, d in hc.read_blocks(data):
        if kind == hc.NAME:
            name = d.decode("utf-8", "replace")
        elif kind == hc.PLAY:
            plays.append(Play(d))
            last = plays[-1]
        elif kind in (hc.EVENTS, hc.MORE, hc.LATER) and last is not None:
            got = hc.events_of(d, last.count, more=kind == hc.MORE, later=kind == hc.LATER)
            if got is not None:
                last.events = (last.events or []) + got
        elif kind == hc.INPUT and last is not None:
            got = hc.input_of(d, last.count)
            if got is not None and got[0] is not None:
                last.sens = got[0]
    return name, plays


def p90(values):
    if not values:
        return 0.0
    v = sorted(values)
    return v[min(len(v) - 1, int(math.ceil(0.9 * len(v))) - 1)]


def figures(path):
    """What lab_compare shows of one recording: {figure: value or None (n/a)} and notes."""
    name, plays = read(path)
    notes = []
    guessed = None
    if any(p.sens is None for p in plays):
        guessed = hc.guess_look(x for p in plays if p.sens is None for x in p.samples)
        notes.append(f"mouse sensitivity of {sum(p.sens is None for p in plays)} play(s) not saved: "
                     + (f"{guessed[0]:.2f} read off its turns" if guessed else "taken as 1"))
    ms = 0.0
    held = {b: 0.0 for b in (B_RUN, B_W, B_S, B_A, B_D)}
    crouch_ms = 0.0
    thrust_presses = 0
    turn_w, look_w = [], []
    for p in plays:
        sens = p.sens if p.sens is not None else (guessed[0] if guessed else 1.0)
        acc_ms = acc_t = acc_l = 0.0
        was = 0
        for s in p.samples:
            dt, axes, buttons, end = s[0], s[3:13], s[13], s[14]
            ms += dt
            for b in held:
                if buttons >> b & 1:
                    held[b] += dt
            if buttons >> B_CROUCH_HOLD & 1 or buttons >> B_CROUCH_KEY & 1:
                crouch_ms += dt
            if buttons >> B_THRUST & 1 and not was >> B_THRUST & 1:
                thrust_presses += 1
            was = buttons
            acc_ms += dt
            acc_t += abs(axes[hc.TURN_AXIS]) * sens
            acc_l += abs(axes[hc.LOOK_AXIS]) * sens
            if acc_ms >= WINDOW_MS:
                turn_w.append(acc_t * 1000.0 / acc_ms)
                look_w.append(acc_l * 1000.0 / acc_ms)
                acc_ms = acc_t = acc_l = 0.0
            if end:   # the stretch of play ends: a window never spans a gap
                acc_ms = acc_t = acc_l = 0.0
                was = 0
    hours = ms / 3600000.0
    per_h = (lambda n: n / hours) if hours > 0 else (lambda n: 0.0)
    share = (lambda x: 100.0 * x / ms) if ms > 0 else (lambda x: 0.0)
    have_events = any(e[1] not in FROM_HEALTH for p in plays for e in p.events or [])
    out = {"play (h)": hours}
    counts = {k: 0 for k in (KICK, GRAB_ON, THRUST, CLASH, DEATH)}
    dealt = taken = 0.0
    zones = [0.0] * PARTS
    self_falls = 0
    for p in plays:
        for e in p.events or []:
            sample, kind, who, hand, part, a, b = e
            if kind == DEATH and who == FOE:
                counts[DEATH] += 1
            elif kind in (KICK, THRUST) and who == ME:
                counts[kind] += 1
            elif kind == GRAB_ON and who == ME and a > 0:   # a: it holds the foe
                counts[GRAB_ON] += 1
            elif kind == CLASH and who == ME:
                counts[CLASH] += 1
            elif kind == DAMAGE:
                if who == FOE:
                    dealt += a / 100.0
                    if part < PARTS:
                        zones[part] += a
                else:
                    taken += a / 100.0
            elif kind == FALL and who == ME:
                h = p.health_at(sample)
                if h is not None and h > SELF_FALL_HP:
                    self_falls += 1
    have_damage = any(e[1] == DAMAGE for p in plays for e in p.events or [])
    if not have_damage:   # damage from the rows' health, a body part's worth 1 (as LifeScore)
        dealt = taken = 0.0
        for p in plays:
            for (_, _, foe, mine), (_, _, foe2, mine2) in zip(p.rows, p.rows[1:]):
                dealt += sum(max(0.0, x - y) for x, y in zip(foe, foe2))   # a new life's health goes up: no drop
                taken += sum(max(0.0, x - y) for x, y in zip(mine, mine2))
        notes.append("no Damage events: damage read off the rows' health")
    ev = (lambda v: v) if have_events else (lambda v: None)
    out["kills/h"] = ev(per_h(counts[DEATH]))
    out["damage dealt/h"] = per_h(dealt)
    out["damage taken/h"] = per_h(taken)
    out["damage ratio"] = dealt / taken if taken > 0 else None
    out["self-falls/h"] = ev(per_h(self_falls))
    out["kicks/h"] = ev(per_h(counts[KICK]))
    out["grabs/h"] = ev(per_h(counts[GRAB_ON]))
    out["thrusts/h"] = per_h(counts[THRUST]) if have_events else per_h(thrust_presses)
    out["clashes/h"] = ev(per_h(counts[CLASH]))
    out["sprint %"] = share(held[B_RUN])
    out["crouch keys %"] = share(crouch_ms)
    for b, k in ((B_W, "W %"), (B_S, "S %"), (B_A, "A %"), (B_D, "D %")):
        out[k] = share(held[b])
    z = sum(zones)
    for i, n in enumerate(PART_NAMES):
        out[f"hits on {n} %"] = 100.0 * zones[i] / z if have_damage and z > 0 else 0.0 if have_damage else None
    out["mouse turn p90/s"] = p90(turn_w)
    out["mouse look p90/s"] = p90(look_w)
    if not have_events:
        notes.append("none of the fight's own events in this file (a seat file from before Fetch kept them): kicks, grabs, clashes, kills "
                     "and self-falls are n/a; thrusts are Thrust presses")
    return name, out, notes


STYLE = ["kicks/h", "grabs/h", "thrusts/h", "clashes/h", "sprint %", "crouch keys %", "W %", "S %", "A %", "D %",
         "mouse turn p90/s", "mouse look p90/s"] + [f"hits on {n} %" for n in PART_NAMES]


def likeness(human, other):
    """Mean |ln(other / human)| over the style figures both have above nothing: 0 is the same; .69 is half or double on average."""
    got = [abs(math.log(other[k] / human[k])) for k in STYLE if human.get(k) and other.get(k) and human[k] > 0 and other[k] > 0]
    return (sum(got) / len(got), len(got)) if got else (None, 0)


def fmt(v):
    return "n/a" if v is None else f"{v:.2f}" if abs(v) < 10 else f"{v:.1f}"


def compare(paths, out=sys.stdout):
    got = [figures(p) for p in paths]
    heads = ["human"] + (["clone"] if len(paths) == 2 else ["side 1", "side 2"])
    for (name, _, notes), head, p in zip(got, heads, paths):
        print(f"{head}: {os.path.basename(p)} ({name})", file=out)
        for n in notes:
            print(f"  {n}", file=out)
    human = got[0][1]
    cols = heads + [f"{h}/human" for h in heads[1:]]
    print(f"{'':22}" + "".join(f"{c:>14}" for c in cols), file=out)
    for k in human:
        vals = [g[1][k] for g in got]
        ratios = [v / human[k] if v is not None and human[k] else None for v in vals[1:]]
        print(f"{k:22}" + "".join(f"{fmt(v):>14}" for v in vals + ratios), file=out)
    for (_, fig, _), head in zip(got[1:], heads[1:]):
        score, n = likeness(human, fig)
        print(f"{head}: style distance from the human {fmt(score)} over {n} figures (mean |ln ratio|; 0 is the same)", file=out)


CSV_FIELDS = ["duration_s", "dmg_dealt", "dmg_taken", "self_falls", "disarms", "axis_dropped", "avg_move_ms", "cam_lock_pct",
              "in_reach_pct", "jolts", "pick_cost"]


def gauntlet(path, run=None, out=sys.stdout):
    with open(path, newline="") as f:
        rows = [r for r in csv.DictReader(f) if r.get("run")]
    if not rows:
        print(f"{path}: no rounds", file=out)
        return
    runs = sorted({r["run"] for r in rows})
    pick = run or runs[-1]
    rows = [r for r in rows if r["run"] == pick]
    if not rows:
        print(f"{path}: no run {pick} (runs: {', '.join(runs)})", file=out)
        return
    sides = {}
    for r in rows:
        sides.setdefault(r["side"] or "none", []).append(r)
    order = [s for s in ("off", "on", "none", "both") if s in sides]
    print(f"{path}: run {pick}, {len(rows)} rounds" + (f" (other runs: {', '.join(x for x in runs if x != pick)})" if len(runs) > 1 else ""), file=out)

    def num(r, k):
        try:
            return float(r[k])
        except (KeyError, ValueError):
            return 0.0

    def summary(rs):
        secs = sum(num(r, "duration_s") for r in rs)
        n = len(rs)
        weigh = lambda k: sum(num(r, k) * num(r, "duration_s") for r in rs) / secs if secs > 0 else 0.0
        dealt, taken = sum(num(r, "dmg_dealt") for r in rs), sum(num(r, "dmg_taken") for r in rs)
        return {"rounds": n, "won %": 100.0 * sum(num(r, "won") for r in rs) / n, "damage ratio": dealt / taken if taken > 0 else None,
                "dealt/round": dealt / n, "taken/round": taken / n, "self-falls/round": sum(num(r, "self_falls") for r in rs) / n,
                "disarms/round": sum(num(r, "disarms") for r in rs) / n, "axis dropped/round": sum(num(r, "axis_dropped") for r in rs) / n,
                "avg move ms": weigh("avg_move_ms"), "cam locked %": weigh("cam_lock_pct"), "in reach %": weigh("in_reach_pct"),
                "jolts/round": sum(num(r, "jolts") for r in rs) / n, "pick cost": weigh("pick_cost")}
    got = {s: summary(sides[s]) for s in order}
    print(f"{'':20}" + "".join(f"{s:>12}" for s in order), file=out)
    for k in got[order[0]]:
        print(f"{k:20}" + "".join(f"{fmt(got[s][k]):>12}" for s in order), file=out)
    return got


def main(argv):
    ap = argparse.ArgumentParser(prog="lab_compare.py", description=__doc__.split("\n\n")[0])
    ap.add_argument("files", nargs="*", help="HUMAN.hsmclone then one or two seat files")
    ap.add_argument("--csv", help="Fetch.gauntlet.csv")
    ap.add_argument("--run", help="the run to show (its start time, the CSV's run column)")
    a = ap.parse_args(argv)
    if not a.csv and len(a.files) not in (2, 3):
        ap.print_usage(sys.stderr)
        return 2
    if a.files and len(a.files) not in (2, 3):
        print("lab_compare: give the player's recording and one or two seat files", file=sys.stderr)
        return 2
    if a.files:
        compare(a.files)
    if a.csv:
        if a.files:
            print()
        gauntlet(a.csv, a.run)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
