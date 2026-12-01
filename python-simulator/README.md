# Python simulator

## Table of Contents

- [Description](#description)
- [Requirements](#requirements)
- [Core modules](#core-modules)
- [Running the main security experiments](#running-the-main-security-experiments)
- [Accuracy sweeps and figures](#accuracy-sweeps-and-figures)
- [Docker](#docker)

## Description

Large-scale security evaluation for the attestation protocol, standing in for physical
hardware where scale (up to 1000 simulated Provers), speed, or awkward-to-reproduce conditions
(PUF aging, relocating malware) make real devices impractical. It models the memory, the PUF
(including BER-driven response noise) with the same strong SRAM PUF addressing as the
firmware, roving malware, and PUF aging, closely enough to
`complete-attestation/tcp`'s C firmware that both are validated against the same reliability
criteria (see `../complete-attestation/tcp/prover/README.md#protocol-overview`). All of the
paper's simulated-experiment security results (Section "Results") come from this simulator.

## Requirements

```
pip install -r requirements.txt
```

(`numpy`, `pandas`, `click`, `tqdm` for the simulation and experiment CLI.)

## Core modules

- `system_simulation.py`: `PUF` (the strong SRAM PUF: each challenge part is hashed with its
  area index into an offset, and the response is the stable cells read from there, with
  BER-driven noise via `query`/`query_clean`) and `Memory`.
- `device_simulation.py`: `Prover` (owns a `PUF` and a `Memory`) and `Verifier` (holds the
  Prover's enrollment image as a noise-free model of its PUF, then independently recomputes and
  checks every attestation round, see `run_enrollment`/`gen_copy`).
- `attesters.py`: `DynamicAttester`/`StaticAttester` (the attestation round logic) and
  `TamperedStaticAttester` (for the tampering experiments below).
- `programs.py`: `Program`/`Malware`, the relocating-malware model.

## Running the main security experiments

`experiments.py` defines five experiments, each generating simulated Provers and checking
attestation outcomes under a specific condition:

| Function | What it tests |
|---|---|
| `new_untampered_provers_test` | Baseline: untampered Provers should always attest successfully |
| `new_tampered_memory_test` | Memory tampering should be detected |
| `new_malware_test` | Relocating malware (`programs.Malware`) should be detected |
| `new_tampered_PUF_test` | A tampered/replaced PUF should be detected (or correctly attributed, see the aging test) |
| `new_aged_PUF_test` | An aged PUF (raised BER) should be classified as aged, not tampered |

Its own CLI (`python3 experiments.py --help`; options for memory size, CRP/response size,
number of Provers, security parameter, etc.) only wires up two of these by default. To run
all five with their paper-matching defaults in one go:

```
python3 run_all_experiments.py
```

Results are written as CSVs under `results/`.

## Accuracy sweeps and figures

- `experiments_accuracy_sweep.py`: sweeps CRP ratio and response size (the `tampered-as-aged`
  misclassification results in the paper).
- `experiments_aging_heatmap.py`: sweeps PUF aging iterations, producing `results/aging_heatmap.csv`.
- `generate_accuracy_graphs.py`: reads the sweep CSVs above and regenerates the accuracy
  figures, written to `../figures/` (`tampered_mislabel_*`, `aging_PUF_iterations`).

Run the sweeps first, then the graph generator:

```
python3 experiments_accuracy_sweep.py
python3 experiments_aging_heatmap.py
python3 generate_accuracy_graphs.py
```

## Docker

```
docker build -t ohcra-simulator .
docker run -it -v $(pwd)/results:/home/ohcra/results ohcra-simulator
```

Drops into a shell with the environment ready; run any of the scripts above from there.
