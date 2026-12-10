#!/usr/bin/env python3
"""Rubber-banding mitigation (B) metrics: how a remote character looks on each client.

Input: folders written by UObserverSmoothingRecordingSubsystem
    Saved/Experiments/Rubberband/<RunId>/<Condition>/{server_samples.csv, client_<Id>_samples.csv, client_<Id>_corrections.csv}
Every folder below the given roots that contains server_samples.csv is one condition.

Only rows with NetRole=Simulated (another player's character as seen by this client) are scored.
Times are aligned with HostTime (FPlatformTime::Seconds, shared by processes on one PC).

Metrics per condition x client x player:
  GapMean/P95/Max      |visual - server(t)|, same wall-clock time (includes latency)
  BestShift, GapAfterShift  delay d minimising mean |visual(t) - server(t - d)|, and the remaining error
  PopCount / PopPerMin  frames whose visual step differs from the (delay-shifted) server step by more than --pop-cm
  SpeedSpikes          frames whose visual speed exceeds --max-speed (cm/s)
  AccelP95, JerkP95    smoothness of the visual path
  Corrections, CorrDist*, NoSmooth  received corrections (NoSmooth = beyond NetworkNoSmoothUpdateDistance, teleported)
  SettleMean/P95       time from a correction until |visual - capsule| < --settle-cm
  SpikeNearCorrPct     share of speed spikes that start within --near-corr s after a received correction
  BigCorrPeakSpeed(P95) peak horizontal visual speed within --near-corr s after corrections >= --big-corr-cm
                       (mechanism check: a big correction closed too fast = a pop); BigCorrPopPct = share above --max-speed
  LagMin/LagMax/Loss, JitterSpanMs, Repeat, Group  parsed from the condition label and an rb.Plan RunId (r<k><G>_)
"""
from __future__ import annotations

import argparse
import bisect
import csv
import math
import re
import statistics
from collections import Counter, defaultdict
from pathlib import Path

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'Common'))
from recording_paths import recording_path
from task_readme import describe_task, task_id

MODE_NAMES = {0: "Dis", 1: "Lin", 2: "Exp", 3: "Replay"}
VARIANT_ORDER = ["Dis", "Lin", "Exp", "Exp-0.10", "Exp-0.15", "Exp-0.25", "Exp-0.40", "Ada-T", "Ada-R", "Ada", "Buf-0.05", "Buf-0.10", "Buf-0.15", "Buf-A"]


def condition_info(condition):
    """N0 | L<ms> | J<min>-<max> | W<min>-<max>[-S<ms>][-T<s>], optional -P<loss%> (same grammar as rb.Batch)."""
    info = {"LagMin": 0, "LagMax": 0, "Loss": 0}
    m = re.match(r"^(N0|L(\d+)|[JW](\d+)-(\d+)(?:-[ST][\d.]+)*)(?:-P(\d+))?$", condition or "", re.I)
    if m:
        if m.group(2):
            info["LagMin"] = info["LagMax"] = int(m.group(2))
        elif m.group(3):
            info["LagMin"], info["LagMax"] = int(m.group(3)), int(m.group(4))
        info["Loss"] = int(m.group(5) or 0)
    info["JitterSpanMs"] = info["LagMax"] - info["LagMin"]
    # W = lag drifting smoothly over the range (realistic), J = independent random lag per packet (harsh).
    info["Wander"] = 1 if (condition or "").upper().startswith("W") else 0
    return info


def run_info(run_id):
    m = re.search(r"_r(\d+)([A-Za-z])_", run_id or "")
    return {"Repeat": int(m.group(1)), "Group": m.group(2).upper()} if m else {"Repeat": None, "Group": None}


def read_csv(path: Path) -> list[dict[str, str]]:
    if not path.exists():
        return []
    with path.open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def f(row, key, default=None):
    try:
        return float(row[key])
    except (KeyError, TypeError, ValueError):
        return default


def vec(row, prefix):
    return (f(row, prefix + "X", 0.0), f(row, prefix + "Y", 0.0), f(row, prefix + "Z", 0.0))


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def norm(a):
    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])


def pct(values, q):
    if not values:
        return None
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(q * (len(ordered) - 1) + 0.5))]


def mean(values):
    return statistics.fmean(values) if values else None


def r(value, digits=2):
    return None if value is None else round(value, digits)


