"""Untampered, memory-tampering and roving-malware experiments at every CRP_ratio of the accuracy sweep."""
import warnings

warnings.filterwarnings("ignore")
import csv
import os

from experiments import (
    new_untampered_provers_test,
    new_tampered_memory_test,
    new_malware_test,
)

CRP_RATIOS = [10, 20, 30, 40, 50, 60, 70, 80, 90, 100]

# expected verdict per scenario (0 accepted, 2 static attestation failed)
SCENARIOS = [
    ("untampered", new_untampered_provers_test, 0),
    ("tampered_memory", new_tampered_memory_test, 2),
    ("relocating_malware", new_malware_test, 2),
]

RESULTS_DIR = os.path.join(os.path.dirname(__file__), "results")
os.makedirs(RESULTS_DIR, exist_ok=True)
OUT_CSV = os.path.join(RESULTS_DIR, "crp_ratio_sweep.csv")


def main() -> None:
    rows = []
    for name, experiment, expected in SCENARIOS:
        for crp_ratio in CRP_RATIOS:
            results = experiment(sec_param=crp_ratio)
            correct = sum(1 for r in results if r == expected)
            rows.append({
                "scenario": name,
                "crp_ratio": crp_ratio,
                "n": len(results),
                "correct": correct,
                "pct_correct": 100 * correct / len(results),
            })
            print(f"  {name:20s} crp_ratio={crp_ratio:3d}%  "
                  f"{correct}/{len(results)} ({100 * correct / len(results):.1f}%)", flush=True)

    with open(OUT_CSV, "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    print(f"\nSaved {len(rows)} rows to {OUT_CSV}")


if __name__ == "__main__":
    main()
