"""Checks the 24/128 and 32/128 distance thresholds against the captured power-ups.

Genuine: predicted response vs a held-out power-up of the same chip. Impostor: predicted response vs
the cells an independent challenge reads, an unrelated response standing in for another chip.

Usage: python3 threshold_analysis.py <directory containing boots/boot_*.log> [challenges]
"""
import glob
import hashlib
import os
import random
import re
import sys
from math import comb

from analyse import read_boot

PARTS = 4
BITS_PER_AREA = 32
RESPONSE_BITS = PARTS * BITS_PER_AREA
PROVISIONING_READINGS = 16
ROUND_RESPONSES = 1024
THRESHOLDS = (24, 32)


def build_areas(mask):
    """Splits the stable cells into the four areas, as puf.c does."""
    stable = [i for i, m in enumerate(mask) if m]
    return stable, len(stable) // PARTS


def offset(part, area, area_size):
    data = part.to_bytes(4, "big") + bytes([area])
    digest = hashlib.sha256(data).digest()
    return int.from_bytes(digest[:4], "big") % area_size


def positions(challenge, geometry):
    """Cells read for a challenge, same mapping as the firmware."""
    stable, area_size = geometry
    cells = []
    for area, part in enumerate(challenge):
        start = offset(part, area, area_size)
        cells += [stable[area * area_size + (start + b) % area_size] for b in range(BITS_PER_AREA)]
    return cells


def distance(reading, image, cells_read, cells_expected):
    return sum(1 for a, b in zip(cells_read, cells_expected) if reading[a] != image[b])


def binom_tail_above(n, k, p):
    """P(X > k) for X ~ Bin(n, p)."""
    return sum(comb(n, i) * p ** i * (1 - p) ** (n - i) for i in range(k + 1, n + 1))


def histogram(values):
    counts = {}
    for v in values:
        counts[v] = counts.get(v, 0) + 1
    return dict(sorted(counts.items()))


def main():
    root = sys.argv[1]
    total_challenges = int(sys.argv[2]) if len(sys.argv) > 2 else 20000
    boots = []
    for path in sorted(glob.glob(os.path.join(root, "boots", "boot_*.log")),
                       key=lambda p: int(re.search(r"boot_(\d+)", p).group(1))):
        bits = read_boot(path)
        if bits:
            boots.append(bits)
    n_cells = min(len(b) for b in boots)
    boots = [b[:n_cells] for b in boots]
    provisioning, held_out = boots[:PROVISIONING_READINGS], boots[PROVISIONING_READINGS:]

    mask = [all(r[c] == provisioning[0][c] for r in provisioning) for c in range(n_cells)]
    image = provisioning[0]
    geometry = build_areas(mask)
    print(f"readings: {len(boots)} ({len(provisioning)} provisioning, {len(held_out)} held-out)")
    print(f"retained cells: {sum(mask)}/{n_cells} ({100 * sum(mask) / n_cells:.2f}%)\n")

    rng = random.Random(1)
    genuine, impostor = [], []
    for _ in range(total_challenges):
        challenge = [rng.getrandbits(32) for _ in range(PARTS)]
        expected = positions(challenge, geometry)
        foreign = positions([rng.getrandbits(32) for _ in range(PARTS)], geometry)
        for reading in held_out:
            genuine.append(distance(reading, image, expected, expected))
            impostor.append(distance(reading, image, foreign, expected))

    n = len(genuine)
    ber = sum(genuine) / (n * RESPONSE_BITS)
    mean_g = sum(genuine) / n
    var_g = sum((g - mean_g) ** 2 for g in genuine) / n
    binom_var = RESPONSE_BITS * ber * (1 - ber)
    mean_i = sum(impostor) / n
    var_i = sum((i - mean_i) ** 2 for i in impostor) / n

    print(f"genuine responses: {n}   empirical BER {100 * ber:.3f}%   max distance {max(genuine)}")
    print(f"  observed variance {var_g:.3f}  binomial {binom_var:.3f}  ratio {var_g / binom_var:.2f}")
    print(f"  genuine histogram: {histogram(genuine)}")
    print(f"impostor responses: {n}   mean distance {mean_i:.1f}  min {min(impostor)}  "
          f"max {max(impostor)}  (fraction {mean_i / RESPONSE_BITS:.3f})")
    print(f"  observed variance {var_i:.2f}  binomial(128, 0.5) {RESPONSE_BITS / 4:.2f}\n")

    for k in THRESHOLDS:
        g_rej = sum(1 for g in genuine if g > k) / n
        i_acc = sum(1 for i in impostor if i <= k) / n
        print(f"threshold {k}: genuine above threshold {g_rej:.2e} (binomial {binom_tail_above(RESPONSE_BITS, k, ber):.2e}), "
              f"impostor within threshold {i_acc:.2e}")

    for target in (1e-3 / ROUND_RESPONSES,):
        k_bin = next(k for k in range(RESPONSE_BITS) if binom_tail_above(RESPONSE_BITS, k, ber) < target)
        print(f"\nsmallest binomial threshold for round rejection < 1e-3 at the measured BER: {k_bin}")


if __name__ == "__main__":
    main()
