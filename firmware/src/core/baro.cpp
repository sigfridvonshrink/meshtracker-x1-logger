// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "baro.h"
#include <math.h>

namespace x1 {

static int32_t sext(uint32_t v, int bits) { return (int32_t)(v << (32 - bits)) >> (32 - bits); }

int32_t baroRaw(const uint8_t b[3]) { return sext((uint32_t)b[0] << 16 | (uint32_t)b[1] << 8 | b[2], 24); }

void BaroCal::parse(const uint8_t b[21])
{
    c0 = sext((uint32_t)b[0] << 4 | b[1] >> 4, 12);
    c1 = sext((uint32_t)(b[1] & 0x0F) << 8 | b[2], 12);
    c00 = sext((uint32_t)b[3] << 12 | (uint32_t)b[4] << 4 | b[5] >> 4, 20);
    c10 = sext((uint32_t)(b[5] & 0x0F) << 16 | (uint32_t)b[6] << 8 | b[7], 20);
    c01 = sext((uint32_t)b[8] << 8 | b[9], 16);
    c11 = sext((uint32_t)b[10] << 8 | b[11], 16);
    c20 = sext((uint32_t)b[12] << 8 | b[13], 16);
    c21 = sext((uint32_t)b[14] << 8 | b[15], 16);
    c30 = sext((uint32_t)b[16] << 8 | b[17], 16);
    c31 = sext((uint32_t)b[18] << 4 | b[19] >> 4, 12);
    c40 = sext((uint32_t)(b[19] & 0x0F) << 8 | b[20], 12);
}

double BaroCal::pascal(int32_t praw, int32_t traw) const
{
    const double p = praw / BARO_KP, t = traw / BARO_KT;
    return c00 + p * (c10 + p * (c20 + p * (c30 + p * c40))) + t * (c01 + p * (c11 + p * (c21 + p * c31)));
}

double BaroCal::celsius(int32_t traw) const { return c0 * 0.5 + c1 * (traw / BARO_KT); }

uint32_t presUnits(double pa)
{
    if (!(pa >= 25000 && pa <= 131000)) return 0; // outside the sensor's range: none
    return (uint32_t)lround(pa * 4);
}

int16_t tempUnits(double c)
{
    const long v = lround(c * 10);
    return (int16_t)(v < -1023 ? -1023 : v > 1023 ? 1023 : v);
}

} // namespace x1