class Track:
    """Server position over HostTime with linear interpolation; None outside the recorded span or across gaps."""

    def __init__(self, samples, max_gap=0.25):
        samples.sort(key=lambda s: s[0])
        self.t = [s[0] for s in samples]
        self.p = [s[1] for s in samples]
        self.max_gap = max_gap

    def at(self, time):
        i = bisect.bisect_left(self.t, time)
        if i < len(self.t) and self.t[i] == time:
            return self.p[i]
        if i == 0 or i >= len(self.t):
            return None
        t0, t1 = self.t[i - 1], self.t[i]
        if t1 - t0 > self.max_gap:
            return None
        a = (time - t0) / (t1 - t0)
        p0, p1 = self.p[i - 1], self.p[i]
        return (p0[0] + (p1[0] - p0[0]) * a, p0[1] + (p1[1] - p0[1]) * a, p0[2] + (p1[2] - p0[2]) * a)


def window_speed(at, time, window=0.05):
    a, b = at(time - window), at(time)
    return None if a is None or b is None else norm(sub(b, a)) / window


def stop_lags(track, samples, moving=400.0, still=20.0, max_wait=3.0, hold=0.3, visual_hold=0.15):
    """Server stop events (50 ms windowed speed falls from > moving to < still cm/s and stays below for `hold` s,
    so a direction reversal is not a stop) and how long the shown character keeps moving after each
    (same test on the visual path, which must also stay below `still` for `visual_hold` s: with long smoothing the
    shown character dips below `still` for a frame as the capsule stops, then keeps creeping toward it).
    Includes network delay. max_wait covers long smoothing."""
    times = [s["t"] for s in samples]

    def visual_at(time):
        i = bisect.bisect_left(times, time)
        if i == 0 or i >= len(times):
            return None
        t0, t1 = times[i - 1], times[i]
        if t1 - t0 > 0.2:
            return None
        a = (time - t0) / (t1 - t0)
        p0, p1 = samples[i - 1]["visual"], samples[i]["visual"]
        return tuple(p0[k] + (p1[k] - p0[k]) * a for k in range(3))

    lags, was_moving, t = [], False, track.t[0] + 0.05
    while t < track.t[-1]:
        v = window_speed(track.at, t)
        if v is not None:
            if v > moving:
                was_moving = True
            elif v < still and was_moving:
                was_moving = False
                held = [window_speed(track.at, t + k * 0.05) for k in range(1, int(hold / 0.05) + 1)]
                if any(h is None or h >= still for h in held):
                    t += 0.01
                    continue
                u = t
                while u < t + max_wait:
                    w = window_speed(visual_at, u)
                    if w is not None and w < still:
                        after = [window_speed(visual_at, u + k * 0.025) for k in range(1, int(visual_hold / 0.025) + 1)]
                        if all(a is not None and a < still for a in after):
                            lags.append(u - t)
                            break
                    u += 0.005
        t += 0.01
    return lags


