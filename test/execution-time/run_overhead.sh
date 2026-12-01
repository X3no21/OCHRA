#!/bin/bash
# Concurrent-overhead experiment on real hardware (1 MB layout, sdkconfig.defaults.overhead).
#
# Usage: ./run_overhead.sh [samples-per-condition]     (default 30, as in the paper)
set -euo pipefail

SAMPLES="${1:-30}"
PORT="${PORT:-/dev/ttyUSB0}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$HERE/../.." && pwd)"
PROVER_DIR="$REPO_ROOT/complete-attestation/tcp/prover"

echo "=== preflight ==="
if [ ! -e "$PORT" ]; then
    echo "ERROR: $PORT is missing; attach the board to WSL (usbipd attach --wsl --busid <id>)" >&2
    exit 1
fi

# the hotspot may have given the PC a new IP: check it before building
CONFIGURED_IP="$(grep -oP 'CONFIG_EXAMPLE_VERIFIER_IP_ADDRESS="\K[0-9.]+' "$PROVER_DIR/sdkconfig.defaults.real_hw")"
CURRENT_IP="$(powershell.exe -NoProfile -c "(Get-NetIPAddress -InterfaceAlias 'Wi-Fi' -AddressFamily IPv4).IPAddress" 2>/dev/null | tr -d '\r' | head -1)"
echo "  firmware points at $CONFIGURED_IP, the PC's Wi-Fi address is ${CURRENT_IP:-unknown}"
if [ "$CONFIGURED_IP" != "$CURRENT_IP" ]; then
    echo "ERROR: update CONFIG_EXAMPLE_VERIFIER_IP_ADDRESS in $PROVER_DIR/sdkconfig.defaults.real_hw to $CURRENT_IP" >&2
    exit 1
fi

# keep the previous samples
if [ -f "$HERE/data.csv" ]; then
    BACKUP="$HERE/data-$(date +%Y%m%d-%H%M%S).csv"
    cp "$HERE/data.csv" "$BACKUP"
    echo "  previous samples kept in $(basename "$BACKUP")"
fi

MODE=overhead "$REPO_ROOT/test/performance-sweep/run_memory_config.sh" \
    overhead-1-mb-memory sdkconfig.defaults.overhead 1048576 "$SAMPLES"

echo "=== regenerating the figure ==="
python3 "$HERE/generate_graph.py"
echo "=== results ==="
cat "$HERE/stats.txt"
