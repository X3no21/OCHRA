# Attaching a real ESP32 to WSL2

Testing the C firmware against physical hardware (as opposed to QEMU, see `../README.md`)
requires the ESP32's USB-serial connection to be visible inside WSL2, and -- if the Verifier
also runs inside WSL2 -- a way for the board, connected over Wi-Fi, to reach it through
Windows' networking. This directory automates both.

## One-time host setup (Windows side)

1. Install [usbipd-win](https://github.com/dorssel/usbipd-win) (or `winget install usbipd`).
   This is what makes a USB device attached to Windows attachable to a WSL2 instance.
2. WSL2's kernel already ships the `vhci-hcd` and `cp210x`/`ch341` USB-serial drivers needed on
   the Linux side, so no extra kernel modules should be needed for a stock WSL2 install.

## Usage

From this directory, with the ESP32 plugged into the Windows host over USB:

```
./setup-esp32-passthrough.sh
```

This finds the board's USB device (by matching `usbipd list` output, default filter `CP210x`;
pass `--device-filter CH340` for boards using that bridge instead), binds and attaches it to
the current WSL2 instance, waits for `/dev/ttyUSBx` to appear, and adds the current user to
the `dialout` group if needed (required to open the serial port without `sudo`).

If the Verifier (`../../verifier`) will also run inside WSL2, and the Prover firmware connects
to it over Wi-Fi from the physical board (`CONFIG_EXAMPLE_VERIFIER_IP_ADDRESS` in the Prover's
`sdkconfig`), WSL2's own IP isn't reachable from the LAN -- Windows needs to forward a port to
it. Add `--forward-port <port>` (default 8080, matching `CONFIG_EXAMPLE_VERIFIER_PORT`) to also
set this up:

```
./setup-esp32-passthrough.sh --forward-port 8080
```

This adds a `netsh interface portproxy` rule forwarding `0.0.0.0:<port>` on the Windows host to
WSL2's current internal IP, plus a matching inbound firewall rule (`OHCRA Verifier`), and prints
the Windows host's LAN-facing IP addresses -- point the Prover's `CONFIG_EXAMPLE_VERIFIER_IP_ADDRESS`
at whichever one is on the same network as the ESP32's Wi-Fi.

Both the USB attach and the port-forward may need to be redone after a Windows reboot (WSL2's
internal IP can change) or after physically unplugging/replugging the board; just re-run the
script.

## Manual equivalent (if the script doesn't apply to your setup)

```powershell
# Windows PowerShell (as Administrator for netsh/firewall steps)
usbipd list                                   # find the BUSID of the ESP32's bridge
usbipd bind --busid <BUSID>                   # once per device
usbipd attach --wsl --busid <BUSID>

# only if the Verifier runs inside WSL2 and the Prover reaches it over Wi-Fi:
netsh interface portproxy add v4tov4 listenport=8080 listenaddress=0.0.0.0 connectport=8080 connectaddress=<WSL2_IP>
New-NetFirewallRule -DisplayName "OHCRA Verifier" -Direction Inbound -Action Allow -Protocol TCP -LocalPort 8080
```

```bash
# inside WSL2
ls /dev/ttyUSB*                # confirm the board showed up
sudo usermod -a -G dialout $USER    # if you get a permission-denied opening the port
```

## Once attached

Build and flash as usual from `../../prover` (see its README for `sdkconfig.defaults.*`
variants), then run a serial monitor -- either `idf.py -p /dev/ttyUSB0 monitor`, or the
atomic reset+capture helper in `../hardware-serial-tools` if you need a scripted capture
rather than an interactive session.
