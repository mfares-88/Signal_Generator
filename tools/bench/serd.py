# Persistent serial session: opens once (one reset), then forwards lines from a FIFO
# to the board and appends everything the board prints to a log.
import os, sys, time, serial, threading
port, fifo, log = sys.argv[1], sys.argv[2], sys.argv[3]
s = serial.Serial(); s.port = port; s.baudrate = 921600; s.timeout = 0.1
s.dtr = False; s.rts = False; s.open()
lf = open(log, "ab", buffering=0)
def reader():
    while True:
        try: b = s.read(4096)
        except Exception as e:
            lf.write(f"\n[serd] read error {e}\n".encode()); os._exit(1)
        if b: lf.write(b)
threading.Thread(target=reader, daemon=True).start()
if not os.path.exists(fifo): os.mkfifo(fifo)
while True:
    with open(fifo) as f:
        for line in f:
            line = line.strip()
            if not line: continue
            lf.write(f"\n[serd {time.strftime('%T')}] > {line}\n".encode())
            if line.startswith("!hex "):
                # Raw bytes, no line end: "!hex 53 07" sends 0x53 0x07 (for S+byte, r+6, c+21).
                try: raw = bytes(int(t, 16) for t in line[5:].split())
                except ValueError:
                    lf.write(b"[serd] bad !hex line, nothing sent\n"); continue
                s.write(raw); s.flush(); continue
            s.write((line + "\n").encode()); s.flush()
