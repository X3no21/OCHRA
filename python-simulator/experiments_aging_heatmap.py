import warnings
warnings.filterwarnings("ignore")
import csv
import os
from device_simulation import Prover, Verifier
from system_simulation import Memory, PUF

#raw data for the aging map (1000 PUFs, snapshotted at several cycles)

MEM_EXP = 10
N_PROVERS = 1000
ITERATIONS_TO_SNAPSHOT = [1, 4, 7, 9, 10]
BASE_SEED = 900000

RESULTS_DIR = os.path.join(os.path.dirname(__file__), 'results')
os.makedirs(RESULTS_DIR, exist_ok=True)
OUT_CSV = os.path.join(RESULTS_DIR, 'aging_heatmap.csv')


def main():
    provers = []
    for i in range(N_PROVERS):
        seed = BASE_SEED + i
        mem = Memory(seed=seed, size=2 ** MEM_EXP)
        puf = PUF(seed=seed)
        provers.append(Prover(seed=seed, memory=mem, puf=puf))
    verifier = Verifier(provers)

    snapshots = {}
    for it in range(1, max(ITERATIONS_TO_SNAPSHOT) + 1):
        for p in verifier.list_of_provers:
            p.puf.simulate_ageing()
        results = verifier.run_attestation(sec_param=100, verbose=False)
        if it in ITERATIONS_TO_SNAPSHOT:
            snapshots[it] = results
            print(f"iteration {it}: OK={results.count(0)} AGED={results.count(4)} TAMPERED={results.count(1)}")

    with open(OUT_CSV, 'w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['iteration', 'prover_index', 'result'])
        for it, results in snapshots.items():
            for idx, r in enumerate(results):
                writer.writerow([it, idx, r])

    print(f"\nSaved snapshots for iterations {ITERATIONS_TO_SNAPSHOT} to {OUT_CSV}")


if __name__ == '__main__':
    main()
