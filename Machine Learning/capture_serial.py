# Saves the logger's CSV rows to data.csv and sends your label commands.
#   pip install pyserial
#   python capture_serial.py COM3            (Windows)
#   python capture_serial.py /dev/ttyUSB0    (Linux/macOS: /dev/cu.usbserial-*)
# Close the Arduino Serial Monitor first. Type  coffee,1  or  stop  + Enter.
# Ctrl+C quits.
import sys
import threading
import serial

HEADER = "label,session,temp,hum,pres,co2,g200,g260,g320"
FIELDS = HEADER.count(",") + 1

ser = serial.Serial(sys.argv[1], 115200, timeout=1)
out = open("data.csv", "a+")
out.seek(0, 2)
if out.tell() == 0:
    out.write(HEADER + "\n")
    out.flush()

rows = 0

def reader():
    global rows
    while True:
        line = ser.readline().decode(errors="ignore").strip()
        if not line or line == HEADER:
            continue
        if line.count(",") == FIELDS - 1:
            out.write(line + "\n")
            out.flush()
            rows += 1
            if rows % 10 == 0:
                print(f"{rows} rows saved, latest: {line}")
        else:
            print(line)

threading.Thread(target=reader, daemon=True).start()
print("Type  label,session  to start logging (e.g. coffee,1) or  stop")
try:
    for cmd in sys.stdin:
        ser.write((cmd.strip() + "\n").encode())
except KeyboardInterrupt:
    pass
out.close()
