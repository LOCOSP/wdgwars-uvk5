#!/usr/bin/env python3
"""Host client for the WDGWARS UART protocol (see PROTOCOL.md). Receive-side only.

  k5host.py PORT hello
  k5host.py PORT stream [seconds]            RSSI, squelch and state lines
  k5host.py PORT tune MHZ [fm|am|usb] [wide|narrow]
  k5host.py PORT sweep START_MHZ STEP_MHZ [points<=64]
  k5host.py PORT aprs [seconds]              enter APRS mode and print decoded packets

Needs pyserial. Frequencies on the wire are integers in 10 Hz units.
"""
import binascii, struct, sys, time
import serial

XOR = bytes.fromhex("166c14e62e910d402135d5401303e980")
MODES = {"fm": 0, "am": 1, "usb": 2}
WIDTHS = {"wide": 0, "narrow": 1}


def obf(data):
    return bytes(x ^ XOR[i % 16] for i, x in enumerate(data))


def frame(command, data):
    payload = struct.pack("<HH", command, len(data)) + data
    crc = struct.pack("<H", binascii.crc_hqx(payload, 0))
    return b"\xab\xcd" + struct.pack("<H", len(payload)) + obf(payload + crc) + b"\xdc\xba"


def lines(port, seconds, stop=()):
    buf, end = b"", time.time() + seconds
    while time.time() < end:
        buf += port.read(256)
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            i = raw.find(b"K5,")
            if i < 0:
                continue
            text = raw[i:].decode("ascii", "replace").strip()
            yield text
            if text.split(",")[1] in stop:
                return


def units(mhz):
    return int(round(float(mhz) * 100000))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    port = serial.Serial(sys.argv[1], 38400, timeout=0.05)
    port.reset_input_buffer()
    what, args = sys.argv[2], sys.argv[3:]
    if what == "hello":
        port.write(frame(0x0514, struct.pack("<I", int(time.time()) & 0xFFFFFFFF)))
        time.sleep(0.4)
        buf = port.read(200)
        i = buf.find(b"\xab\xcd")
        if i < 0:
            sys.exit("no reply")
        size = struct.unpack("<H", buf[i + 2:i + 4])[0]
        body = obf(buf[i + 4:i + 4 + size])
        print(body[4:20].split(b"\0")[0].decode("ascii", "replace"))
    elif what == "stream":
        port.write(frame(0x0701, struct.pack("<BH", 11, 250)))
        for text in lines(port, float(args[0]) if args else 10):
            print(text, flush=True)
        port.write(frame(0x0701, struct.pack("<BH", 0, 0)))
    elif what == "tune":
        mode = MODES[args[1]] if len(args) > 1 else 0
        width = WIDTHS[args[2]] if len(args) > 2 else 1
        port.write(frame(0x0702, struct.pack("<IBB", units(args[0]), mode, width)))
        for text in lines(port, 1.5, ("TUNE", "ERR")):
            print(text)
    elif what == "sweep":
        start, step = units(args[0]), units(args[1])
        count = int(args[2]) if len(args) > 2 else 64
        port.write(frame(0x0704, struct.pack("<IIBBB", start, step, count, 0, 1)))
        for text in lines(port, 3, ("SWEEP", "ERR")):
            field = text.split(",")
            if field[1] != "SWEEP":
                print(text)
                continue
            for n in range(int(field[4])):
                value = int(field[5][2 * n:2 * n + 2], 16)
                level = "no reading" if value == 0 else "%d dBm" % (value - 160)
                print("%10.5f MHz  %s" % ((start + n * step) / 100000, level))
    elif what == "aprs":
        port.write(frame(0x0703, b"\x01"))
        for text in lines(port, float(args[0]) if args else 3600):
            print(time.strftime("%H:%M:%S"), text, flush=True)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
