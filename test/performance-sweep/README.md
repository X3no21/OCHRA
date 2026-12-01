# Performance sweep (real ESP32 hardware)

Collects the `attestationProcessDuration` and `runAttestationDuration` figures reported in the
paper ("Performance Evaluation Results") directly from the
physical Prover, across the three memory configurations (1 MB, 1.5 MB, 2 MB) and four
`security_parameter` (CRP ratio) values (25, 50, 75, 100) used throughout the rest of the paper.
`message-size` and `execution-time` are not part of this sweep: message size is read directly
off the Prover's own "Sent the responses - Size: N bytes" log line (no separate collection
needed), and execution-time compares a concurrent HTTP background task against attestation
(`complete-attestation/tcp/prover/src/workload.c`), collected by `../execution-time/run_overhead.sh`.

This must run against real hardware, never QEMU -- the whole point is to measure actual clock
and Wi-Fi/TCP timing, which QEMU's TCG emulation doesn't represent faithfully (see
`../../complete-attestation/tcp/test/README.md`).

## Prerequisites

- The board attached and working (see `../../complete-attestation/tcp/test/wsl2-usb-passthrough/`
  if it's behind WSL2).
- `pyserial` (already in ESP-IDF's own Python virtualenv).
- A native build toolchain for the Verifier (`gcc`, `libssl-dev`) -- built in a plain shell,
  *not* one with ESP-IDF's `export.sh` sourced (the Xtensa toolchain's `as` conflicts with the
  system one otherwise).

## Building the Prover for each memory configuration

The attested memory size is fixed by the flashed partition table, not runtime-configurable:

| Memory | `sdkconfig.defaults.*` to add on top of `sdkconfig.defaults.real_hw` | Notes |
|---|---|---|
| 1 MB | *(none, this is ESP-IDF's own default)* | |
| 1.5 MB | `sdkconfig.defaults.mem_1_5mb` | Built-in `partitions_singleapp_large.csv` |
| 2 MB | `sdkconfig.defaults.mem_2mb` | Custom `partitions_2mb.csv`; needs a 4 MB flash chip (`esptool flash-id` to confirm) |

```
cd ../../complete-attestation/tcp/prover
rm -f sdkconfig
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults.real_hw;sdkconfig.defaults.mem_1_5mb" build
idf.py -p /dev/ttyUSB0 flash
```

After flashing, regenerate the Verifier's `partition.bin` reference copy from the just-flashed
image (see `../../complete-attestation/tcp/test/hardware-serial-tools/`):

```
cd ../../complete-attestation/tcp/test/hardware-serial-tools
./chunked_read_flash.sh 0x10000 1536000 ../../verifier/partition.bin   # 1.5 MB; use 1048576 for 1 MB, 2097152 for 2 MB
```

## Running the sweep

```
python3 collect_timing_sweep.py 1.5-mb-memory
```

This appends to `../attestation-process-duration/1.5-mb-memory/data.csv` and
`../run-attestation-duration/1.5-mb-memory/data.csv`, in the same `securityParameter,<value>`
format the existing `generate_graph.py` scripts already read. If you want a clean replacement
rather than accumulating more rows on top of existing data, back up or clear those two files
first. It also writes the Verifier's verdict for every timed round to `verdicts/<memory-label>.csv`, waiting for the Verifier to log it before stopping the process, since the console logs under `logs/` are not kept in the repository. `summarize_timings.py` reports the verdict counts next to the timings. Run `--help` for all options (port, baud, rounds per value, which security_parameter
values, timing budgets).

Repeat for each memory label (`1-mb-memory`, `1.5-mb-memory`, `2-mb-memory`), rebuilding and
reflashing the Prover in between.

## Regenerating the figures

Each metric folder has both a per-memory-config `generate_graph.py` (run from inside e.g.
`../attestation-process-duration/1-mb-memory/`) and a `generate_combined_graph.py` at the
metric root that plots all three memory configs side by side, as in the paper:

```
cd ../attestation-process-duration && python3 generate_combined_graph.py
cd ../run-attestation-duration && python3 generate_combined_graph.py
```

Each writes its figure to `figures/` at the root of the repository.

## Known firmware quirks this sweep works around

- At the largest configuration (2 MB memory, `security_parameter=100`), the attestation's
  block-random-walk buffer, the responses and the TLS buffers share the heap. If you see
  `Allocating memory for the blocks' random walk failed` in the Prover's serial output, enable
  `CONFIG_MBEDTLS_DYNAMIC_BUFFER` to shrink the TLS buffers and rebuild/reflash.

Occasional stalls mid-round (a dropped Wi-Fi packet with no socket-level `recv` timeout in the
firmware, hanging that round forever) are handled by the script itself, which restarts the
Verifier and resets the board after `--stall-timeout` seconds of silence and keeps accumulating
toward the requested round count.
