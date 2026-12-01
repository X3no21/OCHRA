#!/usr/bin/env python3
"""Collects attestation timings from the real Prover across a sweep of security parameters.

The Prover must already be flashed for the memory configuration, and the Verifier's partition.bin
must match that image (see hardware-serial-tools/chunked_read_flash.sh). For each value the script
patches and rebuilds the Verifier, resets the board and reads CSV_TIMING lines, restarting both
sides if the output stalls.

Usage: python3 collect_timing_sweep.py <memory-label> [--rounds 30] [--security-parameters 25,50,75,100]
"""
import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

import serial

REPO_ROOT = Path(__file__).resolve().parents[2]
VERIFIER_DIR = REPO_ROOT / "complete-attestation" / "tcp" / "verifier"
MAIN_C = VERIFIER_DIR / "src" / "main.c"
VERIFIER_BIN = VERIFIER_DIR / "bin" / "verifier"
ENROLLMENT_FILE = None  # set from --enrollment
TEST_ROOT = REPO_ROOT / "test"

CSV_LINE_RE = re.compile(rb"CSV_TIMING,(\d+),([\d.]+),([\d.]+)")
# verdicts come from the Verifier's log: the Prover prints its timing before the Verifier decides
VERDICT_LINE_RE = re.compile(r"^VERDICT,(\d+),(intact|not_intact|error)(?:,(\d),(\d))?$", re.MULTILINE)
# wait for the verdicts after the last timing
VERDICT_WAIT_S = 120.0
LITERAL_RE = re.compile(r"(attestation_parameters\.security_parameter = )\d+(;)")


def set_security_parameter(value: int) -> None:
    """Patches the security parameter in the Verifier's main.c."""
    text = MAIN_C.read_text()
    new_text, n = LITERAL_RE.subn(rf"\g<1>{value}\g<2>", text)
    if n != 1:
        raise RuntimeError(f"Expected exactly 1 substitution in {MAIN_C}, got {n}")
    MAIN_C.write_text(new_text)


def make_arguments() -> list[str]:
    """Adds the Homebrew OpenSSL paths on macOS."""
    if sys.platform != "darwin":
        return []
    cflags = subprocess.run(["pkg-config", "--cflags", "openssl"], capture_output=True, text=True).stdout.strip()
    libs = subprocess.run(["pkg-config", "--libs", "openssl"], capture_output=True, text=True).stdout.strip()
    return [f"CFLAGS=-Wall -Iinc {cflags}", f"LIBS=-lm {libs}"]


def rebuild_verifier() -> None:
    result = subprocess.run(["make", *make_arguments()], cwd=VERIFIER_DIR, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"make failed:\n{result.stdout}\n{result.stderr}")


def reset_device(ser: serial.Serial) -> None:
    """Resets the board through RTS."""
    ser.dtr = False
    ser.rts = True
    time.sleep(0.1)
    ser.rts = False
    time.sleep(0.1)


def read_verdicts(log_path: Path, offset: int) -> list[tuple[int, str]]:
    """Verdicts the Verifier logged after offset."""
    with open(log_path, "rb") as f:
        f.seek(offset)
        text = f.read().decode(errors="replace")
    return [(int(m.group(1)), m.group(2)) for m in VERDICT_LINE_RE.finditer(text)]


def wait_for_verdicts(log_path: Path, offset: int, expected: int, timeout_s: float) -> None:
    """Waits until at least expected verdicts are logged after offset."""
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if len(read_verdicts(log_path, offset)) >= expected:
            return
        time.sleep(0.5)
    print(f"  WARNING: the Verifier logged {len(read_verdicts(log_path, offset))} of {expected} "
          f"verdicts within {timeout_s:.0f}s", flush=True)


def run_segment(port: str, baud: int, security_parameter: int, rounds_per_value: int,
                 stall_timeout_s: float, log_path: Path, rows: list[tuple[int, float, float]],
                 overall_deadline: float, verdicts: list[tuple[int, str]]) -> None:
    """One Verifier + device run; restarted by the caller if it stalls."""
    log_offset = log_path.stat().st_size if log_path.exists() else 0
    rows_at_start = len(rows)
    verifier_log = open(log_path, "ab")
    verifier_proc = subprocess.Popen(
        [str(VERIFIER_BIN), str(ENROLLMENT_FILE)], cwd=VERIFIER_DIR, stdout=verifier_log, stderr=subprocess.STDOUT
    )
    time.sleep(1.0)

    ser = serial.Serial(port, baud, timeout=0.5)
    reset_device(ser)

    buf = b""
    last_progress = time.time()
    try:
        while time.time() < overall_deadline and len(rows) < rounds_per_value:
            if time.time() - last_progress > stall_timeout_s:
                print(f"  [{security_parameter}] stalled (no data for {stall_timeout_s:.0f}s), "
                      f"restarting verifier+device...", flush=True)
                return
            data = ser.read(4096)
            if not data:
                continue
            buf += data
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                m = CSV_LINE_RE.search(line)
                if m:
                    sp, process_ms, run_ms = int(m.group(1)), float(m.group(2)), float(m.group(3))
                    if sp == security_parameter:
                        rows.append((sp, process_ms, run_ms))
                        last_progress = time.time()
                        print(f"  [{security_parameter}] round {len(rows)}/{rounds_per_value}: "
                              f"process={process_ms:.3f}ms run={run_ms:.3f}ms", flush=True)
    finally:
        ser.close()
        wait_for_verdicts(log_path, log_offset, len(rows) - rows_at_start, VERDICT_WAIT_S)
        verifier_proc.terminate()
        try:
            verifier_proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            verifier_proc.kill()
        verifier_log.close()
        verdicts.extend(read_verdicts(log_path, log_offset)[:len(rows) - rows_at_start])


