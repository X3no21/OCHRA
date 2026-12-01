#!/usr/bin/env python3
"""Prints the per-CRP-ratio medians quoted in the paper.

Usage: python3 summarize_timings.py
"""
from pathlib import Path
from statistics import median, mean, stdev
import csv

TEST_ROOT = Path(__file__).resolve().parents[1]
CONFIGS = ["1-mb-memory", "1.5-mb-memory", "2-mb-memory"]
QUANTITIES = [
    ("attestation-process-duration", "attestationProcessDuration"),
    ("run-attestation-duration", "runAttestationDuration"),
]


def load(path: Path, column: str) -> dict[int, list[float]]:
    by_parameter: dict[int, list[float]] = {}
    with open(path) as handle:
        for row in csv.DictReader(handle):
            by_parameter.setdefault(int(row["securityParameter"]), []).append(float(row[column]))
    return by_parameter


def main() -> None:
    for folder, column in QUANTITIES:
        print(f"=== {column} ===")
        for config in CONFIGS:
            path = TEST_ROOT / folder / config / "data.csv"
            if not path.exists():
                print(f"  {config}: missing")
                continue
            by_parameter = load(path, column)
            medians = {k: median(v) for k, v in sorted(by_parameter.items())}
            print(f"  {config}: n={sum(len(v) for v in by_parameter.values())}")
            for k, v in sorted(by_parameter.items()):
                spread = f" sd={stdev(v):7.1f}" if len(v) > 1 else ""
                print(f"    crp={k:3d}%  n={len(v):3d}  median={medians[k]:8.1f} ms"
                      f"  mean={mean(v):8.1f} ms{spread}")
            low, high = min(medians.values()), max(medians.values())
            print(f"    -> median range {low / 1000:.2f}-{high / 1000:.2f} s")
        print()

    print("=== verdicts ===")
    total_intact = total_logged = 0
    for config in CONFIGS:
        path = TEST_ROOT / "performance-sweep" / "verdicts" / f"{config}.csv"
        if not path.exists():
            print(f"  {config}: missing")
            continue
        with open(path) as handle:
            verdicts = [row["verdict"] for row in csv.DictReader(handle)]
        intact = sum(1 for v in verdicts if v == "intact")
        total_intact += intact
        total_logged += len(verdicts)
        print(f"  {config}: {intact} intact out of {len(verdicts)} logged")
    print(f"  total: {total_intact} intact out of {total_logged} logged")


if __name__ == "__main__":
    main()