def shift_curve(track, samples, max_shift, step):
    curve = []
    for k in range(int(round(max_shift / step)) + 1):
        d = k * step
        errors = [norm(sub(s["visual"], p)) for s in samples if (p := track.at(s["t"] - d)) is not None]
        if len(errors) >= max(10, len(samples) // 2):
            curve.append((d, statistics.fmean(errors)))
    return curve


def path_motion(samples, key, args):
    """Horizontal speed of one drawn path (key = 'visual' or 'ghost') and its pop events.
    Excess = distance moved faster than the character can (speed above --vmax), a continuous measure that does not
    depend on the pop threshold. An event = consecutive frames above --max-speed (gaps <= 50 ms)."""
    steps, excess, events, cur = [], 0.0, [], None
    for a, b in zip(samples, samples[1:]):
        pa, pb = a.get(key), b.get(key)
        dt = b["t"] - a["t"]
        if pa is None or pb is None or dt <= 0 or dt > 0.2:
            continue
        hs = math.hypot(pb[0] - pa[0], pb[1] - pa[1]) / dt
        steps.append((b["t"], hs, dt))
        excess += max(0.0, hs - args.vmax) * dt
        if hs > args.max_speed:
            if cur and b["t"] - cur["end"] <= 0.05:
                cur["end"] = b["t"]; cur["excess"] += (hs - args.vmax) * dt; cur["peak"] = max(cur["peak"], hs)
            else:
                cur = {"start": b["t"] - dt, "end": b["t"], "excess": (hs - args.vmax) * dt, "peak": hs}
                events.append(cur)
    return steps, excess, events


def analyse_player(samples, track, corrections, args):
    samples.sort(key=lambda s: s["t"])
    gaps = [norm(sub(s["visual"], p)) for s in samples if (p := track.at(s["t"])) is not None]
    curve = shift_curve(track, samples, args.max_shift, args.shift_step)
    best = min(curve, key=lambda c: c[1]) if curve else (None, None)
    shift = best[0] or 0.0

    pops = spikes = 0
    speeds, accels, jerks = [], [], []
    hspeeds, spike_times = [], []
    prev_v = prev_a = None
    for a, b in zip(samples, samples[1:]):
        dt = b["t"] - a["t"]
        if dt <= 0 or dt > 0.2:
            prev_v = prev_a = None
            continue
        step = sub(b["visual"], a["visual"])
        s0, s1 = track.at(a["t"] - shift), track.at(b["t"] - shift)
        if s0 is not None and s1 is not None and norm(sub(step, sub(s1, s0))) > args.pop_cm:
            pops += 1
        v = (step[0] / dt, step[1] / dt, step[2] / dt)
        hs = norm((v[0], v[1], 0.0))
        hspeeds.append((b["t"], hs))
        if hs > args.max_speed:
            spikes += 1
            spike_times.append(b["t"])
        speeds.append(norm(v))
        if prev_v is not None:
            acc = ((v[0] - prev_v[0]) / dt, (v[1] - prev_v[1]) / dt, (v[2] - prev_v[2]) / dt)
            accels.append(norm(acc))
            if prev_a is not None:
                jerks.append(norm(((acc[0] - prev_a[0]) / dt, (acc[1] - prev_a[1]) / dt, (acc[2] - prev_a[2]) / dt)))
            prev_a = acc
        prev_v = v

    settle = []
    times = [s["t"] for s in samples]
    for c in corrections:
        i = bisect.bisect_right(times, c["t"])
        while i < len(samples) and samples[i]["t"] - c["t"] <= args.settle_max:
            if norm(sub(samples[i]["visual"], samples[i]["capsule"])) < args.settle_cm:
                settle.append(samples[i]["t"] - c["t"])
                break
            i += 1
    corr_times = sorted(c["t"] for c in corrections)
    near = 0
    for t in spike_times:
        i = bisect.bisect_right(corr_times, t)
        if i > 0 and t - corr_times[i - 1] <= args.near_corr:
            near += 1
    hs_times = [h[0] for h in hspeeds]
    peaks = []
    for c in corrections:
        if c["dist"] < args.big_corr_cm or c["no_smooth"]:
            continue
        i = bisect.bisect_right(hs_times, c["t"])
        window = []
        while i < len(hspeeds) and hspeeds[i][0] - c["t"] <= args.near_corr:
            window.append(hspeeds[i][1])
            i += 1
        if window:
            peaks.append(max(window))
    span = samples[-1]["t"] - samples[0]["t"] if len(samples) > 1 else 0.0
    per_min = (lambda x: r(x / span * 60, 2)) if span else (lambda x: None)
    _, excess, events = path_motion(samples, "visual", args)
    hgap = [math.hypot(s["visual"][0] - s["capsule"][0], s["visual"][1] - s["capsule"][1]) for s in samples]
    ghost = {}
    if any(s.get("ghost") is not None for s in samples):
        gsteps, gexcess, gevents = path_motion(samples, "ghost", args)
        gtimes = [g[0] for g in gsteps]
        gpeaks = []
        for c in corrections:
            if c["dist"] < args.big_corr_cm or c["no_smooth"]:
                continue
            i = bisect.bisect_right(gtimes, c["t"])
            w = []
            while i < len(gsteps) and gsteps[i][0] - c["t"] <= args.near_corr:
                w.append(gsteps[i][1]); i += 1
            if w:
                gpeaks.append(max(w))
        ghost = {"GhostSpikePerMin": per_min(sum(1 for g in gsteps if g[1] > args.max_speed)),
                 "GhostExcessCmPerMin": per_min(gexcess), "GhostPopEventsPerMin": per_min(len(gevents)),
                 "GhostBigCorrPeakSpeedP95": r(pct(gpeaks, 0.95), 0),
                 "GhostCapsuleGapMean": r(mean([math.hypot(s["ghost"][0] - s["capsule"][0], s["ghost"][1] - s["capsule"][1])
                                                for s in samples if s.get("ghost") is not None])),
                 # Validation: with Exp 0.06 the ghost repeats the engine's own smoothing, so this should be ~0.
                 "GhostVsVisualMean": r(mean([math.hypot(s["ghost"][0] - s["visual"][0], s["ghost"][1] - s["visual"][1])
                                              for s in samples if s.get("ghost") is not None]))}
    lags = stop_lags(track, samples)
    dists = [c["dist"] for c in corrections]
    variants = Counter(s["variant"] for s in samples)
    jit = [s["jitter"] for s in samples if s["jitter"] is not None and s["jitter"] >= 0]
    times_used = [s["smooth_time"] for s in samples]
    return {
        "SmoothingMode": variants.most_common(1)[0][0] if variants else None,
        "SmoothLocationTime": r(mean(times_used), 3),
        "SmoothTimeP95": r(pct(times_used, 0.95), 3),
        "JitterMean": r(mean(jit), 4),
        "RateLimitedPct": r(100.0 * sum(1 for s in samples if s["limited"]) / len(samples), 1),
        "DurationSec": r(span),
        "Frames": len(samples),
        "GapMean": r(mean(gaps)), "GapP95": r(pct(gaps, 0.95)), "GapMax": r(max(gaps) if gaps else None),
        "BestShiftSec": r(best[0], 3), "GapAfterShift": r(best[1]),
        "PopCount": pops, "PopPerMin": r(pops / span * 60 if span else None),
        "SpeedSpikes": spikes, "SpikePerMin": r(spikes / span * 60 if span else None),
        "SpikeNearCorrPct": r(100.0 * near / spikes, 1) if spikes else None,
        "BigCorrs": len(peaks), "BigCorrPeakSpeed": r(mean(peaks), 0), "BigCorrPeakSpeedP95": r(pct(peaks, 0.95), 0),
        "BigCorrPopPct": r(100.0 * sum(1 for v in peaks if v > args.max_speed) / len(peaks), 1) if peaks else None,
        "AccelP95": r(pct(accels, 0.95), 0), "JerkP95": r(pct(jerks, 0.95), 0),
        "Corrections": len(corrections), "CorrPerSec": r(len(corrections) / span if span else None),
        "CorrDistMean": r(mean(dists)), "CorrDistP95": r(pct(dists, 0.95)), "CorrDistMax": r(max(dists) if dists else None),
        "NoSmooth": sum(1 for c in corrections if c["no_smooth"]),
        "SettleMean": r(mean(settle), 3), "SettleP95": r(pct(settle, 0.95), 3),
        "ExcessCmPerMin": per_min(excess), "PopEventsPerMin": per_min(len(events)),
        "PopEventMs": r(mean([(e["end"] - e["start"]) * 1000 for e in events]), 0),
        "PopEventCm": r(mean([e["excess"] for e in events]), 2),
        "MeshCapsuleGapMean": r(mean(hgap)), "MeshCapsuleGapP95": r(pct(hgap, 0.95)),
        "MeshCapsuleOver10Pct": r(100.0 * sum(1 for g in hgap if g > 10.0) / len(hgap), 2) if hgap else None,
        **ghost,
        "StopLagMs": r(statistics.median(lags) * 1000, 0) if lags else None, "Stops": len(lags),
    }, curve


def analyse_condition(folder: Path, args):
    server = read_csv(folder / "server_samples.csv")
    tracks = defaultdict(list)
    for row in server:
        t, pid = f(row, "HostTime"), row.get("PlayerId")
        if t is not None and pid is not None:
            tracks[pid].append((t, vec(row, "Pos")))
    # Score only characters that actually moved (the scripted Client B), not the idle viewer.
    tracks = {pid: Track(s) for pid, s in tracks.items()
              if max(norm(sub(p, s[0][1])) for _, p in s) >= args.min_travel}
    condition = (server[0].get("Condition") if server else None) or folder.name
    run_id = (server[0].get("RunId") if server else None) or folder.parent.name
    rows, curves = [], []
    for sample_file in sorted(folder.glob("client_*_samples.csv")):
        client = sample_file.name[len("client_"):-len("_samples.csv")]
        per_player = defaultdict(list)
        for row in read_csv(sample_file):
            if row.get("NetRole") != "Simulated":
                continue
            t = f(row, "HostTime")
            if t is None:
                continue
            per_player[row["PlayerId"]].append({
                "t": t, "visual": vec(row, "Visual"), "capsule": vec(row, "Capsule"),
                "mode": int(f(row, "SmoothingMode", -1)), "smooth_time": f(row, "SmoothLocationTime", -1.0),
                "variant": row.get("Variant") or MODE_NAMES.get(int(f(row, "SmoothingMode", -1)), "?"),
                "jitter": f(row, "Jitter"), "limited": row.get("RateLimited") == "1",
                "ghost": vec(row, "Ghost") if row.get("GhostX") not in (None, "") else None})
        corr_by_player = defaultdict(list)
        for row in read_csv(folder / f"client_{client}_corrections.csv"):
            corr_by_player[row["PlayerId"]].append({
                "t": f(row, "HostTime", 0.0), "dist": f(row, "Distance", 0.0), "no_smooth": row.get("NoSmooth") == "1"})
        for pid, samples in per_player.items():
            track = tracks.get(pid)
            if track is None or len(samples) < 10:
                continue
            metrics, curve = analyse_player(samples, track, corr_by_player.get(pid, []), args)
            ident = {"RunId": run_id, **run_info(run_id), "Condition": condition, **condition_info(condition),
                     "ClientId": client, "PlayerId": pid}
            rows.append({**ident, **metrics})
            curves += [{**ident, "ShiftSec": round(d, 3), "MeanGap": round(e, 3)} for d, e in curve]
    return rows, curves


def write_csv(path: Path, rows):
    if not rows:
        return
    with path.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, list(dict.fromkeys(k for row in rows for k in row)))
        writer.writeheader()
        writer.writerows(rows)


