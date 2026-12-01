"""Same figure for a single memory configuration.

Usage: python3 generate_graph.py <memory-label>   e.g. 1-mb-memory
"""
import csv
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))

from tikz_plots import boxplot_figure  # noqa: E402

COLUMN = "attestationProcessDuration"
SCALE = 1000.0  # ms -> s
SOURCE_SCRIPT = "test/attestation-process-duration/generate_graph.py"


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit(f"Usage: {sys.argv[0]} <memory-label>")

    folder = HERE / sys.argv[1]
    by_parameter: dict[int, list[float]] = {}
    with open(folder / "data.csv") as handle:
        for row in csv.DictReader(handle):
            by_parameter.setdefault(int(row["securityParameter"]), []).append(float(row[COLUMN]) / SCALE)

    parameters = sorted(by_parameter)
    boxplot_figure(
        folder / "graph.tex",
        source_script=SOURCE_SCRIPT,
        samples=[by_parameter[parameter] for parameter in parameters],
        category_labels=[str(parameter) for parameter in parameters],
        xlabel="CRP Ratio",
        ylabel="Duration (s)",
    )


if __name__ == "__main__":
    main()
