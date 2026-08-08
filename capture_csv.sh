#!/bin/sh
set -eu

PORT="${1:-/dev/cu.usbserial-120}"
OUT="${2:-motor_log_$(date +%Y%m%d_%H%M%S).csv}"

python3 - "$PORT" "$OUT" <<'PY'
import os
import re
import sys
import time
import termios

port = sys.argv[1]
out_path = sys.argv[2]
valid_line = re.compile(r"^\d+,[A-Za-z0-9_+ -]+,\d{1,3},\d+\.\d{2},-?\d+\.\d$")

def configure_serial(fd):
    attrs = termios.tcgetattr(fd)
    attrs[0] = 0
    attrs[1] = 0
    attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    attrs[2] &= ~termios.HUPCL
    attrs[3] = 0
    attrs[4] = termios.B115200
    attrs[5] = termios.B115200
    attrs[6][termios.VMIN] = 0
    attrs[6][termios.VTIME] = 1
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    termios.tcflush(fd, termios.TCIOFLUSH)

print(f"Listening on {port} at 115200 baud")
print(f"Saving valid CSV rows to {out_path}")
print("Do not press RESET while this script is running. Press Ctrl-C to stop.")

fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
configure_serial(fd)

buffer = b""
saved = 0

try:
    with open(out_path, "w", encoding="ascii", newline="") as out:
        out.write("time_ms,source,duty_percent,voltage_v,rpm\n")
        out.flush()

        while True:
            try:
                data = os.read(fd, 256)
            except BlockingIOError:
                data = b""

            if data:
                buffer += data
                while b"\n" in buffer:
                    raw, buffer = buffer.split(b"\n", 1)
                    text = raw.decode("ascii", errors="ignore").strip()

                    if text == "time_ms,source,duty_percent,voltage_v,rpm":
                        continue

                    if valid_line.match(text):
                        out.write(text + "\n")
                        out.flush()
                        saved += 1
                        print(f"{saved:06d}: {text}")

            time.sleep(0.02)
except KeyboardInterrupt:
    print(f"\nStopped. Saved {saved} rows to {out_path}")
finally:
    os.close(fd)
PY
