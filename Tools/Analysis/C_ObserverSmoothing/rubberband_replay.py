#!/usr/bin/env python3
"""Slow-motion, same-input replay of one rubber-banding moment from a recording (no engine needed).

Draws, top-down and following the character:
  black x   server position (the truth, same wall-clock time)
  green o   capsule on the viewer (hitbox: snaps to each received state)
  blue  *   mesh as drawn by the recorded smoothing (e.g. Ada-T)
  red   o   ghost: where the default Exponential 0.06 s would have drawn the mesh from the SAME corrections
            (needs a recording made with the ghost columns; without them only the real mesh is drawn)
and on the right the on-screen speed of mesh and ghost against the pop line (1.5 x max speed).
Trails keep one dot per rendered frame, so the spacing of the dots is the per-frame step: a jump shows as a wide gap,
and frames faster than the pop line are drawn as thick segments ("afterimage"). --trail sets how long they stay.

Usage:
    python Tools/Analysis/C_ObserverSmoothing/rubberband_replay.py Saved/Experiments/Rubberband/<RunId>/<Condition> [--client A]
        [--at <HostTime>] [--span 1.2] [--slow 4] [--fps 30] [--out DIR]
Without --at the fastest ghost (else mesh) pop while walking is chosen (--rank 2, 3 ... for the next ones). Writes replay_<t>.mp4 (or .gif without
ffmpeg) and replay_<t>.png (paths of the whole window).
"""
from __future__ import annotations

import argparse
import bisect
import csv
import math
from pathlib import Path


