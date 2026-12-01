"""Prover payload-size figure, computed from the protocol rather than sampled.

The proof carries the response count (4 bytes), the responses (16 bytes each) and the final hash
(32 bytes): 36 + 16R bytes for R responses, sent over TLS, which adds its own record framing.
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parents[2]
sys.path.insert(0, str(REPO_ROOT / "tools"))

from tikz_plots import grouped_bar_figure  # noqa: E402

# (panel title, memory in bytes as flashed by run_memory_config.sh)
CONFIGURATIONS = [("1 MB Memory", 1048576), ("1.5 MB Memory", 1536000), ("2 MB Memory", 2097152)]
CRP_RATIOS = [25, 50, 75, 100]
BLOCK_BYTES = 1024
RESPONSE_BYTES = 16
MIN_TOTAL_CRPS = 2
FIXED_PAYLOAD = 4 + 32  # response count + final hash
SOURCE_SCRIPT = "test/message-size/prover/generate_graph.py"
DESTINATION = REPO_ROOT / "figures" / "message-size--prover.tex"
SCALE = 1024.0  # bytes -> KB


def payload_bytes(memory_bytes: int, crp_ratio: int) -> int:
    """36 + 16R bytes for R responses (see the module docstring)."""
    total_blocks = memory_bytes // BLOCK_BYTES
    responses = int(max(MIN_TOTAL_CRPS, total_blocks * crp_ratio * 0.01))
    return FIXED_PAYLOAD + RESPONSE_BYTES * responses


def main() -> None:
    panels = []
    for title, memory in CONFIGURATIONS:
        values = {str(ratio): payload_bytes(memory, ratio) / SCALE for ratio in CRP_RATIOS}
        panels.append((title, values))
        print(title, {k: f"{v:.2f} KB" for k, v in values.items()})

    grouped_bar_figure(
        DESTINATION,
        source_script=SOURCE_SCRIPT,
        panels=panels,
        category_labels=[str(r) for r in CRP_RATIOS],
        xlabel="CRP Ratio",
        ylabel="Size (KB)",
    )


if __name__ == "__main__":
    main()