def markdown(rows):
    cols = [("Condition", "조건"), ("ClientId", "클라"), ("SmoothingMode", "스무딩"), ("SmoothLocationTime", "시간"),
            ("GapMean", "차이 평균"), ("BestShiftSec", "추정 지연"), ("GapAfterShift", "당긴 뒤"),
            ("PopPerMin", "튐/분"), ("SpeedSpikes", "속도 튐"), ("JerkP95", "Jerk p95"),
            ("CorrDistP95", "보정 p95"), ("NoSmooth", "순간이동"), ("SettleMean", "수렴(s)")]
    lines = ["| " + " | ".join(c[1] for c in cols) + " |", "|" + "---|" * len(cols)]
    for row in sorted(rows, key=lambda x: (x["Condition"], x["ClientId"], str(x["SmoothingMode"]))):
        lines.append("| " + " | ".join("" if row.get(k) is None else str(row.get(k)) for k, _ in cols) + " |")
    return "\n".join(lines)


def matrix(rows, key, label):
    present = {r["SmoothingMode"] for r in rows}
    modes = [m for m in VARIANT_ORDER if m in present] + sorted(present - set(VARIANT_ORDER))
    def cond_key(c):
        i = condition_info(c)
        return (i["LagMin"] + i["LagMax"], i["JitterSpanMs"], i["Wander"], i["Loss"], c)
    conds = sorted({r["Condition"] for r in rows}, key=cond_key)
    lines = [f"### {label}", "", "| 조건 | " + " | ".join(modes) + " |", "|---|" + "---|" * len(modes)]
    for c in conds:
        cells = []
        for m in modes:
            vals = [r.get(key) for r in rows if r["Condition"] == c and r["SmoothingMode"] == m and r.get(key) is not None]
            if not vals:
                cells.append("")
            elif len(vals) == 1:
                cells.append(str(round(vals[0], 3)))
            else:
                cells.append(f"{statistics.fmean(vals):.3g} ± {statistics.stdev(vals):.2g} (n={len(vals)})")
        lines.append(f"| {c} | " + " | ".join(cells) + " |")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("roots", nargs="+", type=Path, help="RunId or Condition folders")
    ap.add_argument("--out", type=Path, help="output folder (default Saved/Tasks/<id>-rubberband-metrics)")
    ap.add_argument("--pop-cm", type=float, default=8.0)
    ap.add_argument("--vmax", type=float, default=500.0, help="character max speed (cm/s); excess = speed above it")
    ap.add_argument("--max-speed", type=float, default=None, help="pop threshold (cm/s), default 1.5 x --vmax")
    ap.add_argument("--settle-cm", type=float, default=1.0)
    ap.add_argument("--settle-max", type=float, default=2.0)
    ap.add_argument("--max-shift", type=float, default=0.6)
    ap.add_argument("--shift-step", type=float, default=0.01)
    ap.add_argument("--batch", help="only RunIds starting with this id (rb.Batch prints it)")
    ap.add_argument("--group", help="only rb.Plan groups with these letters (RunId _r<k><G>_), e.g. JT or S")
    ap.add_argument("--near-corr", type=float, default=0.1, help="window after a correction (s) for SpikeNearCorrPct/BigCorrPeakSpeed")
    ap.add_argument("--big-corr-cm", type=float, default=15.0, help="corrections at least this large count for BigCorrPeakSpeed")
    ap.add_argument("--min-travel", type=float, default=100.0, help="skip players that moved less than this on the server (cm)")
    args = ap.parse_args()

    folders = sorted({p.parent for root in args.roots for p in recording_path(root).rglob("server_samples.csv")})
    if args.batch:
        folders = [p for p in folders if p.parent.name.startswith(args.batch)]
    if args.group:
        folders = [p for p in folders if (run_info(p.parent.name)["Group"] or "") in args.group.upper()]
    if args.max_speed is None:
        args.max_speed = 1.5 * args.vmax
    if not folders:
        raise SystemExit("server_samples.csv not found under the given roots")
    out = args.out or Path(__file__).resolve().parents[3] / "Saved" / "Tasks" / task_id("rubberband-metrics")
    describe_task(out, "Rubberband B 지표", "원격 캐릭터 화면 움직임의 튐·끌려감·서버 차이를 조건별로 비교",
                  f"rubberband_metrics.py roots={[str(r) for r in args.roots]} pop_cm={args.pop_cm} max_speed={args.max_speed}",
                  ["summary.csv: 조건 x 클라 x 플레이어별 지표", "shift_curve.csv: 비교 시점을 당긴 거리별 평균 차이",
                   "report.md: 요약 표"])
    rows, curves = [], []
    for folder in folders:
        a, b = analyse_condition(folder, args)
        rows += a
        curves += b
    write_csv(out / "summary.csv", rows)
    write_csv(out / "shift_curve.csv", curves)
    views = "\n\n".join(matrix(rows, k, l) for k, l in [
        ("SpikePerMin", "튐/분: 화면 속도가 최대 이동 속도의 1.5배를 넘은 프레임 (낮을수록 좋음)"),
        ("ExcessCmPerMin", "연속 지표: 최대 이동 속도를 넘어 움직인 거리 cm/분 (문턱 없음, 낮을수록 좋음)"),
        ("PopEventsPerMin", "튐 사건/분 (연속된 튐 프레임을 한 번으로)"), ("PopEventMs", "튐 사건 하나의 길이 ms"),
        ("PopEventCm", "튐 사건 하나의 초과 이동 cm"),
        ("MeshCapsuleGapMean", "비용: 메시-캡슐(판정) 거리 평균 cm"), ("MeshCapsuleOver10Pct", "비용: 메시가 판정 위치에서 10cm 넘게 떨어진 시간 %"),
        ("GhostExcessCmPerMin", "같은 입력의 기본 Exp(고스트) 초과 이동 cm/분"),
        ("BigCorrPeakSpeedP95", "원인 확인: 15cm 이상 보정 직후 0.1s 안 화면 최대 속도 p95 cm/s (750 넘으면 튐)"),
        ("BigCorrPopPct", "원인 확인: 15cm 이상 보정 중 튐(750cm/s 초과)으로 이어진 비율 %"),
        ("SpikeNearCorrPct", "원인 확인: 튐 중 보정 직후 0.1s 안에 생긴 비율 %"),
        ("StopLagMs", "멈춤 반응 지연 ms: 서버에서 멈춘 뒤 화면이 멈출 때까지 (중앙값, 네트워크 지연 포함)"),
        ("PopPerMin", "참고: 서버 이동과 8cm 넘게 다른 프레임/분 (프레임 이동량과 비슷해 잡음이 큼)"), ("SettleMean", "보정 후 수렴 시간 s (끌려감)"),
        ("GapMean", "같은 시각 화면-서버 차이 cm"), ("BestShiftSec", "추정 지연 s (조건과 맞는지 확인)"),
        ("GapAfterShift", "지연 뺀 뒤 남는 차이 cm"), ("JerkP95", "Jerk p95 (부드러움, 낮을수록 좋음)"),
        ("JitterMean", "추정 지터 s (M1)"), ("SmoothLocationTime", "평균 스무딩 시간 s"),
        ("RateLimitedPct", "속도 제한이 걸린 프레임 %"), ("NoSmooth", "순간이동 횟수")])
    text = "# Rubberband B 지표\n\n" + views + "\n\n## 전체 행\n\n" + markdown(rows) + "\n"
    (out / "report.md").write_text(text, encoding="utf-8")
    print(views)
    print(f"\n-> {out}")


if __name__ == "__main__":
    main()
