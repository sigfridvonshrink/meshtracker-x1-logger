// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "codec.h"
#include <string.h>

namespace x1 {

static const int kMonth[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
static bool leap(int y) { return y % 4 == 0; } // 2000..2099

uint16_t daysFromDate(int y, int m, int d)
{
    int n = 0;
    for (int i = 2000; i < y; i++) n += leap(i) ? 366 : 365;
    for (int i = 1; i < m; i++) n += kMonth[i - 1] + (i == 2 && leap(y));
    return (uint16_t)(n + d - 1);
}

void dateFromDays(uint16_t days, int &y, int &m, int &d)
{
    int n = days;
    for (y = 2000; n >= (leap(y) ? 366 : 365); y++) n -= leap(y) ? 366 : 365;
    for (m = 1;; m++) {
        int len = kMonth[m - 1] + (m == 2 && leap(y));
        if (n < len) break;
        n -= len;
    }
    d = n + 1;
}

uint8_t crc8(const uint8_t *p, size_t n)
{
    uint8_t c = 0xFF;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; i++) c = (c & 0x80) ? (uint8_t)(c << 1) ^ 0x07 : (uint8_t)(c << 1);
    }
    return c == 0xFF ? 0x7F : c; // never FF: a record cut off before its last byte then never passes
}

uint16_t crc16(const uint8_t *p, size_t n)
{
    uint16_t c = 0xFFFF;
    while (n--) {
        c ^= (uint16_t)(*p++ << 8);
        for (int i = 0; i < 8; i++) c = (c & 0x8000) ? (uint16_t)(c << 1) ^ 0x1021 : (uint16_t)(c << 1);
    }
    return c;
}

namespace {
struct Put {
    uint8_t *p;
    size_t bit = 0;
    void operator()(uint32_t v, int n)
    {
        for (int i = n - 1; i >= 0; i--, bit++)
            if ((v >> i) & 1) p[bit / 8] |= (uint8_t)(0x80 >> (bit % 8));
    }
};
struct Get {
    const uint8_t *p;
    size_t bit = 0;
    uint32_t u(int n)
    {
        uint32_t v = 0;
        for (int i = 0; i < n; i++, bit++) v = (v << 1) | ((p[bit / 8] >> (7 - bit % 8)) & 1u);
        return v;
    }
    int32_t s(int n)
    {
        uint32_t v = u(n);
        if (n < 32 && (v >> (n - 1)) & 1) v |= ~0u << n;
        return (int32_t)v;
    }
};
} // namespace

void encodeFull(const Fix &f, uint8_t out[FULL_LEN])
{
    memset(out, 0, FULL_LEN);
    Put w{out};
    w(2, 2); // tag 10
    w(f.sod, 17);
    w((uint32_t)f.lat, 31);
    w((uint32_t)f.lon, 32);
    w((uint32_t)f.alt, 18);
    w(f.speed, 16);
    w(f.course, 12);
    w(f.hdop, 10);
    w(f.sats, 6);
    w(f.quality, 3);
    w(f.err, 10);
    w(f.pres, 19);
    out[FULL_LEN - 1] = crc8(out, FULL_LEN - 1);
}

bool decodeFull(const uint8_t p[FULL_LEN], Fix &f)
{
    Get r{p};
    if (r.u(2) != 2 || crc8(p, FULL_LEN - 1) != p[FULL_LEN - 1]) return false;
    f.sod = r.u(17);
    f.lat = r.s(31);
    f.lon = r.s(32);
    f.alt = r.s(18);
    f.speed = (uint16_t)r.u(16);
    f.course = (uint16_t)r.u(12);
    f.hdop = (uint16_t)r.u(10);
    f.sats = (uint8_t)r.u(6);
    f.quality = (uint8_t)r.u(3);
    f.err = (uint16_t)r.u(10);
    f.pres = r.u(19);
    return true;
}

} // namespace x1
