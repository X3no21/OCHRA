#!/usr/bin/env python3
"""Collects the concurrent-overhead samples from a Prover built with sdkconfig.defaults.overhead.

Usage: python3 collect_overhead.py --enrollment <file> [--port /dev/ttyUSB0] [--samples 30]
"""
import argparse
import math
import re
import subprocess
import sys
import time
from pathlib import Path

import serial

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parents[1]
sys.path.insert(0, str(REPO_ROOT / "test" / "performance-sweep"))

from collect_timing_sweep import VERIFIER_BIN, VERIFIER_DIR, rebuild_verifier, reset_device, set_security_parameter  # noqa: E402

SAMPLE_RE = re.compile(rb"CSV_WORKLOAD,([01]),([\d.]+)")
DATA_CSV = HERE / "data.csv"
STATS_TXT = HERE / "stats.txt"


def mann_whitney_u(a: list[float], b: list[float]) -> tuple[float, float]:
    """Two-sided, normal approximation with tie correction."""
    pooled = sorted([(v, 0) for v in a] + [(v, 1) for v in b])
    ranks = [0.0] * len(pooled)
    i = 0
    tie_term = 0.0
    while i < len(pooled):
        j = i
        while j + 1 < len(pooled) and pooled[j + 1][0] == pooled[i][0]:
            j += 1
        average = (i + j) / 2 + 1
        for k in range(i, j + 1):
            ranks[k] = average
        size = j - i + 1
        tie_term += size ** 3 - size
        i = j + 1
    n1, n2 = len(a), len(b)
    r1 = sum(rank for rank, (_, group) in zip(ranks, pooled) if group == 0)
    u1 = r1 - n1 * (n1 + 1) / 2
    u = min(u1, n1 * n2 - u1)
    n = n1 + n2
    sigma = math.sqrt(n1 * n2 / 12 * ((n + 1) - tie_term / (n * (n - 1))))
    z = (u - n1 * n2 / 2) / sigma if sigma > 0 else 0.0
    p = math.erfc(abs(z) / math.sqrt(2))
    return u, p


def cohens_d(a: list[float], b: list[float]) -> float:
    def variance(x):
        m = sum(x) / len(x)
        return sum((v - m) ** 2 for v in x) / (len(x) - 1)
    pooled = math.sqrt(((len(a) - 1) * variance(a) + (len(b) - 1) * variance(b)) / (len(a) + len(b) - 2))
    return (sum(b) / len(b) - sum(a) / len(a)) / pooled if pooled > 0 else 0.0


def median(values: list[float]) -> float:
    ordered = sorted(values)
    middle = len(ordered) // 2
    return ordered[middle] if len(ordered) % 2 else (ordered[middle - 1] + ordered[middle]) / 2


def summarize(idle: list[float], attesting: list[float], security_parameter: int) -> str:
    """Writes stats.txt with the figures reported in the paper."""
    mean_idle, mean_att = sum(idle) / len(idle), sum(attesting) / len(attesting)
    median_idle, median_att = median(idle), median(attesting)
    u, p = mann_whitney_u(idle, attesting)
    pairs = len(idle) * len(attesting)
    return "\n".join([
        f"samples per condition: {len(idle)}",
        f"CRP ratio during the rounds: {security_parameter}%",
        f"median without attestation: {median_idle:.1f} ms",
        f"median with attestation:    {median_att:.1f} ms",
        f"median difference: {median_att - median_idle:.1f} ms ({100 * (median_att - median_idle) / median_idle:.1f}%)",
        f"mean without attestation: {mean_idle:.1f} ms (max {max(idle):.0f} ms)",
        f"mean with attestation:    {mean_att:.1f} ms (max {max(attesting):.0f} ms)",
        f"mean difference: {mean_att - mean_idle:.1f} ms ({100 * (mean_att - mean_idle) / mean_idle:.1f}%)",
        f"Mann-Whitney U = {u:.1f}, two-sided p = {p:.2e}",
        f"rank-biserial correlation = {1 - 2 * u / pairs:.2f} (slower under attestation in {100 * (1 - u / pairs):.0f}% of pairs)",
        f"Cohen's d = {cohens_d(idle, attesting):.2f}",
    ])


def collect(port: str, baud: int, enrollment: Path, samples: int, stall_s: float, deadline_s: float, log_path: Path) -> dict[int, list[float]]:
    """Reads the Prover's serial output until there are enough samples, restarting on stalls."""
    collected: dict[int, list[float]] = {0: [], 1: []}
    skipped = 0
    end = time.time() + deadline_s

    with open(log_path, "wb") as log:
        while min(len(v) for v in collected.values()) < samples:
            if time.time() > end:
                raise RuntimeError(f"deadline reached with {len(collected[0])} idle and {len(collected[1])} attesting samples")

            verifier_log = open(log_path.with_suffix(".verifier.log"), "ab")
            verifier = subprocess.Popen([str(VERIFIER_BIN), str(enrollment)], cwd=VERIFIER_DIR,
                                        stdout=verifier_log, stderr=subprocess.STDOUT)
            time.sleep(1.0)
            ser = serial.Serial(port, baud, timeout=0.2)
            reset_device(ser)

            buffer = b""
            last_data = time.time()
            try:
                while min(len(v) for v in collected.values()) < samples and time.time() < end:
                    chunk = ser.read(4096)
                    if chunk:
                        log.write(chunk)
                        buffer += chunk
                        last_data = time.time()
                        *lines, buffer = buffer.split(b"\n")
                        for line in lines:
                            if b"CSV_WORKLOAD_SKIPPED" in line:
                                skipped += 1
                                continue
                            match = SAMPLE_RE.search(line)
                            if match:
                                condition, value = int(match.group(1)), float(match.group(2))
                                if len(collected[condition]) < samples:
                                    collected[condition].append(value)
                                    label = "with attestation" if condition else "idle"
                                    print(f"  {label}: {len(collected[condition])}/{samples}  {value:.1f} ms", flush=True)
                    elif time.time() - last_data > stall_s:
                        print(f"  stalled (no output for {stall_s:.0f}s), restarting verifier and device", flush=True)
                        break
            finally:
                ser.close()
                verifier.terminate()
                try:
                    verifier.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    verifier.kill()
                verifier_log.close()

    print(f"  requests discarded for overlapping other protocol work: {skipped}")
    return collected


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--enrollment", required=True, type=Path)
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--samples", type=int, default=30, help="samples per condition (default 30, as in the paper)")
    parser.add_argument("--security-parameter", type=int, default=100)
    parser.add_argument("--stall-timeout", type=float, default=120.0)
    parser.add_argument("--deadline", type=float, default=3 * 3600.0)
    args = parser.parse_args()

    set_security_parameter(args.security_parameter)
    rebuild_verifier()

    collected = collect(args.port, args.baud, args.enrollment.resolve(), args.samples,
                        args.stall_timeout, args.deadline, HERE / "overhead_serial.log")
    idle, attesting = collected[0], collected[1]

    with open(DATA_CSV, "w") as handle:
        handle.write("executionTimeWithoutAttestation,executionTimeWithAttestation\n")
        for without, with_ in zip(idle, attesting):
            handle.write(f"{without:.3f},{with_:.3f}\n")

    report = summarize(idle, attesting, args.security_parameter)
    STATS_TXT.write_text(report + "\n")
    print("\n" + report)
    print(f"\nwrote {DATA_CSV} and {STATS_TXT}")


if __name__ == "__main__":
    main()
