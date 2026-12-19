# tools/bench: driving the board and the scope from WSL

These are the helper scripts the orchestrator used for the cycle-14 bench gate. Commands go to the
board over USB serial. Captures come from the PicoScope 4425A through `tools/capture/pico_capture.py`.

## One-time setup (WSL on Windows)

1. **Attach the board to WSL** (ESP32-S3, VID 303a). From WSL:
   `"/mnt/c/Program Files/usbipd-win/usbipd.exe" attach --wsl --busid <BUSID> --auto-attach`.
   Run it in the background; it re-attaches after every reset or flash.
   - `usbipd.exe list` shows the BUSID. It was 1-9 on the user's PC.
   - **Leave the scope on Windows**; do not attach it to WSL.
2. **Give the serial port open permissions.** Use a udev rule on the tty subsystem only:
   `SUBSYSTEM=="tty", ATTRS{idVendor}=="303a", MODE:="0666"`.
   A rule matching `SUBSYSTEMS=="usb"` also matches the raw USB node and breaks symlinks.
3. **Scope side:** Windows Python needs `picosdk` and `numpy`: `python.exe -m pip install --user picosdk numpy`.
   Then set `export PICO_PY=/mnt/c/Users/<you>/AppData/Local/Programs/Python/Python313/python.exe`.
   The driver DLLs come from the PicoScope 7 install folder, which is the default `PICO_SDK_DIR`.

## Serial session

| Script | Use |
|---|---|
| `port.sh` | Prints the `/dev/ttyACM*` node whose USB vendor is 303a. |
| `serd.py <port> <fifo> <log>` | Persistent session. It opens the port once and forwards each line written to the FIFO. Everything the board prints is appended to the log. |
| `send.sh "<line>" [wait_s]` | Sends one text line and prints the reply. It uses `BENCH_DIR`, which defaults to `/tmp/signalgen-bench` and must hold `serd.fifo` and `serd.log`. |

To start the session:

```
export BENCH_DIR=/tmp/signalgen-bench; mkdir -p $BENCH_DIR
~/.platformio/penv/bin/python -I tools/bench/serd.py $(tools/bench/port.sh) $BENCH_DIR/serd.fifo $BENCH_DIR/serd.log &
tools/bench/send.sh "STAT"
```

**Rules learned the hard way**
- **Opening the port always resets the board** (`rst:0x15 USB_UART_CHIP_RESET`), even with DTR and RTS low. Keep one session open; every new open gives a fresh boot log.
- **Send whole text lines only**: `RPM 3000`, `SELECT <key>`, `SWEEP lo hi mode us`, `STAT`, `START`, `STOP`, `STALLTEST`, `ISRCOST`, `LIST`.
  - Letters are buffered until the newline.
  - An unknown word is executed letter by letter as legacy one-byte opcodes. For example, `S` plus the next byte selects and saves a pattern.
  - **Never batch single letters.**
- **Raw bytes:** a FIFO line `!hex 53 05` makes `serd.py` send those bytes with no line end (for `S`+byte, `r`+6 bytes, `c`+21 bytes). Added in cycle 15.
- **Stop the session before flashing or using esptool**: the port is exclusive.
- **Flashing:**
  - `pio run -t upload` is safe since cycle 14. The NVS partition was shrunk so `boot_app0.bin` at 0xE000 no longer overwrites settings.
  - **For app-only flashing** (bisects): `esptool.py --chip esp32s3 -p <port> write_flash 0x10000 firmware.bin`.

## Scope captures

`pc.sh <block|stream> ...` runs `tools/capture/pico_capture.py` on Windows Python and converts the `--out`, `--report` and `--edges-out` paths. See `tools/capture/README.md` for the subcommands.

- **Close PicoScope 7 first.** Access is exclusive; the open call returns status 3 while it runs.
- **Channels:** A = crank (GPIO 17), B = cam (GPIO 9), with x1 probes, DC coupling and ±5 V.
- **4425A timebases, measured with two channels:**
  - tb 0 and 1 are invalid;
  - tb 2 = 10 ns;
  - tb ≥ 3 = (tb − 2) × 20 ns (tb 7 = 100 ns, 15 = 260 ns, 52 = 1 µs, 177 = 3.5 µs).

  `tools/capture/README.md` and the `pico_capture.py` help text use this formula (corrected in cycle 15).
- **Timebases that fit:** CSV export is capped at 200,000 samples. Choose tb so the window holds at least one full revolution: about 700 ms at 100 RPM, 120 ms at 600 RPM, 40 ms at 3000 RPM.
- **Trap:** PicoScope's own "Frequency" on a missing-tooth crank includes the gap, so a 60-2 crank reads 58/60 × RPM. Take RPM from the median tooth period.
- **Ringing:** dips to −0.4 V on edges are probe ground-lead ringing. Fit a ground spring for edge measurements.
- **Low-pass:** PicoScope 7's per-channel low-pass filter once made the crank look sinusoidal at high RPM. SDK captures do not apply it.

## Bench rules

The serial-session and scope rules above apply (one persistent session, whole lines only, stop the
session before flashing, close PicoScope 7 first). In addition:

- Measurement verdicts come from the analysis tools (`tools/capture/`), never from a screenshot.
- Before bench work, record the user's saved device settings; restore them afterwards.
- Before a timing capture, confirm the generator state over serial (running, sweep off).
- Raw captures and firmware images stay local; commit only reports and logs. Never force-add
  ignored files.
- Redact secrets (for example the SoftAP password) from serial logs before committing.
