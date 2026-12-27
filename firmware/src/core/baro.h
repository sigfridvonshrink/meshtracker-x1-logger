// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The barometer (Goertek SPA06-003): its calibration and the datasheet's compensation (v2.0, §4.6).
#pragma once
#include <stdint.h>

namespace x1 {

// Set up for one reading a second: pressure 16 times oversampled ("standard", 11 µA, 0.5 Pa noise), temperature once.
constexpr uint8_t BARO_PRS_CFG = 0x04, BARO_TMP_CFG = 0x00, BARO_CFG_REG = 0x04 /* P_SHIFT: over 8 times */,
                  BARO_MEAS_CONTINUOUS = 0x07, BARO_MEAS_IDLE = 0x00;
constexpr double BARO_KP = 253952, BARO_KT = 524288; // Table 4: 16 times; single

struct BaroCal {
    int32_t c0, c1, c00, c10, c01, c11, c20, c21, c30, c31, c40;
    void parse(const uint8_t b[21]); // registers 0x10..0x24
    double pascal(int32_t praw, int32_t traw) const;
    double celsius(int32_t traw) const;
};

int32_t baroRaw(const uint8_t b[3]); // a 24-bit 2's complement result, most significant byte first

// Into a Fix: 0.25 Pa (0 = none) and 0.1 °C.
uint32_t presUnits(double pa);
int16_t tempUnits(double c);

} // namespace x1
