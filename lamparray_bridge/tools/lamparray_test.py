#!/usr/bin/env python3
"""Drive the bridge the way Windows Dynamic Lighting would, from any computer it is plugged into.

    pip install hidapi
    python3 lamparray_test.py info              # lamp count, bounding box, every lamp's position
    python3 lamparray_test.py solid 255 0 0     # one colour on all lamps, held until Ctrl-C
    python3 lamparray_test.py rainbow           # moving rainbow laid out by lamp X position
    python3 lamparray_test.py chase             # one white lamp running along the IDs
    python3 lamparray_test.py bench             # how many full per-lamp frames per second get through

Control is handed back (AutonomousMode on) when the script exits.
"""

import colorsys
import struct
import sys
import time

import hid

VID, PID = 0x1209, 0x0001
MULTI_MAX = 10  # LAMP_MULTI_MAX in LampArray.h

REPORT_ARRAY, REPORT_REQUEST, REPORT_RESPONSE, REPORT_MULTI, REPORT_RANGE, REPORT_CONTROL = range(1, 7)


class LampArray:
    def __init__(self):
        self.dev = hid.device()
        self.dev.open(VID, PID)
        raw = bytes(self.dev.get_feature_report(REPORT_ARRAY, 64))
        self.count, self.width, self.height, self.depth, self.kind, self.min_interval = struct.unpack_from("<HIIIII", raw, 1)

    def lamps(self):
        self.dev.send_feature_report(struct.pack("<BH", REPORT_REQUEST, 0))
        out = []
        for _ in range(self.count):
            raw = bytes(self.dev.get_feature_report(REPORT_RESPONSE, 64))
            out.append(struct.unpack_from("<HIIIIIBBBBBB", raw, 1))
        return out

    def control(self, host):
        self.dev.send_feature_report(bytes([REPORT_CONTROL, 0 if host else 1]))

    def fill(self, r, g, b):
        self.dev.send_feature_report(struct.pack("<BBHHBBBB", REPORT_RANGE, 1, 0, self.count - 1, r, g, b, 255))

    def frame(self, colors):
        """colors: one (r, g, b) per lamp"""
        for start in range(0, self.count, MULTI_MAX):
            chunk = colors[start:start + MULTI_MAX]
            ids = list(range(start, start + len(chunk))) + [0] * (MULTI_MAX - len(chunk))
            rgbi = b"".join(bytes([r, g, b, 255]) for r, g, b in chunk).ljust(MULTI_MAX * 4, b"\0")
            last = start + MULTI_MAX >= self.count
            self.dev.send_feature_report(struct.pack(f"<BBB{MULTI_MAX}H", REPORT_MULTI, len(chunk), 1 if last else 0, *ids) + rgbi)


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "info"
    array = LampArray()
    print(f"{array.count} lamps, box {array.width / 1000:.0f} x {array.height / 1000:.0f} x {array.depth / 1000:.0f} mm, "
          f"kind {array.kind}, min interval {array.min_interval} us")
    lamps = array.lamps()
    if mode == "info":
        for lamp in lamps:
            print(f"  lamp {lamp[0]:3}: x {lamp[1] / 1000:7.1f}  y {lamp[2] / 1000:7.1f}  z {lamp[3] / 1000:7.1f} mm, "
                  f"latency {lamp[4]} us, purposes {lamp[5]:#x}, levels {lamp[6:10]}, programmable {lamp[10]}")
        return

    array.control(True)
    try:
        if mode == "solid":
            array.fill(*(int(v) for v in sys.argv[2:5]))
            while True:
                time.sleep(1)
        elif mode == "rainbow":
            while True:
                t = time.time() / 4
                array.frame([tuple(int(c * 255) for c in colorsys.hsv_to_rgb((lamp[1] / max(array.width, 1) + t) % 1, 1, 1)) for lamp in lamps])
                time.sleep(array.min_interval / 1e6)
        elif mode == "chase":
            at = 0
            while True:
                array.frame([(255, 255, 255) if i == at else (0, 0, 0) for i in range(array.count)])
                at = (at + 1) % array.count
                time.sleep(0.03)
        elif mode == "bench":
            start, frames = time.time(), 0
            while time.time() - start < 5:
                level = frames % 256
                array.frame([(level, 0, 255 - level)] * array.count)
                frames += 1
            print(f"{frames / 5:.1f} frames/s, {frames * -(-array.count // MULTI_MAX) / 5:.0f} reports/s")
        else:
            sys.exit(__doc__)
    except KeyboardInterrupt:
        pass
    finally:
        array.control(False)


if __name__ == "__main__":
    main()
