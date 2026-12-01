#!/usr/bin/env bash
# End-to-end test: Prover firmware under QEMU and a native Verifier, over TCP.
# Enrollment goes over the serial console, never over the network. See README.md.
set -uo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TCP_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
PROVER_DIR="$TCP_DIR/prover"
VERIFIER_DIR="$TCP_DIR/verifier"
PROVISION_SCRIPT="$SCRIPT_DIR/hardware-serial-tools/provision_from_serial_log.py"

QEMU_TIMEOUT_S=120         # margin above the ~90s typically observed with security_parameter=100 under TCG
ENROLLMENT_WAIT_S=60       # margin above the time QEMU normally takes to boot and print the enrollment dump (~33KB of hex over a simulated 115200-baud UART)

log() { echo "[run_e2e_test] $*"; }
fail() { echo "[run_e2e_test] ERROR: $*" >&2; exit 1; }

# --- 0. Prerequisites ---
command -v idf.py >/dev/null 2>&1 || fail "idf.py not found in PATH. Source the ESP-IDF environment (see README.md) before running this script."
command -v qemu-system-xtensa >/dev/null 2>&1 || fail "qemu-system-xtensa not found in PATH. Check that ESP-IDF's qemu-xtensa tool is installed (idf_tools.py install qemu-xtensa)."
command -v gcc >/dev/null 2>&1 || fail "gcc not found in PATH."
command -v python3 >/dev/null 2>&1 || fail "python3 not found in PATH (needed to parse the enrollment dump)."
command -v openssl >/dev/null 2>&1 || true  # only for diagnostic messages, the Verifier links -lssl -lcrypto directly

VERIFIER_PID=""
QEMU_PID=""
QEMU_LOG="$(mktemp)"
VERIFIER_LOG="$(mktemp)"
ENROLLMENT_BIN="$(mktemp)"

cleanup() {
    if [ -n "$VERIFIER_PID" ] && kill -0 "$VERIFIER_PID" 2>/dev/null; then
        kill "$VERIFIER_PID" 2>/dev/null
    fi
    if [ -n "$QEMU_PID" ] && kill -0 "$QEMU_PID" 2>/dev/null; then
        kill "$QEMU_PID" 2>/dev/null
    fi
}
trap cleanup EXIT

# --- 1. Build Verifier (native) ---
log "Building the Verifier (native, gcc)..."
make -C "$VERIFIER_DIR" >/dev/null || fail "Verifier build failed."

# --- 2. Build Prover (ESP-IDF, QEMU target) ---
log "Building the Prover for QEMU (ESP-IDF, sdkconfig.defaults.qemu)..."
( cd "$PROVER_DIR" && rm -f sdkconfig && idf.py -D SDKCONFIG_DEFAULTS=sdkconfig.defaults.qemu build >/dev/null 2>&1 ) \
    || fail "Prover build failed."

log "Generating the single flash image for QEMU..."
( cd "$PROVER_DIR/build" && esptool.py --chip esp32 merge_bin --fill-flash-size 4MB -o flash_image.bin @flash_args >/dev/null ) \
    || fail "Flash image generation failed."

# --- 3. partition.bin must be an exact copy of the factory partition just built ---
log "Aligning partition.bin (the Verifier's reference memory) with the Prover..."
dd if="$PROVER_DIR/build/flash_image.bin" of="$VERIFIER_DIR/partition.bin" bs=1 skip=65536 count=1048576 status=none \
    || fail "Could not regenerate partition.bin."

# --- 4. Start QEMU in the background (user-mode networking, Verifier at 10.0.2.2) ---
log "Starting QEMU (emulated Prover, timeout ${QEMU_TIMEOUT_S}s)..."
timeout --signal=KILL "$QEMU_TIMEOUT_S" qemu-system-xtensa -nographic -machine esp32 \
    -drive file="$PROVER_DIR/build/flash_image.bin",if=mtd,format=raw \
    -nic user,model=open_eth \
    > "$QEMU_LOG" 2>&1 &
QEMU_PID=$!

# --- 5. Wait for the enrollment dump and provision the Verifier from it ---
log "Waiting for the Prover's enrollment dump on the serial console (timeout ${ENROLLMENT_WAIT_S}s)..."
waited=0
until grep -q "===ENROLLMENT_END===" "$QEMU_LOG" 2>/dev/null; do
    if ! kill -0 "$QEMU_PID" 2>/dev/null; then
        cat "$QEMU_LOG" >&2
        fail "QEMU exited before completing enrollment."
    fi

    if [ "$waited" -ge "$ENROLLMENT_WAIT_S" ]; then
        cat "$QEMU_LOG" >&2
        fail "Timed out waiting for the enrollment dump on the serial console."
    fi

    sleep 1
    waited=$((waited + 1))
done

log "Enrollment dump captured, extracting it..."
python3 "$PROVISION_SCRIPT" "$QEMU_LOG" "$ENROLLMENT_BIN" || fail "Extracting the enrollment data failed."

# --- 6. Start the Verifier in the background, provisioned from the file just produced ---
log "Starting the Verifier..."
( cd "$VERIFIER_DIR" && stdbuf -oL -eL ./bin/verifier "$ENROLLMENT_BIN" ) > "$VERIFIER_LOG" 2>&1 &
VERIFIER_PID=$!
sleep 1

if ! kill -0 "$VERIFIER_PID" 2>/dev/null; then
    cat "$VERIFIER_LOG" >&2
    fail "The Verifier did not stay running (port 8080 is probably already in use by a previous instance)."
fi

# --- 7. Wait for QEMU to finish the attestation rounds ---
wait "$QEMU_PID"
QEMU_EXIT=$?
QEMU_PID=""  # already exited, nothing left for cleanup() to kill

sleep 1  # give the Verifier time to write its last log line after the last response is received

# --- 8. Check the outcome ---
log "Prover outcome (QEMU, last lines):"
tail -5 "$QEMU_LOG" | sed 's/^/  /'

# these strings must match the Verifier's output exactly
if grep -q "Attestation process outcome: prover intact" "$VERIFIER_LOG"; then
    log "PASS: the Verifier reports 'prover intact' (identical final hashes, all responses correct)."
    log "Full logs: QEMU=$QEMU_LOG  Verifier=$VERIFIER_LOG"
    exit 0
elif grep -q "Attestation process outcome: prover not intact" "$VERIFIER_LOG"; then
    log "FAIL: the Verifier reports 'prover not intact'."
    log "Full logs: QEMU=$QEMU_LOG  Verifier=$VERIFIER_LOG"
    exit 1
else
    log "FAIL: no attestation outcome found in the Verifier log (QEMU timeout, QEMU_EXIT=$QEMU_EXIT? connection never established?)."
    log "Full logs: QEMU=$QEMU_LOG  Verifier=$VERIFIER_LOG"
    exit 2
fi
