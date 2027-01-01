"""Summarise one ordinary session with --play-log or one detailed trace.

Run python kit/frame_report.py --play-log to read the newest local play log.
The report contains only recognised timing and count fields. No paths,
controller names, shader text or program addresses are copied.

In a private replay harness set TP_GRID_BENCH, TP_GRID_PROFILE, TP_TIMELINE,
TP_SHADER_TIMING and TP_BENCH_LIVE_RESERVE to 1, plus TP_DETAIL_FIRST=4
for short runs. Capture game stderr. The normal launcher clears diagnostic
variables. The tool only reads logs and never starts a game.
Run python kit/frame_report.py game.err --start 1030 --end 1195
Use the same route and flip range for comparisons. Omit both bounds to see
loading gaps too. Present returns do not measure scanout or unique poses.
"""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import re


_LOCATION = "id stage menu_hz settings aa target "
_FIELDS = {
    "[tp-prep]": "loaded compiled ready failed ms",
    "[tp-pso]": "recipes ready ms aliases skipped failed unavailable",
    "[tp-gap]": _LOCATION + "gap_ms source_wait_ms display_work_ms present_ms",
    "[tp-slow]": _LOCATION + "fps source_hz peak_ms late_source display_work_ms present_ms vram_mib budget_mib",
}


def _read_fields(tokens, names):
    """Reject truncated or mixed log lines and never emit unknown keys."""
    row = {}
    for name, token in zip(names.split(), tokens, strict=True):
        key, _, value = token.partition("=")
        if name != key:
            raise ValueError("Unexpected field")
        if name == "late_source":
            if not re.fullmatch(r"[0-9]{1,10}/[0-9]{1,10}", value):
                raise ValueError("Expected two counts")
            row[name], row["frames"] = map(int, value.split("/"))
        elif re.fullmatch(r"[0-9]{1,10}(?:\.[0-9]{1,3})?", value):
            row[name] = float(value) if "." in value else int(value)
        else:
            raise ValueError("Expected a number")
    return row


def play_report(lines):
    """Keep the five largest gaps and five lowest rates in a long session."""
    gaps, slow = [], []
    result = dict(startup_shaders=None, startup_pipelines=None,
                  gap_reports=0, slowdown_reports=0, malformed_records=0,
                  largest_gaps=gaps, lowest_rates=slow,
                  last_gap=None, last_slowdown=None)
    for line in lines:
        if not line.startswith(("[tp-gap]", "[tp-slow]", "[tp-prep] loaded=", "[tp-pso] recipes=")):
            continue
        kind, *tokens = line.split()
        if kind not in _FIELDS:
            continue
        try:
            row = _read_fields(tokens, _FIELDS[kind])
        except ValueError:
            result["malformed_records"] += 1
            continue
        if kind == "[tp-prep]":
            result["startup_shaders"] = row
        elif kind == "[tp-pso]":
            result["startup_pipelines"] = row
        elif kind == "[tp-gap]":
            result["gap_reports"] += 1
            result["last_gap"] = row
            gaps.append(row)
            gaps.sort(key=lambda r: -r["gap_ms"])
            del gaps[5:]
        else:
            result["slowdown_reports"] += 1
            result["last_slowdown"] = row
            slow.append(row)
            slow.sort(key=lambda r: r["fps"])
            del slow[5:]
    return result


def newest_play_log(root):
    files = (f for f in root.glob("NP???????/run/*.err") if f.is_file()
             and re.fullmatch(r"[0-9]{8}-[0-9]{6}-[0-9]{3}", f.stem))
    path = max(files, key=lambda f: f.stat().st_mtime_ns, default=None)
    if path is None:
        raise ValueError("No local session found. Play once or specify a session log")
    return path


