#!/usr/bin/env python3
"""Extracts the Prover's enrollment dump from a serial log into the binary file the Verifier loads.

The Prover prints every line twice with its index, because the UART drops a few characters on a long
dump; a line is taken from whichever copy arrived intact.
"""
import re
import sys

BEGIN_MARKER = '===ENROLLMENT_BEGIN==='
END_MARKER = '===ENROLLMENT_END==='
COUNT_PATTERN = re.compile(r'^===ENROLLMENT_COUNT=(\d+)===$')
LINE_PATTERN = re.compile(r'^([0-9a-f]{4}):([0-9a-f]+)$')
LINE_WIDTH_CHARS = 64


def extract_enrollment_hex(log_path):
    """Rebuilds the dump from the two copies in the log, keeping only intact lines."""
    with open(log_path, 'r', errors='replace') as log_file:
        lines = log_file.read().splitlines()

    total_lines = None
    by_index = {}

    for raw in lines:
        line = raw.strip()

        count_match = COUNT_PATTERN.match(line)

        if count_match:
            total_lines = int(count_match.group(1))
            continue

        line_match = LINE_PATTERN.match(line)

        if not line_match:
            continue

        index = int(line_match.group(1), 16)
        payload = line_match.group(2)

        if len(payload) % 2 != 0:
            continue

        if len(payload) == LINE_WIDTH_CHARS or (total_lines is not None and index == total_lines - 1):
            by_index.setdefault(index, payload)

    if total_lines is None:
        raise ValueError(f'No {BEGIN_MARKER}/{END_MARKER} block with a line count found in {log_path}')

    missing = [i for i in range(total_lines) if i not in by_index]

    if missing:
        raise ValueError(
            f'{len(missing)} of {total_lines} lines were lost in every copy of the dump '
            f'(first missing: {missing[:5]})'
        )

    return ''.join(by_index[i] for i in range(total_lines))


def main():
    if len(sys.argv) != 3:
        print(f'Usage: {sys.argv[0]} <serial_log_path> <output_bin_path>', file=sys.stderr)
        sys.exit(1)

    log_path, output_path = sys.argv[1], sys.argv[2]
    hex_data = extract_enrollment_hex(log_path)
    raw_bytes = bytes.fromhex(hex_data)

    with open(output_path, 'wb') as output_file:
        output_file.write(raw_bytes)

    print(f'Wrote {len(raw_bytes)} bytes of enrollment data to {output_path}')


if __name__ == '__main__':
    main()
