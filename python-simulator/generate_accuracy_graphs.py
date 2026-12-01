"""Regenerates the accuracy figures of the paper (TikZ, via tools/tikz_plots.py)."""
import csv
import os
import sys
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

from tikz_plots import bar_figure, categorical_grid_figure  # noqa: E402

RESULTS_DIR = HERE / "results"
IMGS_DIR = REPO_ROOT / "figures"
SOURCE_SCRIPT = "python-simulator/generate_accuracy_graphs.py"


def load_sweep():
    rows = list(csv.DictReader(open(RESULTS_DIR / "tampered_puf_sweep.csv")))
    by_crp = defaultdict(list)
    by_resp = defaultdict(list)
    for r in rows:
        by_crp[int(r["crp_ratio"])].append(r)
        by_resp[int(r["response_size"])].append(r)
    return by_crp, by_resp


def aggregate(groups, field):
    keys = sorted(groups)
    values = [sum(float(r[field]) for r in groups[k]) / len(groups[k]) for k in keys]
    return keys, values


def generate_misclassification_bars():
    by_crp, by_resp = load_sweep()

    crp_keys, aged_by_crp = aggregate(by_crp, "pct_mislabeled_as_aged")
    resp_keys, aged_by_resp = aggregate(by_resp, "pct_mislabeled_as_aged")

    bar_figure(IMGS_DIR / "tampered_mislabel_aged_crpratio.tex", SOURCE_SCRIPT,
               categories=crp_keys, values=aged_by_crp,
               xlabel="$CRP\\_ratio$ (\\%)",
               ylabel="Tampered PUFs mislabelled (\\%)")
    bar_figure(IMGS_DIR / "tampered_mislabel_aged_respsize.tex", SOURCE_SCRIPT,
               categories=resp_keys, values=aged_by_resp,
               xlabel="Response size (bits)",
               ylabel="Tampered PUFs mislabelled (\\%)")


def generate_aging_map():
    """Verdict of each simulated Prover at the sampled aging cycles."""
    rows = list(csv.DictReader(open(RESULTS_DIR / "aging_heatmap.csv")))
    by_iteration = defaultdict(dict)
    for r in rows:
        by_iteration[int(r["iteration"])][int(r["prover_index"])] = int(r["result"])

    palette = {0: "ochrauntampered", 4: "ochraaged", 1: "ochratampered"}
    legend = [(0, "untampered"), (4, "aged"), (1, "tampered")]
    grid_rows, grid_columns = 25, 40

    panels = []
    for iteration in sorted(by_iteration):
        results = by_iteration[iteration]
        grid = [[results[row * grid_columns + column] for column in range(grid_columns)]
                for row in range(grid_rows)]
        panels.append((f"iteration {iteration}", grid))

    categorical_grid_figure(IMGS_DIR / "aging_PUF_iterations.tex", SOURCE_SCRIPT,
                            panels=panels, palette=palette, legend=legend)


if __name__ == '__main__':
    os.makedirs(IMGS_DIR, exist_ok=True)
    generate_misclassification_bars()
    generate_aging_map()
    print(f'Regenerated figures into {IMGS_DIR}')
