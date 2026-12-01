"""Attestation-process duration figure: one panel per memory size, one box per CRP ratio."""
import csv
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))

from tikz_plots import grouped_boxplot_figure  # noqa: E402

CONFIGURATIONS = [("1-mb-memory", "1 MB Memory"), ("1.5-mb-memory", "1.5 MB Memory"), ("2-mb-memory", "2 MB Memory")]
COLUMN = "attestationProcessDuration"
SCALE = 1000.0  # ms -> s
SOURCE_SCRIPT = "test/attestation-process-duration/generate_combined_graph.py"
DESTINATION = REPO_ROOT / "figures" / "attestation-process-duration.tex"


def read_panel(folder: str) -> dict[str, list[float]]:
    by_parameter: dict[int, list[float]] = {}
    with open(HERE / folder / "data.csv") as handle:
        for row in csv.DictReader(handle):
            by_parameter.setdefault(int(row["securityParameter"]), []).append(float(row[COLUMN]) / SCALE)
    return {str(parameter): by_parameter[parameter] for parameter in sorted(by_parameter)}


def main() -> None:
    panels = [(title, read_panel(folder)) for folder, title in CONFIGURATIONS]
    labels = sorted({category for _, samples in panels for category in samples}, key=int)

    grouped_boxplot_figure(
        DESTINATION,
        source_script=SOURCE_SCRIPT,
        panels=panels,
        category_labels=labels,
        xlabel="CRP Ratio",
        ylabel="Duration (s)",
    )


if __name__ == "__main__":
    main()
