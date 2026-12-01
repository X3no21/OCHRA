# Prover

## Table of Contents

- [Description](#description)
- [Requirements](#requirements)
- [Wi-Fi configuration](#wi-fi-configuration)
- [Build variants](#build-variants)
  - [Real hardware vs. QEMU](#real-hardware-vs-qemu)
  - [Memory size](#memory-size)
  - [Combining variants](#combining-variants)
- [Build, flash, run](#build-flash-run)
- [Protocol overview](#protocol-overview)
  - [Enrollment (once per boot)](#enrollment-once-per-boot)
  - [Secure channel](#secure-channel)
  - [Attestation](#attestation)
- [Features](#features)
  - [Physical Unclonable Function (PUF)](#physical-unclonable-function-puf)
  - [Memory](#memory)
  - [Attestation](#attestation-1)
  - [Task](#task)
  - [TLS over TCP](#tls-over-tcp)
  - [Wi-Fi / QEMU Ethernet](#wi-fi--qemu-ethernet)
  - [Roving malware (opt-in)](#roving-malware-opt-in)
- [Example run](#example-run)

## Description

This directory contains the source files that implement the Prover of a static remote
attestation system, designed to verify the memory integrity of a real ESP32, using a strong
SRAM PUF (Section "Strong SRAM PUF" of the paper) and the SHA-256 hash algorithm. The Prover,
written in C and based on ESP-IDF (Espressif IoT Development Framework), is the device whose
memory integrity must be verified. It connects to a native Verifier (`../verifier`) over TLS,
either as physical hardware over Wi-Fi, or emulated under QEMU for testing (`../test/README.md`).

## Requirements

To use this system, you need to install [ESP-IDF](https://github.com/espressif/esp-idf) v6.0.2.
To install it on an Ubuntu system, use the following commands:

```
sudo apt update
sudo apt install git wget flex bison gperf python3 python3-pip python3-setuptools python3-serial
git clone --recursive https://github.com/espressif/esp-idf.git
cd esp-idf
./install.sh
. ./export.sh
```

Running against real hardware also needs `esptool`/`pyserial` (already part of the ESP-IDF
Python environment `export.sh` sets up), and, if the board is behind WSL2, the setup in
`../test/wsl2-usb-passthrough/`.

## Wi-Fi configuration

Real-hardware builds need a Wi-Fi network to reach the Verifier over. Edit `inc/wifi.h`:

```c
#define WIFI_SSID     "your-network-name"
#define WIFI_PASSWORD "your-network-password"
```

`inc/wifi.h` is tracked in this repository -- if you don't want real credentials committed,
keep this file's changes local (`git update-index --skip-worktree inc/wifi.h`) rather than
committing over the placeholder.

## Build variants

The Prover's flash content (the very thing being attested) and its network path are both fixed
at build time via `sdkconfig`, combined from `sdkconfig.defaults.*` files passed to
`SDKCONFIG_DEFAULTS`. There is no single default: pick the combination you need.

### Real hardware vs. QEMU

| Variant | `sdkconfig.defaults.*` | Network path |
|---|---|---|
| Physical ESP32 over Wi-Fi | `real_hw` | Real Wi-Fi station, `src/wifi.c` |
| QEMU end-to-end test | `qemu` | Emulated OpenCores Ethernet MAC, `src/eth_openeth.c` (never compiled/linked for real hardware) |

`real_hw` also sets `CONFIG_EXAMPLE_VERIFIER_IP_ADDRESS`/`CONFIG_EXAMPLE_VERIFIER_PORT` to
where the Verifier is reachable -- edit these to your Verifier's actual address (see
`main/Kconfig.projbuild` for all options).

### Memory size

The attested memory is the Prover's own factory app partition, so its size is fixed by the
partition table, not runtime-configurable:

| Memory | `sdkconfig.defaults.*` to add | Partition table |
|---|---|---|
| 1 MB | *(none needed -- ESP-IDF's own default)* | built-in `partitions_singleapp.csv` |
| 1.5 MB | `mem_1_5mb` | built-in `partitions_singleapp_large.csv` |
| 2 MB | `mem_2mb` | custom `partitions_2mb.csv` (needs a 4 MB flash chip -- confirm with `esptool flash-id`) |

These are used by the performance sweep across memory configurations
(`../../../test/performance-sweep/README.md`); most other testing just uses the 1 MB default.

### Combining variants

`SDKCONFIG_DEFAULTS` takes a `;`-separated list, applied in order (later files override
earlier ones):

```
rm -f sdkconfig
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults.real_hw;sdkconfig.defaults.mem_1_5mb" build
```

Always `rm -f sdkconfig` first when switching variants -- otherwise ESP-IDF keeps whatever was
previously generated and silently ignores the new defaults file for settings it already set.

## Build, flash, run

```
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults.real_hw" build
idf.py -p <usb-port> flash
idf.py -p <usb-port> monitor
```

`<usb-port>` must be replaced with the serial port the ESP32 is connected to, for example
`/dev/ttyUSB0`. For scripted (non-interactive) captures, see
`../test/hardware-serial-tools/reset_and_capture.py`.

After flashing a real-hardware build, the Verifier's `partition.bin` reference copy needs to
match the newly-flashed image -- see `../verifier/README.md` and
`../test/hardware-serial-tools/chunked_read_flash.sh`.

## Protocol overview

### Enrollment (once per boot)

Before the main attestation loop starts, the Prover dumps its enrollment data once, over the
UART serial console rather than the Wi-Fi network: this is a physically-secure, out-of-band step
(it requires the same wired USB/serial connection already needed to flash the device). A
host-side provisioning tool (`../test/hardware-serial-tools/provision_from_serial_log.py`) reads
this dump from the captured serial output and feeds it to the Verifier as a local file; see
`../verifier/README.md` and `../test/README.md`.

1. On the first `PUF_CHARACTERIZATION_READOUTS` (16) power-on resets after a fresh flash, the
   Prover reads the uninitialized response region in RTC memory (`RTC_NOINIT_ATTR`, populated
   by real power-on SRAM noise) and keeps the cells that took the same value in every reading
   (unanimous-agreement stability test, Vatajelu et al.). Only that stability mask is persisted
   to NVS; the partition is erased before it is written, so the running counters of the test
   never survive provisioning.
2. At every boot it prints the response region and its stability mask, which the Verifier uses
   as its model of the PUF.

### Secure channel

Every round runs over TLS. The Verifier's certificate (`../certs/verifier_cert.pem`) is loaded
into the firmware at build time, which plays the role of provisioning, and the Prover accepts the
connection only if the server presents that certificate with the common name
`CONFIG_EXAMPLE_VERIFIER_COMMON_NAME`. The Prover holds no private key: TLS authenticates the
Verifier and protects the exchange, while the Prover is identified by the attestation itself,
since only its PUF produces responses close to the Verifier's model.

### Attestation

The Verifier sends `(challenge, nonce, security_parameter)`; the Prover walks a
`total_blocks * log2(total_blocks)`-length pseudorandom sequence of memory blocks (independent of
`security_parameter`), hashing each into a running SHA-256 chain seeded by successive noisy PUF
responses, and sends back the number of responses, the responses used (their count set by
`security_parameter`) and the final hash for the Verifier to check: `36 + 16R` bytes of payload
for `R` responses.

## Features

### Physical Unclonable Function (PUF)

The `puf_type` structure (`inc/puf.h`) models the strong SRAM PUF of the paper. A 128-bit
challenge is split into four 32-bit parts; each part is hashed with SHA-256 together with its
index, and the first four bytes of the digest, reduced modulo the size of the area, give an
offset into one of four disjoint areas of stable cells. The response is the 32 raw cells read
from each offset, concatenated into 128 bits.

- `provision_puf` runs the stability test across `PUF_CHARACTERIZATION_READOUTS` real power-on
  resets, once per flash; it returns `false` while it is still in progress (the caller should
  prompt for another reset).
- `initialize_puf` loads the persisted stability mask and splits the stable cells into the four
  areas.
- `query_puf` returns the response of this boot's reading to a challenge.

### Memory

`memory_type` (`inc/memory.h`) wraps the factory app partition being attested;
`initialize_memory`, `get_block`, `print_block`, `print_memory`.

### Attestation

`attestation_parameters_type` (`inc/attestation.h`); `run_attestation`, `calculate_block_hash`,
`generate_pseudorandom_number_for_attestation`.

### Task

`attestation_task` (`src/task.c`) ties enrollment, the TLS connection and attestation together
in the main loop described above.

### TLS over TCP

`create_tls_client`, `close_tls_client`, `recv_all`, `send_all` (`src/tcp.c`, on ESP-IDF's
`esp-tls`) -- the latter two loop until the full requested buffer is transferred, since a single
read or write isn't guaranteed to (see `../test/README.md`'s "Bugs found and fixed" section).

### Wi-Fi / QEMU Ethernet

`src/wifi.c` (real hardware) or `src/eth_openeth.c` (QEMU only, guarded by
`CONFIG_EXAMPLE_USE_QEMU_ETHERNET` and never compiled into a real-hardware build) bring up the
network interface `app_main` (`main/main.c`) waits on before starting `attestation_task`.

## Example run

Below is the shape of a run (real hardware, 1 MB memory, `security_parameter=100`); the
enrollment dump is omitted:

```
===================== PROVER =====================

PUF (Physical Unclonable Function):
 - Number of bits in a response: 128
 - Stable cells in the response region: 26065 (6516 per area)

===ENROLLMENT_BEGIN===
0000:...                                         (one numbered hex line per 32 bytes, printed
...                                               twice; see provision_from_serial_log.py)
===ENROLLMENT_END===
PROVER - Enrollment completed

Memory:
 - Size: 1048576 bytes
 - Block size: 1024 bytes
 - Number of blocks: 1024

PROVER - Connection with the verifier established

Verifier:
 - IP address: 192.168.1.184
 - Port: 8080

PROVER - Waiting to receive the attestation parameters
PROVER - Received the attestation parameters

Attestation parameters:
 - Challenge: ...
 - Nonce: ...
 - Security parameter: 100

PROVER - Attestation process completed

Result:
 - Final hash: ...

PROVER - Sent the number of responses - Size: 4 bytes
PROVER - Sent the responses - Size: 16384 bytes
PROVER - Sent the final hash - Size: 32 bytes
```
