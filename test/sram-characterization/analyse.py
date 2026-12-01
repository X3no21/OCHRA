"""Per-cell noise of the unfiltered SRAM start-up pattern.

Usage: python3 analyse.py <directory containing boots/boot_*.log>
"""
import glob
import os
import re
import sys
from collections import Counter

BEGIN, END = "===SRAM_BEGIN===", "===SRAM_END==="


def read_boot(path):
    """Bits of one dump, or None if the capture is unusable."""
    text = open(path, errors="replace").read()
    if BEGIN not in text or END not in text:
        return None
    body = text.split(BEGIN, 1)[1].split(END, 1)[0]
    if "reset_reason=1" not in body:
        return None
    words = []
    for line in body.splitlines():
        line = line.strip()
        if re.fullmatch(r"[0-9a-f]{8,}", line):
            words += [int(line[i:i + 8], 16) for i in range(0, len(line), 8)]
    bits = []
    for word in words:
        bits += [(word >> i) & 1 for i in range(32)]
    return bits


def main():
    root = sys.argv[1]
    boots = []
    for path in sorted(glob.glob(os.path.join(root, "boots", "boot_*.log")),
                       key=lambda p: int(re.search(r"boot_(\d+)", p).group(1))):
        bits = read_boot(path)
        if bits:
            boots.append(bits)

    n_cells = min(len(b) for b in boots)
    boots = [b[:n_cells] for b in boots]
    n_boots = len(boots)
    print(f"valid readings: {n_boots}    cells per reading: {n_cells}\n")

    ones = [sum(boot[c] for boot in boots) for c in range(n_cells)]

    stable_0 = sum(1 for o in ones if o == 0)
    stable_1 = sum(1 for o in ones if o == n_boots)
    unstable = n_cells - stable_0 - stable_1
    print("=== per-cell stability ===")
    print(f"  always 0        : {stable_0:6d}  ({100*stable_0/n_cells:5.2f}%)")
    print(f"  always 1        : {stable_1:6d}  ({100*stable_1/n_cells:5.2f}%)")
    print(f"  unanimous (all) : {stable_0+stable_1:6d}  ({100*(stable_0+stable_1)/n_cells:5.2f}%)")
    print(f"  unstable        : {unstable:6d}  ({100*unstable/n_cells:5.2f}%)")
    print(f"  global bias towards 1: {100*sum(ones)/(n_cells*n_boots):5.2f}%\n")

    print("=== noise between pairs of readings (whole array, unfiltered) ===")
    distances = []
    for i in range(n_boots):
        for j in range(i + 1, n_boots):
            distances.append(sum(1 for c in range(n_cells) if boots[i][c] != boots[j][c]) / n_cells)
    distances.sort()
    mean = sum(distances) / len(distances)
    print(f"  pairs: {len(distances)}   mean BER {100*mean:.2f}%   "
          f"min {100*distances[0]:.2f}%   max {100*distances[-1]:.2f}%   "
          f"p95 {100*distances[int(0.95*len(distances))]:.2f}%\n")

    per_cell_error = [min(o, n_boots - o) / n_boots for o in ones]
    print("=== distribution of the per-cell error rate ===")
    buckets = Counter()
    for e in per_cell_error:
        buckets["0%" if e == 0 else "<5%" if e < 0.05 else "<20%" if e < 0.2 else "<40%" if e < 0.4 else ">=40%"] += 1
    for label in ("0%", "<5%", "<20%", "<40%", ">=40%"):
        print(f"  {label:>6}: {buckets[label]:6d}  ({100*buckets[label]/n_cells:5.2f}%)")
    print(f"  mean over cells: {100*sum(per_cell_error)/n_cells:.2f}%\n")


if __name__ == "__main__":
    main()
