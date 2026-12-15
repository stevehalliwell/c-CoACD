#!/usr/bin/env python3
"""Measure pair-gate call sizes and replay exact scores in clean builds.

Build score-gate-replay with --release=fast. Optionally compare with a saved
baseline executable that supports the same replay format. Collect inputs with
-Dprofile-score-gates=true and COACD_SCORE_GATE_CAPTURE.
Captures and replay inputs contain real hull coordinates: keep them under build/.
"""
import argparse
from collections import Counter, defaultdict
import csv
import json
import math
import mmap
from pathlib import Path
import random
import statistics
import struct
import subprocess
import sys

HEADER = struct.Struct("<QQd")
POINT = struct.Struct("<ddd")
BOUNDS = (16, 32, 64, 128, 256, 512, 1024, 4096, 16384)


def read_records(path):
    with path.open("rb") as stream:
        if path.stat().st_size == 0:
            raise ValueError(f"empty capture: {path}")
        with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
            offset = 0
            while offset < len(data):
                a, b, distance = HEADER.unpack_from(data, offset)
                end = offset + HEADER.size + (a + b) * POINT.size
                if end > len(data) or not math.isfinite(distance) or distance < 0:
                    raise ValueError(f"invalid record at byte {offset}: {path}")
                yield a, b, distance, data, offset, end
                offset = end


def percentiles(counts):
    targets = [math.ceil(sum(counts.values()) * p / 100) for p in (50, 90, 95, 99, 100)]
    output = {}
    running = 0
    for value, count in sorted(counts.items()):
        running += count
        for p, target in zip((50, 90, 95, 99, 100), targets):
            if running >= target:
                output.setdefault(str(p), value)
    return output


def summarize(pairs, zero):
    bigger, smaller, products = Counter(), Counter(), Counter()
    for (a, b), count in pairs.items():
        bigger[max(a, b)] += count
        smaller[min(a, b)] += count
        products[a * b] += count
    largest = sorted(pairs, key=lambda pair: pair[0] * pair[1], reverse=True)[:5]
    return {"calls": sum(pairs.values()), "zero_distance": zero,
            "smaller_side": percentiles(smaller), "larger_side": percentiles(bigger),
            "vertices_multiplied": percentiles(products),
            "max_side_over": {limit: sum(n for size, n in bigger.items() if size > limit)
                              for limit in BOUNDS[:-1]},
            "most_frequent_pairs": pairs.most_common(8),
            "largest_products": [(a, b, pairs[a, b]) for a, b in largest]}


def shell(count, center, tip):
    yield POINT.pack(center + tip, 0, 0)
    for i in range(1, count):
        z = 1 - (2 * i - 1) / (count - 1)
        radius = math.sqrt(1 - z * z)
        angle = i * 2.399963229728653 + center
        yield POINT.pack(center + radius * math.cos(angle), radius * math.sin(angle), z)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True, help="Current score-gate-replay executable")
    parser.add_argument("--baseline-exe", type=Path, help="Optional saved baseline replay executable")
    parser.add_argument("--out", type=Path, required=True, help="New directory for the local report and replay subsets")
    parser.add_argument("--rounds", type=int, default=6, help="Serial interleaved timing rounds (default: 6)")
    parser.add_argument("capture", nargs="+", type=Path, help="One capture per cold solver fixture")
    args = parser.parse_args()
    if not 2 <= args.rounds <= 20:
        parser.error("--rounds must be in [2, 20]")
    if len({path.stem for path in args.capture}) != len(args.capture):
        parser.error("capture filenames must have unique stems")
    binaries = {"baseline": args.baseline_exe.resolve()} if args.baseline_exe else {}
    binaries["current"] = args.exe.resolve()
    order = tuple(binaries)
    for path in [*args.capture, *binaries.values()]:
        if not path.is_file():
            parser.error(f"missing input: {path}")
    args.out.mkdir(parents=True, exist_ok=False)
    rng = random.Random(93989)
    groups = defaultdict(list)
    counts = Counter()
    combined = Counter()
    zeros = 0
    report = {"captures": {}, "groups": [], "timing_order": []}
    for path in args.capture:
        pairs, zero = Counter(), 0
        for a, b, distance, data, offset, end in read_records(path):
            pairs[a, b] += 1
            zero += distance == 0
            size = max(a, b)
            if size > BOUNDS[-1]:
                continue  # Still count it, but outside the replay's point budget.
            bucket = next(limit for limit in BOUNDS if size <= limit)
            split = "all" if bucket <= 64 else ("short-side" if min(a, b) <= 32 else "both-large")
            key = (bucket, split, "zero" if distance == 0 else "nonzero")
            counts[key] += 1
            picks = groups[key]
            slot = len(picks) if len(picks) < 12 else rng.randrange(counts[key])
            if slot < 12:
                record = (a, b, path.stem, data[offset:end])
                if slot == len(picks):
                    picks.append(record)
                else:
                    picks[slot] = record
        report["captures"][path.stem] = summarize(pairs, zero)
        combined.update(pairs)
        zeros += zero
    report["aggregate"] = summarize(combined, zeros)

    files = []
    def add_group(name, records, **metadata):
        fixture = (args.out / (name + ".bin")).resolve()
        with fixture.open("xb") as out:
            for record in records:
                out.write(record)
        files.append(str(fixture))
        report["groups"].append({"name": name, **metadata, "timing": {backend: [] for backend in order}})

    sizes = (8, 16, 32, 64, 96, 128, 192, 256, 512, 1024, 2048, 4096)
    asymmetric = ((16, 256), (256, 16), (32, 1024), (1024, 32))
    for a, b in [*((size, size) for size in sizes), *asymmetric]:
        raw = HEADER.pack(a, b, 1) + b"".join(shell(a, 0, 1)) + b"".join(shell(b, 3, -1))
        add_group(f"synthetic-{a}x{b}", [raw], sizes=[(a, b)])
    for key, entries in sorted(groups.items()):
        limit, balance, zero = key
        add_group(f"actual-up-to-{limit}-{balance}-{zero}", (entry[3] for entry in entries),
                  matching_calls=counts[key], sizes=[entry[:2] for entry in entries],
                  sources=Counter(entry[2] for entry in entries))
    for i in range(args.rounds):
        backends = order if i % 2 == 0 else order[::-1]
        report["timing_order"].append(backends)
        for backend in backends:
            result = subprocess.run([str(binaries[backend]), *files], check=False, capture_output=True,
                                    encoding="utf-8", timeout=240)
            (args.out / f"{backend}-{i + 1}.tsv").write_text(result.stdout, encoding="utf-8")
            (args.out / f"{backend}-{i + 1}.log").write_text(result.stderr, encoding="utf-8")
            if result.returncode:
                raise RuntimeError(f"{backend} replay failed: {result.stderr.strip()}")
            rows = list(csv.DictReader(result.stdout.splitlines(), delimiter="\t"))
            if [int(row["group"]) for row in rows] != list(range(1, len(files) + 1)):
                raise RuntimeError(f"{backend} did not replay all groups in order")
            for group, row in zip(report["groups"], rows):
                group["timing"][backend].append(float(row["median_ns"]))
    if args.baseline_exe:
        for group in report["groups"]:
            baseline = group["timing"]["baseline"]
            current = group["timing"]["current"]
            group["current_over_baseline"] = statistics.median(x / y for x, y in zip(current, baseline))
            group["baseline_faster_rounds"] = sum(x > y for x, y in zip(current, baseline))
    (args.out / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(args.out / "summary.json")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, struct.error, subprocess.TimeoutExpired) as error:
        sys.exit(str(error))
