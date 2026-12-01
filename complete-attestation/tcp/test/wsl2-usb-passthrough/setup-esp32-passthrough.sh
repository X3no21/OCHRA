#!/bin/bash
# Attaches the ESP32 USB-serial bridge to WSL2 and, optionally, forwards the Verifier port
# from Windows. See README.md for the one-time setup.
set -euo pipefail

DEVICE_FILTER="CP210x"
VERIFIER_PORT=8080
SETUP_PORT_FORWARD=0

usage() {
    cat <<'EOF'
Usage: ./setup-esp32-passthrough.sh [options]

Options:
  --device-filter STRING   Substring to match in `usbipd list` output (default: "CP210x").
                           Use "CH340" for boards with a WCH USB-UART bridge instead.
  --forward-port PORT      Also set up a Windows-side port-forward (0.0.0.0:PORT -> this
                            WSL2 instance's current IP) plus a matching inbound firewall
                            rule, so a physical ESP32 on Wi-Fi can reach a Verifier running
                            inside WSL2. Default port if given with no value: 8080.
  -h, --help               Show this help.

Examples:
  ./setup-esp32-passthrough.sh
  ./setup-esp32-passthrough.sh --forward-port 8080
  ./setup-esp32-passthrough.sh --device-filter CH340
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --device-filter) DEVICE_FILTER="$2"; shift 2 ;;
        --forward-port) SETUP_PORT_FORWARD=1; VERIFIER_PORT="${2:-8080}"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1" >&2; usage; exit 1 ;;
    esac
done

if ! grep -qi microsoft /proc/version 2>/dev/null; then
    echo "This script must be run inside WSL2 (couldn't confirm from /proc/version)." >&2
    exit 1
fi

if ! command -v powershell.exe >/dev/null 2>&1; then
    echo "powershell.exe not found in PATH -- is WSL interop enabled?" >&2
    exit 1
fi

if ! powershell.exe -NoProfile -Command "usbipd --version" >/dev/null 2>&1; then
    echo "usbipd-win doesn't seem to be installed on the Windows host." >&2
    echo "Install it from https://github.com/dorssel/usbipd-win/releases (or 'winget install usbipd') and re-run." >&2
    exit 1
fi

echo "Looking for a USB device matching '$DEVICE_FILTER'..."
LIST_OUTPUT=$(powershell.exe -NoProfile -Command "usbipd list" 2>/dev/null)
BUSID=$(echo "$LIST_OUTPUT" | grep -i "$DEVICE_FILTER" | awk '{print $1}' | head -1)

if [ -z "$BUSID" ]; then
    echo "No device matching '$DEVICE_FILTER' found. Full 'usbipd list' output:" >&2
    echo "$LIST_OUTPUT" >&2
    echo "Plug in the board, or pass a different --device-filter (e.g. CH340)." >&2
    exit 1
fi
echo "Found device at BUSID $BUSID"

echo "Binding (harmless if already bound/shared)..."
powershell.exe -NoProfile -Command "usbipd bind --busid $BUSID" 2>&1 | grep -vi "already shared" || true

echo "Attaching to this WSL2 instance..."
powershell.exe -NoProfile -Command "usbipd attach --wsl --busid $BUSID"

sleep 3

TTY=$(ls /dev/ttyUSB* 2>/dev/null | head -1 || true)
if [ -z "$TTY" ]; then
    echo "Device attached but no /dev/ttyUSB* appeared. Check 'dmesg | tail' for driver errors" >&2
    echo "(missing cp210x/ch341 kernel module is the usual cause)." >&2
    exit 1
fi
echo "Device available at $TTY"

if ! groups | grep -qw dialout; then
    echo "Adding $USER to the 'dialout' group (needed for serial port access without sudo)..."
    sudo usermod -a -G dialout "$USER"
    echo "Log out/in (or run 'newgrp dialout' in new shells) for this to take effect."
else
    echo "$USER is already in the 'dialout' group."
fi

if [ "$SETUP_PORT_FORWARD" = "1" ]; then
    WSL_IP=$(hostname -I | awk '{print $1}')
    echo "Setting up Windows port-forward: 0.0.0.0:$VERIFIER_PORT -> $WSL_IP:$VERIFIER_PORT"
    powershell.exe -NoProfile -Command "netsh interface portproxy delete v4tov4 listenport=$VERIFIER_PORT listenaddress=0.0.0.0" >/dev/null 2>&1 || true
    powershell.exe -NoProfile -Command "netsh interface portproxy add v4tov4 listenport=$VERIFIER_PORT listenaddress=0.0.0.0 connectport=$VERIFIER_PORT connectaddress=$WSL_IP"
    powershell.exe -NoProfile -Command "if (-not (Get-NetFirewallRule -DisplayName 'OHCRA Verifier' -ErrorAction SilentlyContinue)) { New-NetFirewallRule -DisplayName 'OHCRA Verifier' -Direction Inbound -Action Allow -Protocol TCP -LocalPort $VERIFIER_PORT | Out-Null }"
    WIN_LAN_IPS=$(powershell.exe -NoProfile -Command "(Get-NetIPAddress -AddressFamily IPv4 | Where-Object { \$_.InterfaceAlias -notlike '*Loopback*' -and \$_.IPAddress -notlike '169.254.*' }).IPAddress" 2>/dev/null)
    echo "Port-forward configured. Point the Prover firmware's CONFIG_EXAMPLE_VERIFIER_IP_ADDRESS"
    echo "at whichever of these Windows host IPs is on the same network as the ESP32's Wi-Fi:"
    echo "$WIN_LAN_IPS" | sed 's/^/  - /'
    echo "Note: WSL2's internal IP ($WSL_IP) changes across Windows restarts (not usually across"
    echo "USB reattach), so re-run with --forward-port after a reboot to refresh the mapping."
fi

echo "Done."
