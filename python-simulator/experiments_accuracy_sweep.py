import warnings
warnings.filterwarnings("ignore")
import csv
import os
import numpy.random as random
from device_simulation import Prover, Verifier
from system_simulation import Memory, PUF

#raw data for the tampered-PUF figures, by crp_ratio and by response size

MEM_EXP = 10
N_PER_CELL = 300
CRP_RATIOS = [10, 20, 30, 40, 50, 60, 70, 80, 90, 100]
RESPONSE_SIZES = [8, 16, 24, 32, 40, 48, 56, 64]
BASE_SEED = 500000

RESULTS_DIR = os.path.join(os.path.dirname(__file__), 'results')
os.makedirs(RESULTS_DIR, exist_ok=True)
OUT_CSV = os.path.join(RESULTS_DIR, 'tampered_puf_sweep.csv')


def run_cell(crp_ratio, response_size, seed0):
    """One point of the CRP_ratio x response size grid."""
    provers = []
    for i in range(N_PER_CELL):
        seed = seed0 + i
        mem = Memory(seed=seed, size=2 ** MEM_EXP)
        puf = PUF(seed=seed, bit_size=response_size)
        provers.append(Prover(seed=seed, memory=mem, puf=puf))
    verifier = Verifier(provers)
    for p in verifier.list_of_provers:
        p.tamper_with_puf()
    results = verifier.run_attestation(sec_param=crp_ratio, verbose=False)
    detected = sum(1 for r in results if r == 1)
    mislabeled_aged = sum(1 for r in results if r == 4)
    mislabeled_untampered = sum(1 for r in results if r == 0)
    return detected, mislabeled_aged, mislabeled_untampered


def main():
    rows = []
    seed_counter = BASE_SEED
    for crp_ratio in CRP_RATIOS:
        for response_size in RESPONSE_SIZES:
            detected, aged, untampered = run_cell(crp_ratio, response_size, seed_counter)
            seed_counter += N_PER_CELL
            rows.append({
                'crp_ratio': crp_ratio,
                'response_size': response_size,
                'n': N_PER_CELL,
                'detected': detected,
                'mislabeled_as_aged': aged,
                'mislabeled_as_untampered': untampered,
                'pct_mislabeled_as_aged': 100 * aged / N_PER_CELL,
                'pct_mislabeled_as_untampered': 100 * untampered / N_PER_CELL,
            })
            print(f"crp_ratio={crp_ratio:4d} response_size={response_size:3d} "
                  f"detected={detected}/{N_PER_CELL} aged={aged} untampered={untampered}")

    with open(OUT_CSV, 'w', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)
    print(f"\nSaved {len(rows)} rows to {OUT_CSV}")


if __name__ == '__main__':
    main()
