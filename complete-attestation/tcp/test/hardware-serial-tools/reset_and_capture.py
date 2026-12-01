#!/usr/bin/env python3
"""Resets an ESP32 through RTS and captures its serial output for a fixed time.

Usage: python3 reset_and_capture.py <port> <duration_seconds> <output_file> [--baud BAUD]
"""
import argparse
import time

import serial

ENROLLMENT_COPIES = 2  # the Prover prints the dump this many times; see print_enrollment_data


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("duration_seconds", type=float, help="How long to capture for")
    parser.add_argument("output_file", help="Path to write the captured bytes to")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200)")
    args = parser.parse_args()

    ser = serial.Serial(args.port, args.baud, timeout=0.05)

    ser.dtr = False
    ser.rts = True
    time.sleep(0.1)
    ser.rts = False
    time.sleep(0.1)

    end_time = time.time() + args.duration_seconds
    hard_deadline = end_time + 2 * args.duration_seconds
    captured = bytearray()

    with open(args.output_file, "wb") as f:
        while True:
            now = time.time()
            copies_done = captured.count(b"===ENROLLMENT_END===")
            in_progress = b"===ENROLLMENT_BEGIN===" in captured and copies_done < ENROLLMENT_COPIES

            if now >= hard_deadline or (now >= end_time and not in_progress):
                break

            data = ser.read(65536)

            if data:
                captured.extend(data)
                f.write(data)

                if captured.count(b"===ENROLLMENT_END===") >= ENROLLMENT_COPIES:
                    break

        f.flush()

    ser.close()


if __name__ == "__main__":
    main()
