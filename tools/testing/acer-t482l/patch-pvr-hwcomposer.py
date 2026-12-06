#!/usr/bin/env python3
"""Build the stock PowerVR client-target variant of the Acer test composer."""

import argparse
import hashlib
import struct
from pathlib import Path


INPUT_SHA256 = "2a88bf5ff201f706ae0db4a5ce0b2caac0578863e92b2d6aebcc269cb89a340c"

# The verified ARM64 ELF's executable mapping begins at file offset and VA 0.
# Require two FD slots before reading the stock image FD at byte offset 16.
# The format is the same linear ABGR8888 client target used by the probe.
PATCH_OFFSET = 0x12E0
EXPECTED = (
    0xB9400401,  # ldr w1, [x0, #4] (FD count)
    0x7100003F,  # cmp w1, #0
    0x540005ED,  # b.le 0x13a4
    0xB9402814,  # ldr w20, [x0, #40] (original GBM byte pitch)
    0xB9400C01,  # ldr w1, [x0, #12] (original GBM FD)
    0x35000074,  # cbnz w20, 0x1300
    0xB940DA74,  # ldr w20, [x19, #216]
    0x531E7694,  # lsl w20, w20, #2
)
POWER_VR = (
    0xB9400401,  # ldr w1, [x0, #4] (FD count)
    0x7100083F,  # cmp w1, #2
    0x540005EB,  # b.lt 0x13a4 (reject a missing second FD slot)
    0xB9402814,  # ldr w20, [x0, #40] (stock stride in pixels)
    0xB9401001,  # ldr w1, [x0, #16] (stock image DMA-BUF)
    0x37F80581,  # tbnz w1, #31, 0x13a4 (reject an invalid FD)
    0x34000574,  # cbz w20, 0x13a4 (reject a zero stride)
    0x531E7694,  # lsl w20, w20, #2 (convert RGBA8888 pixels to bytes)
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    data = bytearray(args.original.read_bytes())
    if hashlib.sha256(data).hexdigest() != INPUT_SHA256:
        parser.error("expected the verified Acer card1 composer binary")
    words = struct.Struct("<8I")
    if words.unpack_from(data, PATCH_OFFSET) != EXPECTED:
        parser.error("unexpected client-target instructions")
    words.pack_into(data, PATCH_OFFSET, *POWER_VR)
    with args.output.open("xb") as output:
        output.write(data)
    print(hashlib.sha256(data).hexdigest(), args.output)


if __name__ == "__main__":
    main()
