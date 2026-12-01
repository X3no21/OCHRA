#!/bin/bash
# Runs one memory configuration of the performance sweep on real hardware, from a wiped device.
# The wipe clears the PUF provisioning in NVS, and partition.bin is read back after flashing,
# so nothing carries over from the previous configuration.
#
# Usage: ./run_memory_config.sh <memory-label> <sdkconfig-variant|-> <factory-partition-bytes> [rounds]
#   e.g. ./run_memory_config.sh 1.5-mb-memory sdkconfig.defaults.mem_1_5mb 1536000 30
set -euo pipefail

if [ $# -lt 3 ]; then
    echo "Usage: $0 <memory-label> <sdkconfig-variant|-> <factory-partition-bytes> [rounds]" >&2
    exit 1
fi

LABEL="$1"
VARIANT="$2"
PARTITION_BYTES="$3"
ROUNDS="${4:-30}"
PORT="${PORT:-/dev/ttyUSB0}"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
PROVER_DIR="$REPO_ROOT/complete-attestation/tcp/prover"
SERIAL_TOOLS="$REPO_ROOT/complete-attestation/tcp/test/hardware-serial-tools"
ENROLLMENT_DIR="$SCRIPT_DIR/enrollment"
ENROLLMENT_FILE="$ENROLLMENT_DIR/$LABEL.bin"
IDF_ACTIVATE="${IDF_ACTIVATE:-$HOME/.espressif/tools/activate_idf_v6.0.2.sh}"
# ESP-IDF env only in the Prover subshells: it breaks the Verifier's native build
IDF_PYTHON="${IDF_PYTHON:-$HOME/.espressif/tools/python/v6.0.2/venv/bin/python}"

# export.sh -e works when not sourced interactively
setup_idf_env() {
    local key value
    while IFS='=' read -r key value; do
        case "$key" in
            PATH) export PATH="$value:$PATH" ;;
            IDF_*|ESP_IDF_VERSION|ESP_ROM_ELF_DIR|ESP_CLANG_LIBS_PATH|OPENOCD_SCRIPTS) export "$key=$value" ;;
        esac
    done < <(bash "$IDF_ACTIVATE" -e)
}

idf() {
    "$IDF_PYTHON" "$IDF_PATH/tools/idf.py" "$@"
}

mkdir -p "$ENROLLMENT_DIR"
rm -f "$ENROLLMENT_FILE"

BUILD_ARGS="sdkconfig.defaults.real_hw"
# Wi-Fi credentials come from the untracked sdkconfig.defaults.local
if [ -f "$PROVER_DIR/sdkconfig.defaults.local" ]; then
    BUILD_ARGS="$BUILD_ARGS;sdkconfig.defaults.local"
else
    echo "ERROR: $PROVER_DIR/sdkconfig.defaults.local is missing; copy it from sdkconfig.defaults.local.example and fill in the network credentials" >&2
    exit 1
fi
if [ "$VARIANT" != "-" ]; then
    BUILD_ARGS="$BUILD_ARGS;$VARIANT"
fi

echo "=== [$LABEL] erasing the device, building and flashing ($BUILD_ARGS) ==="
(
    set -euo pipefail
    setup_idf_env
    cd "$PROVER_DIR"
    # ESP-IDF refuses to run with the previous configuration's build dir
    rm -f sdkconfig
    rm -rf build
    idf -p "$PORT" erase-flash
    idf -D SDKCONFIG_DEFAULTS="$BUILD_ARGS" build
    idf -p "$PORT" flash
)

echo "=== [$LABEL] re-provisioning the SRAM PUF (power-on resets after the erase) ==="
CAPTURE_LOG="$(mktemp)"
for attempt in $(seq 1 30); do
    "$IDF_PYTHON" "$SERIAL_TOOLS/reset_and_capture.py" "$PORT" 8 "$CAPTURE_LOG" > /dev/null
    if grep -q "provisioning complete" "$CAPTURE_LOG"; then
        echo "  provisioning complete after $attempt power-on resets"
        break
    fi
    progress="$(grep -o "provisioning: [0-9]*/[0-9]*" "$CAPTURE_LOG" | tail -1 || true)"
    echo "  reset $attempt: ${progress:-no provisioning message yet}"
    if [ "$attempt" -eq 30 ]; then
        echo "ERROR: the SRAM PUF did not finish provisioning within 30 power-on resets" >&2
        exit 1
    fi
done

echo "=== [$LABEL] capturing the enrollment dump over the serial link ==="
# the link can drop bytes and still decode: check the exact size
EXPECTED_BYTES="$(
    cat > /tmp/ochra_enrollment_size.c <<'PROBE'
