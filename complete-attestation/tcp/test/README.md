# End-to-end test of the OHCRA protocol (TCP variant)

## Description

This test runs the full attestation protocol between two instances that actually communicate over the network:

- a **Prover** (real `complete-attestation/tcp/prover` firmware), emulated with **QEMU** via the OpenCores Ethernet MAC officially supported by Espressif for running ESP-IDF applications under emulation (`CONFIG_ETH_USE_OPENETH`);
- a **Verifier** (`complete-attestation/tcp/verifier`), which is already a plain native Linux program (no emulation needed: it is "a secure machine", not a resource-constrained IoT device, consistent with the paper's model).

The two instances communicate over real TCP/IP, not stubs or mocks: the Prover connects to the Verifier at `10.0.2.2:8080`, the conventional address through which QEMU's *user-mode* networking (`-nic user,model=open_eth`) exposes the host to the guest. This mode requires no root privileges and no bridge/TAP configuration.

Enrollment (the Prover's SRAM image and stability mask, the Verifier's model of the PUF) never goes over this TCP/IP channel: it is physically-secure and out-of-band, dumped once on the Prover's serial console (QEMU's `-nographic` console here, a real UART on physical hardware) and read by a host-side provisioning step (`hardware-serial-tools/provision_from_serial_log.py`) before the Verifier ever starts. See "Running it" below for how this script plays that role.

## Prerequisites

1. **ESP-IDF v6.0.2** installed, with the `qemu-xtensa` tool (`idf_tools.py install qemu-xtensa`) and the `xtensa-esp-elf` toolchain.
2. `gcc` and the OpenSSL development libraries (`libssl-dev`) to build the Verifier.
3. The ESP-IDF environment sourced in the current shell (`idf.py` and `qemu-system-xtensa` must be in `PATH`):
   ```
   . /path/to/esp-idf/export.sh
   ```
   Note for this development machine: `export.sh` looks for a Python virtualenv whose name includes the currently active `python3` version (e.g. `idf6.0_py3.12_env`). If the system/pyenv `python3` changed after ESP-IDF was installed, activate the matching virtualenv first, e.g.:
   ```
   . ~/.espressif/python_env/idf6.0_py3.12_env/bin/activate
   . ~/.espressif/v6.0.2/esp-idf/export.sh
   ```

## Running it

```
./run_e2e_test.sh
```

The script: builds the Verifier natively; builds the Prover for QEMU (`sdkconfig.defaults.qemu`, which enables `CONFIG_ETH_USE_OPENETH` and raises the task watchdog timeout); generates the flash image; aligns `verifier/partition.bin` (the Verifier's "reference memory") with the just-built application partition; starts QEMU and waits for the Prover's enrollment dump on its serial console; extracts it with `hardware-serial-tools/provision_from_serial_log.py` and starts the Verifier with the resulting file (`./bin/verifier <enrollment_file>`); and checks that the Verifier reports `Attestation process outcome: prover intact`.

With `security_parameter=100` (1024 CRPs, the same realistic values used in the paper) the run takes about 60-90 seconds: under QEMU the Prover's architecture (Xtensa) differs from the host's (x86_64), so the emulation uses the TCG software binary translator instead of hardware acceleration like KVM (which only exists when guest and host share the same architecture) -- it is normal and expected to be slower than real silicon.

## An additional mode, not a replacement

The physical Prover (Wi-Fi, real hardware) is unchanged: `CONFIG_EXAMPLE_USE_QEMU_ETHERNET` (in `prover/main/Kconfig.projbuild`) defaults to `n`, and is only enabled by `sdkconfig.defaults.qemu`, used exclusively by this test. The Ethernet/OpenETH initialization (`prover/src/eth_openeth.c`) is a new file, never invoked when building for real hardware.

## Running the same end-to-end exchange against real hardware

`run_e2e_test.sh` above is QEMU-only. To validate the same protocol (enrollment,
TLS connection and attestation, all unmodified) against a physical board instead:

1. Attach the board (`wsl2-usb-passthrough/` if it's behind WSL2) and configure Wi-Fi
   (`../prover/README.md#wi-fi-configuration`).
2. Build and flash the Prover with `sdkconfig.defaults.real_hw` (`../prover/README.md#build-variants`).
3. Regenerate `../verifier/partition.bin` from the just-flashed image (`hardware-serial-tools/chunked_read_flash.sh`).
4. Reset the board and capture its serial console (e.g. `hardware-serial-tools/reset_and_capture.py`,
   or `idf.py -p <port> monitor`) until `===ENROLLMENT_END===` appears -- this is the physically-secure,
   out-of-band enrollment step, and requires the same USB/serial connection already needed to flash
   the board.
5. Extract it into a file: `hardware-serial-tools/provision_from_serial_log.py <captured_log> enrollment.bin`.
6. Build and run the Verifier natively (`../verifier/README.md`) as `./bin/verifier enrollment.bin`,
   then let the board continue running (or reset it again) and look for
   `Attestation process outcome: prover intact`.

This is also the only way to measure real timing/bandwidth figures -- see `performance-sweep/`.

## Real-hardware performance sweep

`performance-sweep/` collects the paper's `attestationProcessDuration`/`runAttestationDuration`
figures directly from the physical Prover, across memory-size and `security_parameter`
combinations. See `performance-sweep/README.md`.

## Hardware helper scripts

- `hardware-serial-tools/`: scripted serial reset+capture, and a chunked, retry-friendly
  `esptool read-flash` wrapper (plain `read-flash` can corrupt mid-transfer on a flaky
  USB/serial link during long sessions).
- `wsl2-usb-passthrough/`: attaches a USB-connected board to WSL2 and sets up Windows-side
  port forwarding so a Wi-Fi-connected Prover can reach a Verifier running inside WSL2.

## Bugs found and fixed while validating this test

Building this end-to-end test surfaced and let us fix two pre-existing issues, unrelated to emulation itself:

1. **`wifi.c`** used the `ESP_IF_WIFI_STA` macro, removed in recent ESP-IDF releases (replaced by `WIFI_IF_STA`) -- this blocked compilation for any target, not just QEMU.
2. **Unhandled partial TCP transfers**: both the Prover (`send()`) and the Verifier (`recv()`) assumed a single call always transfers the entire requested buffer -- not guaranteed by TCP, especially for the 1024-response buffer (4KB). On a network with fragmentation (such as QEMU's emulated one), this silently truncated the response array, leaving the tail as zero (uninitialized memory) and causing the comparison to fail. Fixed with `recv_all`/`send_all` helper functions (in `tcp.c` on both sides), which repeat the call until the entire requested buffer has been transferred.
