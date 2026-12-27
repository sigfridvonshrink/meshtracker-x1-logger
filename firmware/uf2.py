# Copyright 2026 sigfridvonshrink
# SPDX-License-Identifier: Apache-2.0
"""After the link: firmware.hex -> x1-logger-<version>.uf2, for the X1's bootloader drive. Never sent to the device."""
import os, re, struct
Import("env")

FAMILY, APP, END = 0xADA52840, 0x27000, 0xEA000   # the application's place (docs/hardware.md)

def image(path):
    base, mem = 0, {}
    for line in open(path):
        b = bytes.fromhex(line.strip()[1:])
        assert sum(b) & 0xFF == 0, "bad hex checksum"
        n, addr, kind, data = b[0], b[1] << 8 | b[2], b[3], b[4:-1]
        if kind == 4: base = (data[0] << 8 | data[1]) << 16
        elif kind == 2: base = (data[0] << 8 | data[1]) << 4
        elif kind == 0:
            for i in range(n): mem[base + addr + i] = data[i]
    return mem

def uf2(source, target, env):
    mem = image(target[0].get_abspath())
    lo, hi = min(mem), max(mem)
    assert lo == APP and hi < END, f"image {lo:#x}..{hi:#x} is outside the application's {APP:#x}..{END:#x}"
    version = re.search(r'VERSION = "([^"]+)"', open(os.path.join(env["PROJECT_DIR"], "src/main.cpp")).read()).group(1)
    pages = range(lo, hi + 1, 256)
    out = os.path.join(env["PROJECT_BUILD_DIR"], f"x1-logger-{version}.uf2")
    with open(out, "wb") as f:
        for i, a in enumerate(pages):
            data = bytes(mem.get(a + k, 0xFF) for k in range(256))
            f.write(struct.pack("<8I", 0x0A324655, 0x9E5D5157, 0x2000, a, 256, i, len(pages), FAMILY)
                    + data.ljust(476, b"\0") + struct.pack("<I", 0x0AB16F30))
    print(f"{out}: {hi - lo + 1} bytes")

env.AddPostAction("$BUILD_DIR/${PROGNAME}.hex", uf2)