#include <stdio.h>
#include "puf.h"
int main(void) {
    printf("%zu\n", (size_t) 2 * PUF_RESPONSE_REGION_WORDS * 4);
    return 0;
}
PROBE
    # OpenSSL include path on macOS
    gcc -I"$REPO_ROOT/complete-attestation/tcp/verifier/inc" $(pkg-config --cflags openssl 2>/dev/null) -o /tmp/ochra_enrollment_size /tmp/ochra_enrollment_size.c && /tmp/ochra_enrollment_size
)"
echo "  the Verifier expects $EXPECTED_BYTES bytes of enrollment data"
for attempt in $(seq 1 15); do
    rm -f "$ENROLLMENT_FILE"
    "$IDF_PYTHON" "$SERIAL_TOOLS/reset_and_capture.py" "$PORT" 120 "$CAPTURE_LOG" > /dev/null
    if grep -q "===ENROLLMENT_END===" "$CAPTURE_LOG" \
       && "$IDF_PYTHON" "$SERIAL_TOOLS/provision_from_serial_log.py" "$CAPTURE_LOG" "$ENROLLMENT_FILE" > /dev/null 2>&1 \
       && [ "$(wc -c < "$ENROLLMENT_FILE" | tr -d " ")" = "$EXPECTED_BYTES" ]; then
        echo "  dump complete ($EXPECTED_BYTES bytes) after $attempt attempts"
        break
    fi
    got="$( [ -f "$ENROLLMENT_FILE" ] && wc -c < "$ENROLLMENT_FILE" | tr -d " " || echo 0 )"
    echo "  attempt $attempt: got $got of $EXPECTED_BYTES bytes, retrying"
    if [ "$attempt" -eq 15 ]; then
        echo "ERROR: the serial link never delivered a complete enrollment dump" >&2
        exit 1
    fi
done
rm -f "$CAPTURE_LOG"

echo "=== [$LABEL] re-reading the flashed image into the Verifier's partition.bin ==="
(
    set -euo pipefail
    setup_idf_env
    cd "$SERIAL_TOOLS"
    # halve the chunk size on each retry
    for chunk_size in 131072 32768 8192; do
        if ./chunked_read_flash.sh 0x10000 "$PARTITION_BYTES" "$REPO_ROOT/complete-attestation/tcp/verifier/partition.bin" --port "$PORT" --chunk-size "$chunk_size"; then
            exit 0
        fi
        echo "  the flash read failed at a chunk size of $chunk_size bytes, retrying with a smaller one"
    done
    # link too degraded: rebuild the reference from prover.bin + 0xFF padding
    echo "WARNING: the flashed image could not be read back at any chunk size; rebuilding the Verifier's reference from the build output" >&2
    "$IDF_PYTHON" - "$PROVER_DIR/build/prover.bin" "$REPO_ROOT/complete-attestation/tcp/verifier/partition.bin" "$PARTITION_BYTES" <<'REBUILD'
import sys
image = open(sys.argv[1], "rb").read()
size = int(sys.argv[3])
if len(image) > size:
    sys.exit(f"prover.bin ({len(image)} bytes) does not fit the {size}-byte partition")
open(sys.argv[2], "wb").write(image + b"\xff" * (size - len(image)))
print(f"DONE: rebuilt {size} bytes from {sys.argv[1]}")
REBUILD
)

# MODE=overhead: hand the device to collect_overhead.py instead
if [ "${MODE:-timing}" = "overhead" ]; then
    echo "=== [$LABEL] collecting the concurrent-overhead samples ==="
    "$IDF_PYTHON" "$REPO_ROOT/test/execution-time/collect_overhead.py" \
        --port "$PORT" --enrollment "$ENROLLMENT_FILE" --samples "$ROUNDS"
    echo "=== [$LABEL] done ==="
    exit 0
fi

echo "=== [$LABEL] collecting the timing sweep ($ROUNDS rounds per security parameter) ==="
# SECURITY_PARAMETERS narrows the sweep, for quick checks
SECURITY_PARAMETERS="${SECURITY_PARAMETERS:-25,50,75,100}"
"$IDF_PYTHON" "$SCRIPT_DIR/collect_timing_sweep.py" "$LABEL" \
    --port "$PORT" --enrollment "$ENROLLMENT_FILE" --rounds "$ROUNDS" \
    --security-parameters "$SECURITY_PARAMETERS"

# stop if a configuration collected no rows (e.g. the network went away)
TIMING_CSV="$REPO_ROOT/test/attestation-process-duration/$LABEL/data.csv"
COLLECTED=0
if [ -f "$TIMING_CSV" ]; then
    COLLECTED=$(($(wc -l < "$TIMING_CSV") - 1))
fi

EXPECTED=$((ROUNDS * $(echo "$SECURITY_PARAMETERS" | tr -cd , | wc -c) + ROUNDS))
echo "=== [$LABEL] collected $COLLECTED of $EXPECTED rounds ==="

if [ "$COLLECTED" -eq 0 ]; then
    echo "ERROR: [$LABEL] produced no rounds at all; the Prover most likely could not reach the Verifier. Check that the WiFi network is up, then re-run." >&2
    exit 1
fi

if [ "$COLLECTED" -lt "$EXPECTED" ]; then
    echo "WARNING: [$LABEL] is short by $((EXPECTED - COLLECTED)) rounds; the data is usable but incomplete." >&2
fi

echo "=== [$LABEL] done ==="
