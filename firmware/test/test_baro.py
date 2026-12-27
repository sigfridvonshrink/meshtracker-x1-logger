#!/usr/bin/env python3
# Copyright 2026 sigfridvonshrink
# SPDX-License-Identifier: Apache-2.0
"""The X1's reading of the barometer's 11 constants, against Adafruit's library (Adafruit_SPA06_003 1.0.2,
readCoefficients) restated here: 300 random register dumps from test_baro.cpp."""
import sys
def adafruit(d):
    def ext(v, bits): return v - (1 << bits) if v & (1 << (bits - 1)) else v
    c0 = ext((d[0] << 4) | (d[1] >> 4), 12); c1 = ext(((d[1] & 0x0F) << 8) | d[2], 12)
    c00 = ext(((d[3] << 12) & 0xFF000) | ((d[4] << 4) & 0xFF0) | ((d[5] >> 4) & 0xF), 20)
    c10 = ext(((d[5] << 16) & 0xF0000) | ((d[6] << 8) & 0xFF00) | d[7], 20)
    s16 = [ext((d[i] << 8) | d[i + 1], 16) for i in (8, 10, 12, 14, 16)]
    c31 = ext(((d[18] << 4) & 0xFF0) | ((d[19] >> 4) & 0xF), 12); c40 = ext(((d[19] & 0x0F) << 8) | d[20], 12)
    return [c0, c1, c00, c10] + s16 + [c31, c40]
n = 0
for line in open(sys.argv[1]):
    h, *v = line.split(); n += 1
    assert adafruit(bytes.fromhex(h)) == [int(x) for x in v], line
print(f"barometer constants: {n} dumps read as Adafruit reads them")
