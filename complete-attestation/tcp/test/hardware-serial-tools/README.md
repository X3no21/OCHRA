# Hardware serial tools

Small helpers for working with a real (not QEMU-emulated) ESP32 over its USB-serial
connection, used when validating the Prover firmware on physical hardware (see
`../../prover/README.md` for the real-hardware build, and `../wsl2-usb-passthrough/` if the
board needs to be attached to WSL2 first).

## Requirements

Both scripts need `esptool`/`pyserial`, which are already present in the Python virtualenv
ESP-IDF's `export.sh` sets up (e.g. `~/.espressif/python_env/idf<version>_py<pyver>_env/bin/python`).
Either activate that environment, or invoke the scripts with its `python` directly:

```
~/.espressif/python_env/idf6.0_py3.12_env/bin/python reset_and_capture.py ...
```

## `reset_and_capture.py`

Resets the board (the same RTS-pulse auto-reset sequence `esptool`/`idf.py monitor` use) and
captures its serial output for a fixed duration, in one process. Composing separate
`esptool`/`stty`/`cat` calls for this is a common source of races (ROM bootloader runs at
74880 baud, the app at 115200; a reset landing after the reader has already started or exited
silently truncates the capture) -- this avoids all of that.

```
python3 reset_and_capture.py /dev/ttyUSB0 90 /tmp/capture.log
```

Captures 90 seconds of output right after reset into `/tmp/capture.log`.

## `chunked_read_flash.sh`

Dumps a range of the board's flash in small chunks, retrying each chunk independently rather
than the whole read. Plain `esptool read-flash` can fail mid-transfer on a flaky serial link --
in this project's WSL2/USB-over-IP setup, sustained bulk transfers occasionally hit USB `urb`
errors that corrupt a single-shot read of anything more than a couple hundred KB, especially
during long sessions. Splitting into ~128 KB chunks (configurable) and retrying just the
failed one is far more reliable, and `--usb-busid` lets it detach/reattach the USB device via
`usbipd` if a chunk keeps failing (a link that has degraded within a session often recovers
after a fresh attach).

```
./chunked_read_flash.sh 0x10000 1048576 ../../verifier/partition.bin
./chunked_read_flash.sh 0x10000 1048576 ../../verifier/partition.bin --chunk-size 32768 --usb-busid 4-4
```

This is primarily how `../../verifier/partition.bin` (the Verifier's reference copy of the
Prover's flashed memory) should be regenerated after flashing a new Prover build for real
hardware -- see `../../prover/README.md` and `../../verifier/README.md`.