def report(lines, start=0, end=None, hz=None, target=60):
    if not 1 <= target <= 1000:
        raise ValueError("Expected a target between 1 and 1000 FPS")
    if start < 0 or (end is not None and end <= start):
        raise ValueError("Expected a nonempty range of nonnegative flip IDs")

    def selected(flip):
        return flip >= start and (end is None or flip < end)

    previous = None
    intervals = []
    cuts = set()
    hosts = {}
    shaders = Counter()
    timed = False
    failed = malformed = 0
    first = last = last_tick = None
    frequencies = set()
    if hz is not None:
        frequencies.add(hz)
    for line in lines:
        if not line.startswith(("[tp-output]", "[tp-guest]", "[tp-host]", "[tp-shader]")):
            continue
        fields = line.split()
        try:
            kind, flip = fields[0], int(fields[1])
            if kind == "[tp-guest]":
                frequencies.add(int(fields[3]))
            elif kind == "[tp-host]" and selected(flip):
                # A flip can span several host submissions. Keep the largest
                # wait and its paired drain, never an unrelated last sample.
                both = int(fields[5]), int(fields[6])
                hosts[flip] = max(hosts.get(flip, both), both)
            elif kind == "[tp-shader]":
                if len(fields) < 6:
                    raise ValueError("Incomplete shader event")
                timed = True
                if flip and selected(flip):
                    shaders[flip] += 1
            elif kind == "[tp-output]":
                mid, ready, due, prepared, submitted, returned, status = map(int, fields[2:])
                if not selected(flip) or status:
                    failed += int(selected(flip) and status != 0)
                    previous = None
                    cuts.add(len(intervals))
                    continue
                if last is not None and (flip < last or returned <= last_tick):
                    raise RuntimeError("Nonmonotonic output. Supply a single run")
                if first is None:
                    first = flip
                last, last_tick = flip, returned
                if previous is not None:
                    delta = returned-previous
                    intervals.append((delta, flip, returned-submitted))
                previous = returned
        except (IndexError, ValueError):
            malformed += 1
            if fields[0] == "[tp-output]":
                previous = None
                cuts.add(len(intervals))

    if len(frequencies) != 1 or min(frequencies) <= 0:
        raise ValueError("Missing or conflicting timer frequency. Supply the recorded QPC rate with --hz")
    if not intervals:
        raise ValueError("No consecutive successful Present calls in this range")
    hz = frequencies.pop()
    n = len(intervals)
    # The frequency can appear after the first few displays. Check streaks
    # in presentation order once it is known, before sorting for percentiles.
    over = longest = streak = 0
    for i, (delta, _, _) in enumerate(intervals):
        if i in cuts:
            streak = 0
        if 2*delta*target >= 3*hz:
            streak += 1
            over += 1
            longest = max(longest, streak)
        else:
            streak = 0
    intervals.sort()

    def ms(ticks):
        return round(1000*ticks/hz, 3)

    worst = []
    for delta, flip, present in reversed(intervals[-5:]):
        row = dict(flip=flip, interval_ms=ms(delta), present_ms=ms(present))
        if flip in hosts:
            wait, drain = hosts[flip]
            row.update(max_fifo_wait_ms=ms(wait), paired_drain_ms=ms(drain))
        if timed:
            row["shader_events_same_flip"] = shaders[flip]
        worst.append(row)
    return dict(first_flip=first, last_flip=last, intervals=n,
                fps=round(n*hz/sum(t[0] for t in intervals), 3),
                target_fps=target, long_intervals=over, longest_run=longest,
                p99_ms=ms(intervals[math.ceil(.99*n)-1][0]),
                non_ok_presents=failed, malformed_records=malformed,
                shader_events_after_flip_zero=sum(shaders.values()) if timed else None,
                longest_intervals=worst)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path, nargs="?")
    parser.add_argument("--play-log", action="store_true",
                        help="Read a normal session log, defaulting to the most recent one")
    parser.add_argument("--start", type=int, default=0, help="First flip to include")
    parser.add_argument("--end", type=int, help="First flip to exclude")
    parser.add_argument("--hz", type=int, help="QPC ticks per second if the trace lacks tp-guest")
    parser.add_argument("--target", type=int, default=60,
                        help="Count intervals at least 1.5 times this frame period (default 60 FPS)")
    args = parser.parse_args()
    try:
        if args.play_log:
            if args.start or args.end is not None or args.hz is not None or args.target != 60:
                parser.error("Trace filters require a diagnostic trace")
            log = args.log or newest_play_log(Path(__file__).resolve().parents[1]/".local")
        elif not args.log:
            parser.error("Supply a diagnostic trace or use --play-log")
        else:
            log = args.log
        with log.open(encoding="utf-8-sig", errors="replace") as stream:
            data = play_report(stream) if args.play_log else report(
                stream, args.start, args.end, args.hz, args.target)
            print(json.dumps(data, indent=2))
    except (ValueError, RuntimeError, OSError) as exc:
        parser.error("Could not read the session log" if args.play_log and isinstance(exc, OSError) else str(exc))
