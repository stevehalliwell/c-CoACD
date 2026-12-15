"""Run the opt-in CoACD hull replacement smoke matrix. See --help."""

import argparse
import itertools
import json
from pathlib import Path
import subprocess
import sys

BACKENDS = ("baseline", "box3d", "qhull", "convhull")
CONTROLS = ("cube", "l-prism", "torus")


def probe(bench, trial, final, timeout, output):
    stem = f"{trial}--{final}"
    command = [str(bench), "--cold-only", "--repeat", "1", "--hull-smoke",
               "--trial-hull", trial, "--final-hull", final]
    with (output / f"{stem}.tsv").open("xb") as stdout, (output / f"{stem}.log").open("xb") as stderr:
        try:
            status = subprocess.run(command, stdout=stdout, stderr=stderr, timeout=timeout).returncode
        except subprocess.TimeoutExpired:
            status = None
    reports, checks, errors = {}, {}, []
    for line in (output / f"{stem}.tsv").read_text(encoding="utf-8").splitlines():
        row = line.split("\t")
        if row[0] == "case" and len(row) == 13:
            reports[row[1]] = {"input": row[2], "output": row[3], "hulls": int(row[4]), "vertices": int(row[5]),
                               "missed_rms": float(row[7]), "missed_p95": float(row[8]), "excess_rms": float(row[9]),
                               "excess_p95": float(row[10]), "probes": row[11], "grade": row[12]}
        elif row[0] == "hull-smoke" and len(row) == 7:
            checks[row[1]] = {"trial_attempts": int(row[2]), "trial_declined": int(row[3]),
                              "final_attempts": int(row[4]), "final_declined": int(row[5]), "geometry": row[6]}
        elif row[0] == "error" and len(row) == 3:
            errors.append({"case": row[1], "message": row[2]})
    cases = [{"case": name, **reports.get(name, {}), **checks.get(name, {})} for name in CONTROLS]
    passed = status == 0 and all(c.get("geometry") == "pass" and c.get("grade") == "baseline" for c in cases)
    return {"trial": trial, "final": final, "command": command, "exit": status,
            "status": "pass" if passed else "timeout" if status is None else "fail",
            "cases": cases, "errors": errors, "report": f"{stem}.tsv", "log": f"{stem}.log"}


def main():
    parser = argparse.ArgumentParser(description=__doc__, epilog="JSON summary on stdout. Each cell may fail independently.")
    parser.add_argument("bench", type=Path, help="ReleaseFast coacd-bench executable built with -Dexperimental-hulls=true")
    parser.add_argument("output", type=Path, help="new directory for TSV, logs and matrix.json")
    parser.add_argument("--timeout", type=int, default=30, help="seconds per cell (default: 30)")
    args = parser.parse_args()
    if not args.bench.is_file() or not 1 <= args.timeout <= 600:
        parser.error("bench must be an existing file and timeout must be 1..600")
    if args.output.exists():
        parser.error("output directory must not exist")
    bench = args.bench.resolve()
    help_run = subprocess.run([str(bench), "--help"], capture_output=True, text=True, encoding="utf-8", timeout=10)
    if help_run.returncode or "--hull-smoke" not in help_run.stdout:
        parser.error("bench does not support --hull-smoke")
    args.output.mkdir(parents=True)
    pairs = []
    for trial, final in itertools.product(BACKENDS, repeat=2):
        cell = probe(bench, trial, final, args.timeout, args.output)
        pairs.append(cell)
        print(f"{trial} / {final}: {cell['status']}", file=sys.stderr, flush=True)
    baseline = {c["case"]: c for c in pairs[0]["cases"]}
    for cell in pairs:
        for case in cell["cases"]:
            ref = baseline[case["case"]]
            if "input" in case and case["input"] == ref.get("input"):
                case["ordered"] = "exact" if case["output"] == ref["output"] else "changed"
    result = {"protocol": "coacd-hull-smoke-v1", "timeout_s": args.timeout, "pairs": pairs}
    text = json.dumps(result, indent=2, allow_nan=False)
    with (args.output / "matrix.json").open("x", encoding="utf-8") as handle:
        handle.write(text + "\n")
    print(text)
    return 0 if pairs[0]["status"] == "pass" else 1


if __name__ == "__main__":
    sys.exit(main())
