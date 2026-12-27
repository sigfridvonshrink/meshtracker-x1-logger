// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the barometer.
#include "test_common.h"

void test_baro() {
    if (part()) { // the barometer: its 11 constants, 24-bit results, and the formula's shape
        const uint8_t b[21] = {0xFF, 0xF8, 0x00, 0x80, 0x00, 0x07, 0xFF, 0xFF, 0x80, 0x00, 0x7F, 0xFF, 0x00, 0x01, 0xFF, 0xFF, 0x80, 0x00, 0x7F, 0xF8, 0x01};
        BaroCal c; c.parse(b);
        CHECK(c.c0 == -1 && c.c1 == -2048 && c.c00 == -524288 && c.c10 == 0x7FFFF && c.c01 == -32768 && c.c11 == 32767 && c.c20 == 1 && c.c21 == -1);
        CHECK(c.c30 == -32768 && c.c31 == 0x7FF && c.c40 == -2047);
        const uint8_t r1[3] = {0x80, 0, 0}, r2[3] = {0x7F, 0xFF, 0xFF}, r3[3] = {0xFF, 0xFF, 0xFF}; CHECK(baroRaw(r1) == -8388608 && baroRaw(r2) == 8388607 && baroRaw(r3) == -1);
        BaroCal k = {}; k.c0 = 50, k.c1 = -260, k.c00 = 80000, k.c10 = -60000, k.c01 = -2000, k.c20 = -7000;
        CHECK(fabs(k.celsius(0) - 25) < 1e-9 && fabs(k.celsius(524288) - (25 - 260)) < 1e-6);
        CHECK(fabs(k.pascal(0, 0) - 80000) < 1e-9 && fabs(k.pascal(253952, 0) - (80000 - 60000 - 7000)) < 1e-6 && fabs(k.pascal(0, 524288) - 78000) < 1e-6);
        // TST-pressure_in_quarter_pascals: A pressure of 101325.1 Pa is kept as 405300 quarters of a pascal, and those of 101325.3, 101325.5 and 101325.7 Pa, between two whole pascals, as 405301, 405302 and 405303. Verifies RUL-pressure_resolution.
        CHECK(presUnits(101325.3) == 405301 && presUnits(101325.5) == 405302 && presUnits(101325.7) == 405303);
        CHECK(presUnits(101325.1) == 405300 && presUnits(1000) == 0 && tempUnits(-5.24) == -52 && tempUnits(400) == 1023);
        if (FILE *o = fopen((std::string(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") + "/x1-logger-test/coef.txt").c_str(), "w")) { // for test_baro.py
            for (int i = 0; i < 300; i++) { uint8_t q[21]; for (auto &x : q) x = (uint8_t)rand(); BaroCal z; z.parse(q);
                for (auto x : q) { fprintf(o, "%02x", x); } fprintf(o, " %d %d %d %d %d %d %d %d %d %d %d\n", z.c0, z.c1, z.c00, z.c10, z.c01, z.c11, z.c20, z.c21, z.c30, z.c31, z.c40); }
            fclose(o);
        }
    }
    if (part()) { // the barometer's settings: constants alone, their writing to the chip is main.cpp's
        // TST-barometer_rate_setting: The rate bits of the pressure's and the temperature's settings are 0, one reading a second, and the mode is the continuous one for both. Verifies RUL-barometer_once_a_second.
        CHECK((BARO_PRS_CFG >> 4 & 7) == 0 && (BARO_TMP_CFG >> 4 & 7) == 0 && BARO_MEAS_CONTINUOUS == 7);
        // TST-barometer_oversampling_setting: The pressure's setting is 16 times oversampled, 2 to the 4th, with the result shift that goes with more than 8 times and the scale that belongs to 16 times. Verifies RUL-barometer_standard_setting.
        CHECK((BARO_PRS_CFG & 15) == 4 && (BARO_CFG_REG & 4) && BARO_KP == 253952);
    }
}
