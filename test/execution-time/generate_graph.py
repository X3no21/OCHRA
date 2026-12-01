"""Concurrent-overhead figure: request duration with and without attestation."""
import csv
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))

from tikz_plots import boxplot_figure  # noqa: E402

SOURCE_SCRIPT = "test/execution-time/generate_graph.py"
DESTINATION = REPO_ROOT / "figures" / "execution-time.tex"
SERIES = [
    ("executionTimeWithoutAttestation", "Without\\\\attestation"),
    ("executionTimeWithAttestation", "With\\\\attestation"),
]


def main() -> None:
    rows = list(csv.DictReader(open(HERE / "data.csv")))
    samples = [[float(row[column]) for row in rows] for column, _ in SERIES]

    boxplot_figure(
        DESTINATION,
        source_script=SOURCE_SCRIPT,
        samples=samples,
        category_labels=[label for _, label in SERIES],
        xlabel="Execution type",
        ylabel="Time (ms)",
        width="0.8\\linewidth",
        height="4.6cm",
    )


if __name__ == "__main__":
    main()
