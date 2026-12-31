"""Summarize completed BHD_PROFILE=1 captures. Run from the project root.

    python3 tools/benchmark.py bhd-frames.csv
    python3 tools/benchmark.py Stock=run1 Vulkan=run2 --warmup 200 --limit 1200

Skip menus and loading, then discard the first 200 gameplay frames per run.
Times are milliseconds. P95 and P99 use nearest rank. GPU timings come from
bhd-gpu.csv beside the frame log and match the selected frame IDs only.
"""

import argparse
import csv
import math
from pathlib import Path
from statistics import median


def samples(path, kind):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for line, row in enumerate(csv.reader(stream), 1):
            if not row or row[0] != kind:
                continue
            try:
                frame, elapsed = int(row[1]), float(row[2])
                if frame < 0 or elapsed < 0 or not math.isfinite(elapsed):
                    raise ValueError
                if kind == "frame" and (int(row[4]) != 1 or int(row[3]) <= 24):
                    continue
            except (IndexError, ValueError):
                raise ValueError(f"{path} line {line} has invalid {kind} data") from None
            yield frame, elapsed


def capture(path, warmup=200, limit=None):
    if path.is_dir():
        path = path / "bhd-frames.csv"
    frames = {}
    for i, (frame, elapsed) in enumerate(samples(path, "frame")):
        if i < warmup:
            continue
        if frame in frames:
            raise ValueError(f"{path} repeats frame {frame}. Use one capture per file.")
        frames[frame] = elapsed
        if len(frames) == limit:
            break
    if not frames:
        raise ValueError(f"{path} has no gameplay samples after warmup")
    gpu = path.with_name("bhd-gpu.csv")
    timings = [ms for frame, ms in samples(gpu, "gpu") if frame in frames] if gpu.exists() else []
    return list(frames.values()), timings


def summary(times):
    if not times:
        return "unavailable"
    ordered = sorted(times)
    count = len(ordered)
    p95 = ordered[math.ceil(count * .95) - 1]
    p99 = ordered[math.ceil(count * .99) - 1]
    stalls = sum(t > 16.67 for t in ordered)
    return (f"n={count}  median={median(ordered):.3f}  p95={p95:.3f}  "
            f"p99={p99:.3f}  >16.67ms={stalls}")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("runs", nargs="+", metavar="[LABEL=]PATH")
    parser.add_argument("--warmup", type=int, default=200)
    parser.add_argument("--limit", type=int)
    args = parser.parse_args(argv)
    if args.warmup < 0 or (args.limit is not None and args.limit < 1):
        parser.error("warmup must be nonnegative and limit must be positive")
    for run in args.runs:
        label, _, location = run.rpartition("=")
        try:
            frame, gpu = capture(Path(location), args.warmup, args.limit)
        except (OSError, ValueError) as err:
            parser.error(str(err))
        print(f"{label or location}  frame ms  {summary(frame)}")
        print(f"{label or location}  GPU ms    {summary(gpu)}")


if __name__ == "__main__":
    main()