def read_csv(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def f(row, key):
    try:
        return float(row[key])
    except (KeyError, TypeError, ValueError):
        return None


def vec(row, prefix):
    x, y = f(row, prefix + "X"), f(row, prefix + "Y")
    return None if x is None or y is None else (x, y)


class Series:
    def __init__(self, ts, ps):
        pairs = sorted((t, p) for t, p in zip(ts, ps) if p is not None)
        self.t = [t for t, _ in pairs]
        self.p = [p for _, p in pairs]

    def at(self, t):
        if not self.t:
            return None
        i = bisect.bisect_left(self.t, t)
        if i <= 0:
            return self.p[0]
        if i >= len(self.t):
            return self.p[-1]
        t0, t1 = self.t[i - 1], self.t[i]
        a = (t - t0) / (t1 - t0) if t1 > t0 else 0.0
        p0, p1 = self.p[i - 1], self.p[i]
        return (p0[0] + (p1[0] - p0[0]) * a, p0[1] + (p1[1] - p0[1]) * a)

    def trail(self, t0, t1):
        i, j = bisect.bisect_left(self.t, t0), bisect.bisect_right(self.t, t1)
        return self.p[i:j]

    def fast_segments(self, t0, t1, limit):
        """x, y lists (None-separated) of the per-frame steps in [t0, t1] faster than limit cm/s."""
        i, j = max(1, bisect.bisect_left(self.t, t0)), bisect.bisect_right(self.t, t1)
        xs, ys, n = [], [], 0
        for k in range(i, j):
            dt = self.t[k] - self.t[k - 1]
            if 0 < dt <= 0.2 and math.dist(self.p[k], self.p[k - 1]) / dt > limit:
                xs += [self.p[k - 1][0], self.p[k][0], None]
                ys += [self.p[k - 1][1], self.p[k][1], None]
                n += 1
        return xs, ys, n

    def speeds(self):
        out = []
        for i in range(1, len(self.t)):
            dt = self.t[i] - self.t[i - 1]
            if 0 < dt <= 0.2:
                out.append((self.t[i], math.dist(self.p[i], self.p[i - 1]) / dt))
        return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folder", type=Path, help="<RunId>/<Condition> folder")
    ap.add_argument("--client", help="client id (default: the first client that sees the moving player)")
    ap.add_argument("--at", type=float, help="HostTime of the moment (default: fastest ghost/mesh frame)")
    ap.add_argument("--span", type=float, default=1.2, help="seconds of game time shown")
    ap.add_argument("--slow", type=float, default=4.0, help="slow-motion factor")
    ap.add_argument("--fps", type=int, default=30)
    ap.add_argument("--vmax", type=float, default=500.0)
    ap.add_argument("--box", type=float, default=160.0, help="half width of the top-down view (cm)")
    ap.add_argument("--rank", type=int, default=1, help="without --at: the n-th fastest pop while walking")
    ap.add_argument("--trail", type=float, default=0.6, help="seconds the per-frame afterimage stays")
    ap.add_argument("--view", choices=("lanes", "top"), default="lanes",
                    help="lanes: ghost, capsule and mesh on separate rows along the walking direction (default); top: top-down map")
    ap.add_argument("--out", type=Path)
    args = ap.parse_args()

    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib import animation

    server = read_csv(args.folder / "server_samples.csv")
    tracks = {}
    for r in server:
        p = vec(r, "Pos")
        if p is not None:
            tracks.setdefault(r["PlayerId"], []).append((f(r, "HostTime"), p))
    mover = max(tracks, key=lambda k: max(math.dist(p, tracks[k][0][1]) for _, p in tracks[k]))
    truth = Series([t for t, _ in tracks[mover]], [p for _, p in tracks[mover]])

    files = sorted(args.folder.glob("client_*_samples.csv"))
    if args.client:
        files = [args.folder / f"client_{args.client}_samples.csv"]
    rows = []
    for path in files:
        rows = [r for r in read_csv(path) if r.get("NetRole") == "Simulated" and r.get("PlayerId") == mover]
        if rows:
            client = path.name[len("client_"):-len("_samples.csv")]
            break
    if not rows:
        raise SystemExit("no client recording sees the moving player")
    ts = [f(r, "HostTime") for r in rows]
    mesh = Series(ts, [vec(r, "Visual") for r in rows])
    capsule = Series(ts, [vec(r, "Capsule") for r in rows])
    ghost = Series(ts, [vec(r, "Ghost") for r in rows])
    variant = rows[0].get("Variant") or "?"
    condition = rows[0].get("Condition") or args.folder.name
    corr_path = args.folder / f"client_{client}_corrections.csv"
    corr_t = sorted(f(r, "HostTime") for r in read_csv(corr_path) if r.get("PlayerId") == mover) if corr_path.exists() else []

    mesh_v, ghost_v = mesh.speeds(), ghost.speeds()
    if args.at is None:
        # Fastest pops while walking (both neighbours moving), not the stop at the end of a leg.
        base = ghost_v or mesh_v
        moving = [base[i] for i in range(2, len(base) - 3)
                  if base[i - 2][1] > 0.6 * args.vmax and base[i + 3][1] > 0.6 * args.vmax]
        picks = []
        for t, v in sorted(moving or base, key=lambda x: -x[1]):
            if all(abs(t - o) > 1.0 for o in picks):
                picks.append(t)
        args.at = picks[min(args.rank, len(picks)) - 1]
    t0, t1 = args.at - args.span / 2, args.at + args.span / 2
    pop = 1.5 * args.vmax
    out = args.out or args.folder
    out.mkdir(parents=True, exist_ok=True)
    stem = f"replay_{client}_{args.at:.2f}".replace(".", "_")

    blue, red, green, ink, grey = "#257de0", "#ec4647", "#008a17", "#191919", "#9c9c9c"
    fig, (ax, sx) = plt.subplots(1, 2, figsize=(11, 5), dpi=110, gridspec_kw={"width_ratios": [1, 1.25]})
    fig.suptitle(f"{condition} | mesh = {variant} (blue)  vs  ghost = default Exp 0.06 s (red), same packets",
                 fontsize=11, x=0.02, ha="left", color=ink)

    def speed_window(series):
        return [(t - args.at, v) for t, v in series if t0 <= t <= t1]

    mv, gv = speed_window(mesh_v), speed_window(ghost_v)
    sx.plot([t for t, _ in mv], [v for _, v in mv], color=blue, lw=2, label=f"mesh ({variant})")
    if gv:
        sx.plot([t for t, _ in gv], [v for _, v in gv], color=red, lw=1.6, label="ghost (default Exp)")
    sx.axhline(pop, color=grey, ls="--", lw=1)
    sx.text(-args.span / 2, pop + 15, f"pop line {pop:.0f} cm/s", color=grey, fontsize=8)
    sx.axhline(args.vmax, color=grey, ls=":", lw=1)
    sx.text(-args.span / 2, args.vmax + 15, f"max speed {args.vmax:.0f}", color=grey, fontsize=8)
    for c in corr_t:
        if t0 <= c <= t1:
            sx.axvline(c - args.at, color="#dddddd", lw=0.8, zorder=0)
    sx.set_xlim(-args.span / 2, args.span / 2)
    sx.set_ylim(0, max([pop * 1.4] + [v * 1.1 for _, v in mv + gv]))
    sx.set_xlabel("time from the moment (s)   grey ticks = received corrections", fontsize=9)
    sx.set_ylabel("on-screen speed (cm/s)", fontsize=9)
    sx.legend(frameon=False, fontsize=8, loc="upper left")
    for side in ("top", "right"):
        sx.spines[side].set_visible(False)
    cursor = sx.axvline(-args.span / 2, color=ink, lw=1)

    ax.set_aspect("equal")
    ax.set_xticks([]); ax.set_yticks([])
    for side in ax.spines.values():
        side.set_color("#dddddd")
    trail_t, = ax.plot([], [], color=ink, lw=1, alpha=0.4)
    # One dot per rendered frame: dot spacing = per-frame step. Thick segments = frames above the pop line.
    trail_m, = ax.plot([], [], color=blue, lw=1, alpha=0.7, marker="o", ms=3.5)
    trail_g, = ax.plot([], [], color=red, lw=1, alpha=0.7, marker="o", ms=3, mfc="none")
    fast_m, = ax.plot([], [], color=blue, lw=5, alpha=0.55, solid_capstyle="round")
    fast_g, = ax.plot([], [], color=red, lw=5, alpha=0.55, solid_capstyle="round")
    dot_t, = ax.plot([], [], "x", color=ink, ms=10, mew=2, label="server (truth, often off-screen ahead)")
    dot_c, = ax.plot([], [], "o", mfc="none", mec=green, ms=22, mew=2, label="capsule / hitbox")
    dot_g, = ax.plot([], [], "o", mfc="none", mec=red, ms=14, mew=2, label="ghost (default Exp)")
    dot_m, = ax.plot([], [], "o", color=blue, ms=11, label=f"mesh ({variant})")
    ax.legend(frameon=False, fontsize=8, loc="lower left", framealpha=0.85)
    label = ax.text(0.02, 0.96, "", transform=ax.transAxes, fontsize=9, color=ink, va="top")
    counts = ax.text(0.02, 0.89, "", transform=ax.transAxes, fontsize=9, color=ink, va="top")

    frames = max(2, int(args.span * args.slow * args.fps))

    # Lane view: project every position on the walking direction and give each object its own row, so the mesh and
    # the ghost no longer overlap. The camera is the server path delayed by the latency that best matches the mesh,
    # i.e. a smooth "where it should be drawn" reference; a pop shows as dots leaping away from the centre.
    lane = {"ghost": 1.0, "capsule": 0.0, "mesh": -1.0}
    if args.view == "lanes":
        a, b = truth.at(t0), truth.at(t1)
        L = math.dist(a, b) or 1.0
        h = ((b[0] - a[0]) / L, (b[1] - a[1]) / L)
        samples = [t0 + (t1 - t0) * i / 40 for i in range(41)]
        def mismatch(d):
            err = [math.dist(mesh.at(t), truth.at(t - d)) for t in samples if mesh.at(t)]
            return sum(err) / max(1, len(err))
        delay = min((d / 100 for d in range(0, 61)), key=mismatch)
        gap = args.box * 0.45
        ax.set_aspect("auto")
        ax.set_ylim(-args.box, args.box)
        for name, y in lane.items():
            ax.axhline(y * gap, color="#eeeeee", lw=8, zorder=0)
        ax.text(0.02, 0.5 + 0.45 * 0.5 + 0.05, "ghost: default Exp 0.06 s", transform=ax.transAxes, ha="left", fontsize=8, color=red)
        ax.text(0.02, 0.5 + 0.05, "capsule (hitbox)  x = server, if on screen", transform=ax.transAxes, ha="left", fontsize=8, color=green)
        ax.text(0.02, 0.5 - 0.45 * 0.5 + 0.05, f"mesh: {variant}   (one dot per frame, thick = over pop line)", transform=ax.transAxes, ha="left", fontsize=8, color=blue)
        ax.set_xlabel(f"cm along the walking direction, camera = server path {delay * 1000:.0f} ms ago", fontsize=8)
        ax.get_legend().remove()

    def to_lane(p, t, row):
        cam = truth.at(t - delay)
        return ((p[0] - cam[0]) * h[0] + (p[1] - cam[1]) * h[1], row * gap)

    def draw_lanes(k):
        t = t0 + (t1 - t0) * k / (frames - 1)
        ax.set_xlim(-args.box, args.box)
        for line, series, row in ((trail_m, mesh, lane["mesh"]), (trail_g, ghost, lane["ghost"])):
            i, j = bisect.bisect_left(series.t, t - args.trail), bisect.bisect_right(series.t, t)
            pts = [to_lane(series.p[q], t, row) for q in range(i, j)]
            line.set_data([p[0] for p in pts], [p[1] for p in pts])
        # Afterimage dots are drawn in the current camera, so a steady walk stacks them near the centre and a pop
        # leaves a wide gap. Thick segments = frames over the pop line.
        for line, series, row in ((fast_m, mesh, lane["mesh"]), (fast_g, ghost, lane["ghost"])):
            i, j = max(1, bisect.bisect_left(series.t, t - args.trail)), bisect.bisect_right(series.t, t)
            xs, ys = [], []
            for q in range(i, j):
                dt = series.t[q] - series.t[q - 1]
                if 0 < dt <= 0.2 and math.dist(series.p[q], series.p[q - 1]) / dt > pop:
                    a_, b_ = to_lane(series.p[q - 1], t, row), to_lane(series.p[q], t, row)
                    xs += [a_[0], b_[0], None]; ys += [a_[1], b_[1], None]
            line.set_data(xs, ys)
        trail_t.set_data([], [])
        for dot, series, row in ((dot_t, truth, lane["capsule"]), (dot_c, capsule, lane["capsule"]),
                                 (dot_g, ghost, lane["ghost"]), (dot_m, mesh, lane["mesh"])):
            p = series.at(t)
            q = to_lane(p, t, row) if p else None
            dot.set_data([q[0]] if q else [], [q[1]] if q else [])
        seen_m = mesh.fast_segments(t0, t, pop)[2]
        seen_g = ghost.fast_segments(t0, t, pop)[2] if ghost.t else 0
        counts.set_text(f"frames over pop line so far:  ghost {seen_g}   mesh {seen_m}")
        cursor.set_xdata([t - args.at, t - args.at])
        label.set_text(f"t = {t - args.at:+.3f} s   ({args.slow:g}x slower)")
        return trail_m, trail_g, fast_m, fast_g, dot_t, dot_c, dot_g, dot_m, cursor, label, counts

    def draw(k):
        t = t0 + (t1 - t0) * k / (frames - 1)
        # Follow the midpoint of mesh and ghost: they are what the viewer sees. The capsule and the server
        # (100-300 ms ahead under J100-300) may sit at the edge or off-screen with a small --box.
        pm, pg = mesh.at(t), ghost.at(t)
        c = ((pm[0] + pg[0]) / 2, (pm[1] + pg[1]) / 2) if pm and pg else (pm or capsule.at(t) or (0.0, 0.0))
        ax.set_xlim(c[0] - args.box, c[0] + args.box)
        ax.set_ylim(c[1] - args.box, c[1] + args.box)
        for line, series, span in ((trail_t, truth, 0.3), (trail_m, mesh, args.trail), (trail_g, ghost, args.trail)):
            pts = series.trail(t - span, t)
            line.set_data([p[0] for p in pts], [p[1] for p in pts])
        n = {}
        for line, series, key in ((fast_m, mesh, "m"), (fast_g, ghost, "g")):
            xs, ys, n[key] = series.fast_segments(t - args.trail, t, pop)
            line.set_data(xs, ys)
        seen_m = mesh.fast_segments(t0, t, pop)[2]
        seen_g = ghost.fast_segments(t0, t, pop)[2] if ghost.t else 0
        counts.set_text(f"frames over pop line so far:  ghost {seen_g}   mesh {seen_m}")
        for dot, series in ((dot_t, truth), (dot_c, capsule), (dot_g, ghost), (dot_m, mesh)):
            p = series.at(t)
            dot.set_data([p[0]] if p else [], [p[1]] if p else [])
        cursor.set_xdata([t - args.at, t - args.at])
        label.set_text(f"t = {t - args.at:+.3f} s   ({args.slow:g}x slower)")
        return trail_t, trail_m, trail_g, fast_m, fast_g, dot_t, dot_c, dot_g, dot_m, cursor, label, counts

    if args.view == "lanes":
        draw = draw_lanes
        stem += "_lanes"
    fig.tight_layout()
    draw(frames // 2)
    fig.savefig(out / f"{stem}.png")
    anim = animation.FuncAnimation(fig, draw, frames=frames, blit=False)
    if animation.writers.is_available("ffmpeg"):
        path = out / f"{stem}.mp4"
        anim.save(path, writer=animation.FFMpegWriter(fps=args.fps, bitrate=2400))
    else:
        path = out / f"{stem}.gif"
        anim.save(path, writer=animation.PillowWriter(fps=args.fps))
    print(f"{variant} {condition} client {client} at {args.at:.3f}: {path}")


if __name__ == "__main__":
    main()
