# Verifier

## Table of Contents

- [Description](#description)
- [Requirements](#requirements)
- [Build and run](#build-and-run)
- [The reference memory image (`partition.bin`)](#the-reference-memory-image-partitionbin)
- [Protocol overview](#protocol-overview)
- [Features](#features)
  - [Physical Unclonable Function (PUF)](#physical-unclonable-function-puf)
  - [Memory](#memory)
  - [Attestation](#attestation)
  - [TLS over TCP](#tls-over-tcp)
  - [Utility](#utility)
  - [Resources](#resources)
- [Example run](#example-run)

## Description

This directory contains the source files that implement the Verifier of a static remote
attestation system, designed to verify the memory integrity of a real ESP32, using a
strong SRAM PUF and the SHA-256 hash algorithm. The Verifier, written in C and
built natively (no ESP-IDF), is the device tasked with assessing the memory integrity of the
Prover (`../prover`).

## Requirements

- A C compiler, such as GCC, and `make`:

```
sudo apt update
sudo apt-get install build-essential
```

- OpenSSL, for SHA-256 and for the TLS server the Prover connects to:

```
sudo apt update
sudo apt-get install libssl-dev
```

Build this natively, in a shell where ESP-IDF's `export.sh` has **not** been sourced -- its
Xtensa toolchain on `PATH` conflicts with the system `as` and breaks this build (`as:
unrecognized option '--64'`).

## Build and run

```
make
./bin/verifier <enrollment_file> [port] [certificate_file key_file]
```

`enrollment_file` is required: enrollment (the Prover's SRAM image and its stability mask, the
Verifier's model of the PUF) is physically-secure and out-of-band, never sent over the network,
so the Verifier loads it from a local file instead of accepting a connection for it.
That file is produced by `../test/hardware-serial-tools/provision_from_serial_log.py` from the
Prover's serial console dump (see `../test/README.md`). `port` is optional (default 8080,
matching the Prover's `CONFIG_EXAMPLE_VERIFIER_PORT`); override it to run several Verifier
instances concurrently, as the parallel roving-malware experiment does (`../test/README.md`).
The TLS certificate and private key default to `../certs/verifier_cert.pem` and
`../certs/verifier_key.pem`; `../certs/generate_verifier_cert.sh` creates them (the Prover build
also runs it if they are missing), and the same certificate must be the one built into the
Prover's firmware.

```
make clean
```

removes the build output.

## The reference memory image (`partition.bin`)

The Verifier reconstructs the Prover's expected memory content itself (rather than trusting
whatever the Prover reports) by reading its own local copy, `partition.bin`, which must be
byte-identical to the Prover's actual flashed factory app partition. Regenerate it any time the
Prover firmware is rebuilt or reflashed:

- Under QEMU: `../test/run_e2e_test.sh` does this automatically.
- On real hardware: dump it straight from the flashed device, ideally with
  `../test/hardware-serial-tools/chunked_read_flash.sh` (plain `esptool read-flash` can corrupt
  mid-transfer on a flaky USB/serial link):

```
../test/hardware-serial-tools/chunked_read_flash.sh 0x10000 1048576 partition.bin
```

(`1048576` for the 1 MB partition table; `1536000`/`2097152` for the 1.5 MB/2 MB variants, see
`../prover/README.md`).

## Protocol overview

See `../prover/README.md#protocol-overview` for the full sequence (enrollment once per Prover
boot, then one TLS connection per attestation round); the Verifier's role in each step is
implemented in `src/main.c`:

1. Loads the enrollment data from a local file (never a network connection: see "Build and
   run" above), learning the Prover's SRAM image and stability mask (`import_puf_model`).
2. Per round: accepts the Prover's connection and completes the TLS handshake with its
   certificate.
3. Sends the attestation parameters, receives the Prover's responses and final hash, and
   checks both against its own locally-recomputed values (`Attestation process outcome:
   prover intact` / `prover not intact`).

## Features

### Physical Unclonable Function (PUF)

`puf_type` (`inc/puf.h`) is the Verifier's model of the Prover's strong SRAM PUF:
`import_puf_model(puf, response_region, response_mask)` loads the SRAM image and stability mask
captured at enrollment, and `query_puf` predicts a response by reading that image with the same
addressing the Prover uses. A received response is accepted if it differs from the prediction in
at most `PUF_RESPONSE_MAX_ERRORS` (24) of its 128 bits.

### Memory

`memory_type` (`inc/memory.h`): reads `partition.bin` from disk in place of the Prover's flash
partition; its `size` field comes directly from the file's actual size (`lseek`), so it adapts
automatically to whichever memory configuration `partition.bin` was dumped from.

### Attestation

`attestation_parameters_type` (`inc/attestation.h`); `run_attestation`,
`calculate_block_hash`, `check_remote_responses`,
`generate_pseudorandom_number_for_attestation` -- the Verifier recomputes everything
independently from its own `partition.bin` and compares.

### TLS over TCP

`create_tcp_server` (with `SO_REUSEADDR`, so repeated test runs aren't blocked by a lingering
`TIME_WAIT` socket), `create_tls_context`, `accept_tls_connection`, `close_tls_connection`,
`recv_all`, `send_all` (`src/tcp.c`, on OpenSSL).

### Utility

`unsigned_integer_to_bits`, `bits_to_unsigned_integer`, `print_sha256_hash`,
`compare_sha256_hashes`, `print_timestamp` (`src/utility.c`).

### Resources

`release_attestation_resources`, `release_puf_and_memory_resources` (`src/resource.c`).

## Example run

Below is the shape of a run (1 MB memory, `security_parameter=100`):

```
==================== VERIFIER ====================

[08:05:12] VERIFIER - Loading the enrollment data from 'enrollment.bin'

PUF (Physical Unclonable Function):
 - Number of bits in a response: 128
 - Stable cells in the response region: 26065 (6516 per area)
 - Errors tolerated per response: 24 of 128

VERIFIER - Enrollment completed

Memory:
 - Size: 1048576 bytes
 - Block size: 1024 bytes
 - Number of blocks: 1024

[08:05:13] VERIFIER - Starting the TLS server on port 8080 (certificate './bin/../../certs/verifier_cert.pem')

[08:05:41] VERIFIER - Waiting to accept a connection
[08:05:41] VERIFIER - TLS connection with a prover established

Prover:
 - IP address: 192.168.1.150
 - Port: 51234

Attestation parameters:
 - Challenge: ...
 - Nonce: ...
 - Security parameter: 100

[08:05:41] VERIFIER - Sent the attestation parameters - Size: 24 bytes
[08:05:47] VERIFIER - Received the remote final hash

Checking the remote responses:
 > Outcome: positive (all remote responses are correct)

Checking the final hashes:
 - Remote final hash: ...
 - Local final hash: ...
 > Outcome: positive (the final hashes are equal)

Attestation process outcome: prover intact
```