def collect_for_value(port: str, baud: int, security_parameter: int, rounds_per_value: int,
                       seconds_per_round_budget: float, stall_timeout_s: float,
                       log_path: Path) -> tuple[list[tuple[int, float, float]], list[tuple[int, str]]]:
    """Collects the rounds for one security parameter."""
    set_security_parameter(security_parameter)
    rebuild_verifier()

    rows: list[tuple[int, float, float]] = []
    verdicts: list[tuple[int, str]] = []
    overall_deadline = time.time() + seconds_per_round_budget * rounds_per_value

    while len(rows) < rounds_per_value and time.time() < overall_deadline:
        run_segment(port, baud, security_parameter, rounds_per_value, stall_timeout_s,
                    log_path, rows, overall_deadline, verdicts)

    if len(rows) < rounds_per_value:
        print(f"  WARNING: only collected {len(rows)}/{rounds_per_value} rows for "
              f"security_parameter={security_parameter} before the overall time budget ran out",
              flush=True)

    return rows, verdicts


def start_csv(path: Path, value_col: str) -> None:
    """Truncates the file and writes the header."""
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w") as f:
        f.write(f"securityParameter,{value_col}\n")


def append_csv(path: Path, rows: list[tuple[int, float, float]], col_index: int) -> None:
    with open(path, "a") as f:
        for row in rows:
            f.write(f"{row[0]},{row[col_index]}\n")


def append_verdicts(path: Path, verdicts: list[tuple[int, str]]) -> None:
    with open(path, "a") as f:
        for sp, verdict in verdicts:
            f.write(f"{sp},{verdict}\n")


def main() -> None:
    global ENROLLMENT_FILE
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("memory_label", help='e.g. "1-mb-memory", "1.5-mb-memory", "2-mb-memory"')
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--enrollment", required=True,
                        help="enrollment file extracted from the device's serial dump "
                             "(hardware-serial-tools/provision_from_serial_log.py); the Verifier "
                             "is provisioned from it instead of over the network")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--rounds", type=int, default=30, help="Rounds to collect per security_parameter value")
    parser.add_argument("--security-parameters", default="25,50,75,100",
                         help="Comma-separated list of security_parameter values to sweep")
    parser.add_argument("--seconds-per-round-budget", type=float, default=110.0,
                         help="Per-round time budget multiplier (rounds x this = deadline per value); "
                              "generous to leave room for stall-triggered segment restarts")
    parser.add_argument("--stall-timeout", type=float, default=90.0,
                         help="Seconds with no new CSV_TIMING line before a segment is considered stalled")
    args = parser.parse_args()
    ENROLLMENT_FILE = Path(args.enrollment).resolve()

    security_parameters = [int(x) for x in args.security_parameters.split(",")]
    process_csv = TEST_ROOT / "attestation-process-duration" / args.memory_label / "data.csv"
    run_csv = TEST_ROOT / "run-attestation-duration" / args.memory_label / "data.csv"
    log_dir = TEST_ROOT / "performance-sweep" / "logs"
    log_dir.mkdir(parents=True, exist_ok=True)

    verdict_csv = TEST_ROOT / "performance-sweep" / "verdicts" / f"{args.memory_label}.csv"

    start_csv(process_csv, "attestationProcessDuration")
    start_csv(run_csv, "runAttestationDuration")
    start_csv(verdict_csv, "verdict")

    for stale_log in log_dir.glob(f"{args.memory_label}_sp*.log"):
        stale_log.unlink()

    for sp in security_parameters:
        print(f"=== security_parameter={sp} ({args.memory_label}) ===", flush=True)
        rows, verdicts = collect_for_value(args.port, args.baud, sp, args.rounds,
                                            args.seconds_per_round_budget, args.stall_timeout,
                                            log_dir / f"{args.memory_label}_sp{sp}.log")
        append_csv(process_csv, rows, 1)
        append_csv(run_csv, rows, 2)
        append_verdicts(verdict_csv, verdicts)
        intact = sum(1 for _, v in verdicts if v == "intact")
        print(f"  saved {len(rows)} rows to {process_csv} and {run_csv}", flush=True)
        print(f"  verdicts: {intact} intact out of {len(verdicts)} logged, for {len(rows)} timed rounds",
              flush=True)

    print("SWEEP DONE", flush=True)


if __name__ == "__main__":
    main()
