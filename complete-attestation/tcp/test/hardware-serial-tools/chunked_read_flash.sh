#!/bin/bash
# Reads an ESP32 flash range in small chunks, retrying each one (esptool's single read
# fails on flaky links). Mostly used to regenerate the Verifier's partition.bin.
#
# Usage: ./chunked_read_flash.sh <start_addr_hex> <total_size_bytes> <output_file> [options]
#   e.g. ./chunked_read_flash.sh 0x10000 1048576 ../../verifier/partition.bin
set -euo pipefail

if [ $# -lt 3 ]; then
    echo "Usage: $0 <start_addr_hex> <total_size_bytes> <output_file> [--port PORT] [--chunk-size BYTES] [--usb-busid BUSID]" >&2
    exit 1
fi

START_ADDR=$1
TOTAL_SIZE=$2
OUT_FILE=$3
shift 3

PORT="/dev/ttyUSB0"
CHUNK_SIZE=131072  # 128KB; drop to e.g. 32768 if a link is especially unreliable
USB_BUSID=""       # if set, a chunk failing repeatedly triggers `usbipd detach`+`attach` on this BUSID

while [ $# -gt 0 ]; do
    case "$1" in
        --port) PORT="$2"; shift 2 ;;
        --chunk-size) CHUNK_SIZE="$2"; shift 2 ;;
        --usb-busid) USB_BUSID="$2"; shift 2 ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

# no BUSID given: look the bridge up by name (WSL2 only)
if [ -z "$USB_BUSID" ] && command -v powershell.exe > /dev/null 2>&1; then
    USB_BUSID="$(powershell.exe -NoProfile -Command "usbipd list" 2>/dev/null | tr -d '\r' | awk '/CP210x/ && $1 ~ /^[0-9]+-[0-9]+$/ {print $1; exit}')"
fi

TMP_DIR=$(mktemp -d)
trap 'rm -rf "$TMP_DIR"' EXIT

offset=$((START_ADDR))
remaining=$TOTAL_SIZE
chunk_idx=0

while [ "$remaining" -gt 0 ]; do
    size=$CHUNK_SIZE
    if [ "$remaining" -lt "$CHUNK_SIZE" ]; then
        size=$remaining
    fi

    chunk_file="$TMP_DIR/chunk_$(printf '%04d' $chunk_idx).bin"
    attempt=1
    max_attempts=12
    ok=false

    while [ $attempt -le $max_attempts ]; do
        printf "chunk %d: offset=0x%x size=%d attempt=%d\n" "$chunk_idx" "$offset" "$size" "$attempt"
        if python -m esptool --port "$PORT" read-flash "$offset" "$size" "$chunk_file" > /tmp/esptool_chunk.log 2>&1; then
            actual_size=$( [ -f "$chunk_file" ] && wc -c < "$chunk_file" | tr -d " " || echo 0 )
            if [ "$actual_size" -eq "$size" ]; then
                ok=true
                break
            fi
        fi
        echo "  retry (last attempt failed or size mismatch)"
        if [ -n "$USB_BUSID" ] && [ $((attempt % 3)) -eq 0 ]; then
            echo "  refreshing USB attach on BUSID $USB_BUSID (link seems to have degraded)..."
            powershell.exe -NoProfile -Command "usbipd detach --busid $USB_BUSID; Start-Sleep -Seconds 1; usbipd attach --wsl --busid $USB_BUSID" > /dev/null 2>&1
            sleep 3
        fi
        attempt=$((attempt + 1))
        sleep 2
    done

    if [ "$ok" != "true" ]; then
        echo "FAILED chunk at offset 0x$(printf '%x' "$offset") after $max_attempts attempts" >&2
        tail -5 /tmp/esptool_chunk.log >&2
        exit 1
    fi

    offset=$((offset + size))
    remaining=$((remaining - size))
    chunk_idx=$((chunk_idx + 1))
done

cat "$TMP_DIR"/chunk_*.bin > "$OUT_FILE"
echo "DONE: wrote $(wc -c < "$OUT_FILE" | tr -d " ") bytes to $OUT_FILE"
