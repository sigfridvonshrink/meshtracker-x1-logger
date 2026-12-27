// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "nmea.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace x1 {

static int hexv(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// A decimal number as an integer of `scale` digits after the point, rounded. False when empty or no number.
static bool fixedPoint(const char *s, int scale, int64_t &out)
{
    bool neg = false, any = false;
    if (*s == '-' || *s == '+') neg = *s++ == '-';
    int64_t v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'), any = true;
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') {
            if (scale > 0) v = v * 10 + (*s - '0'), scale--;
            else if (scale == 0) v += *s >= '5', scale = -1;
            s++, any = true;
        }
    }
    while (scale-- > 0) v *= 10;
    if (*s || !any) return false;
    out = neg ? -v : v;
    return true;
}

// ddmm.mmmm + hemisphere -> 1e-5 minute
static bool angle(const char *s, const char *hemi, int maxDeg, int32_t &out)
{
    int64_t v;
    if (!fixedPoint(s, 5, v) || v < 0) return false;
    const int64_t deg = v / 10000000, min = v % 10000000; // ddmm.mmmmm * 1e5
    if (min >= 6000000 || deg * 6000000 + min > (int64_t)maxDeg * 6000000) return false;
    v = deg * 6000000 + min;
    if (*hemi == 'S' || *hemi == 'W') v = -v;
    else if (*hemi != 'N' && *hemi != 'E') return false;
    out = (int32_t)v;
    return true;
}

static bool timeOf(const char *s, uint32_t &sod)
{
    for (int i = 0; i < 6; i++)
        if (s[i] < '0' || s[i] > '9') return false;
    const uint32_t h = (uint32_t)((s[0] - '0') * 10 + s[1] - '0'), m = (uint32_t)((s[2] - '0') * 10 + s[3] - '0'),
                   x = (uint32_t)((s[4] - '0') * 10 + s[5] - '0');
    if (h > 23 || m > 59 || x > 59) return false;
    sod = h * 3600 + m * 60 + x;
    return true;
}

static int64_t clamp(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : v > hi ? hi : v; }

bool NmeaIn::take(Fix &out)
{
    const bool ok = haveRmc_ && haveGga_;
    if (ok) out = f_;
    haveRmc_ = haveGga_ = false;
    f_ = Fix();
    return ok;
}

bool NmeaIn::flush(Fix &out)
{
    sod_ = 0xFFFFFFFF;
    return take(out);
}

void NmeaIn::restart()
{
    n_ = 0, sod_ = 0xFFFFFFFF, haveRmc_ = haveGga_ = false;
    f_ = Fix();
}

bool NmeaIn::feed(char c, Fix &out)
{
    if (c == '$') n_ = 0;
    else if (c == '\r') return false;
    if (c != '\n') {
        if (n_ < sizeof(buf_) - 1) buf_[n_++] = c;
        else n_ = sizeof(buf_); // too long: refused at its end
        return false;
    }
    const bool got = n_ > 9 && n_ < sizeof(buf_) && buf_[0] == '$' && line(out);
    n_ = 0;
    return got;
}

bool NmeaIn::line(Fix &out)
{
    buf_[n_] = 0;
    char *star = strchr(buf_, '*');
    if (!star || hexv(star[1]) < 0 || hexv(star[2]) < 0) return false;
    uint8_t sum = 0;
    for (char *p = buf_ + 1; p < star; p++) sum ^= (uint8_t)*p;
    if (sum != (uint8_t)(hexv(star[1]) << 4 | hexv(star[2]))) {
        badChecksum++;
        return false;
    }
    sentences++;
    *star = 0;
    if (!strncmp(buf_, "$PAIR", 5)) {
        snprintf(pair, sizeof pair, "%.95s", buf_); // the receiver's longest answers are cut
        pairs++;
        if (!strncmp(buf_, "$PAIR001,", 9)) {
            char *e;
            ackId = (uint16_t)strtoul(buf_ + 9, &e, 10);
            ackResult = *e == ',' ? (uint8_t)strtoul(e + 1, nullptr, 10) : 255;
            acks++;
        }
        return false;
    }
    const char *f[24];
    size_t nf = 0;
    for (char *p = buf_; p && nf < 24;) {
        f[nf++] = p;
        p = strchr(p, ',');
        if (p) *p++ = 0;
    }
    uint32_t sod;
    if (!strcmp(f[0], "$PX1BA") && nf > 2 && timeOf(f[1], sod)) { // ours: read back from the drive, never from the receiver
        bool got = false;
        if (sod != sod_) got = take(out), sod_ = sod;
        int64_t pv;
        if (fixedPoint(f[2], 4, pv) && pv != 99999999) f_.pres = (uint32_t)(pv / 25);
        return got;
    }
    if (strlen(f[0]) != 6) return false;
    const char *kind = f[0] + 3;
    const bool isRmc = !strcmp(kind, "RMC"), isGga = !strcmp(kind, "GGA"), isGst = !strcmp(kind, "GST");
    if (!(isRmc || isGga || isGst) || nf < 2) return false;
    if (isGga && nf > 7) fixNow_ = f[6][0] > '0' && f[6][0] <= '9';
    if (isGga && nf > 7) satsSeen = (uint8_t)clamp(atoi(f[7]), 0, 255);
    rmc += isRmc, gga += isGga, gst += isGst;
    if (!timeOf(f[1], sod)) return false;

    bool got = false;
    if (sod != sod_) { // the second before this one is complete
        got = take(out);
        sod_ = sod;
    }
    int64_t v;
    if (isRmc && nf > 9) {
        const char *d = f[9];
        if (strlen(d) != 6 || strspn(d, "0123456789") != 6) return got;
        const int dd = (d[0] - '0') * 10 + d[1] - '0', mm = (d[2] - '0') * 10 + d[3] - '0', yy = (d[4] - '0') * 10 + d[5] - '0';
        // A receiver with no date yet says 1980 or 2080; this one was made in 2026.
        if (dd < 1 || dd > 31 || mm < 1 || mm > 12 || yy < 26 || yy > 79) return got;
        clockDay = daysFromDate(2000 + yy, mm, dd), clockSod = sod;
        if (f[2][0] != 'A') return got;
        f_.day = clockDay;
        f_.speed = fixedPoint(f[7], 2, v) ? (uint16_t)clamp(v, 0, 65535) : 0;
        f_.course = fixedPoint(f[8], 1, v) ? (uint16_t)(clamp(v, 0, 3600) % 3600) : 0;
        haveRmc_ = true;
    } else if (isGga && nf > 11) {
        if (!fixNow_ || !angle(f[2], f[3], 90, f_.lat) || !angle(f[4], f[5], 180, f_.lon)) return got;
        f_.quality = (uint8_t)clamp(f[6][0] - '0', 1, 7);
        f_.sats = (uint8_t)clamp(satsSeen, 0, 63);
        f_.hdop = fixedPoint(f[8], 2, v) ? (uint16_t)clamp(v, 0, 1023) : 1023;
        f_.alt = fixedPoint(f[9], 1, v) ? (int32_t)clamp(v, -99999, 131071) : 0;
        if (fixedPoint(f[11], 1, v)) geoid_ = (int16_t)clamp(v, -9999, 9999);
        f_.sod = sod;
        haveGga_ = true;
    } else if (isGst && nf > 3) {
        if (fixedPoint(f[3], 1, v)) f_.err = (uint16_t)clamp(v, 0, 1022);
    }
    return got;
}

static const char kHex[] = "0123456789ABCDEF";

// Closes the sentence that starts at `from`: "*hh\r\n".
static char *seal(char *from, char *p)
{
    uint8_t sum = 0;
    for (char *q = from + 1; q < p; q++) sum ^= (uint8_t)*q;
    *p++ = '*', *p++ = kHex[sum >> 4], *p++ = kHex[sum & 15], *p++ = '\r', *p++ = '\n';
    return p;
}

static char *text(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    return p;
}

static char *digits(char *p, uint32_t v, int n)
{
    for (int i = n - 1; i >= 0; i--, v /= 10) p[i] = (char)('0' + v % 10);
    return p + n;
}

// v as `whole`.`frac` digits; a negative number gives its first digit for the sign.
static char *number(char *p, int32_t v, int whole, int frac)
{
    uint32_t scale = 1;
    for (int i = 0; i < frac; i++) scale *= 10;
    uint32_t a = v < 0 ? (uint32_t)-v : (uint32_t)v;
    if (v < 0) *p++ = '-', whole--;
    p = digits(p, a / scale, whole);
    *p++ = '.';
    return digits(p, a % scale, frac);
}

static char *angleOut(char *p, int32_t v, int degDigits, char pos, char neg)
{
    const uint32_t a = v < 0 ? (uint32_t)-(int64_t)v : (uint32_t)v;
    p = digits(p, a / 6000000, degDigits);
    p = number(p, (int32_t)(a % 6000000), 2, 5);
    *p++ = ',', *p++ = v < 0 ? neg : pos;
    return p;
}

size_t nmeaCommand(const char *body, char *out, size_t max)
{
    if (strlen(body) + 6 > max) return 0;
    char *p = seal(out, text(out, body));
    if ((size_t)(p - out) < max) *p = 0;
    return (size_t)(p - out);
}

size_t headerLine(char *out, const char *version)
{
    char *p = text(out, "$PX1LG,3,MeshTracker X1 logger,");
    return (size_t)(seal(out, text(p, version)) - out);
}

size_t fixBlock(const Fix *f, uint8_t carries, int16_t geoid, char *out)
{
    static const Fix none;
    const bool ok = f != nullptr;
    if (!ok) f = &none;
    char hms[11], pos[32], *q;
    if (ok) {
        q = digits(hms, f->sod / 3600, 2);
        q = digits(q, f->sod / 60 % 60, 2);
        q = digits(q, f->sod % 60, 2);
        text(q, ".000");
    } else {
        text(hms, "235959.999"); // no real fix has it, so no reader pairs a void sentence with one
    }
    hms[10] = 0;
    q = angleOut(pos, f->lat, 2, 'N', 'S');
    *q++ = ',';
    *angleOut(q, f->lon, 3, 'E', 'W') = 0;
    int y, m, d;
    dateFromDays(f->day, y, m, d);

    char *p = out, *s = p;
    p = text(text(p, "$GNRMC,"), hms);
    p = text(p, ok ? ",A," : ",V,");
    p = text(p, pos);
    *p++ = ',';
    p = number(p, f->speed, 3, 2);
    *p++ = ',';
    p = number(p, f->course, 3, 1);
    *p++ = ',';
    p = digits(digits(digits(p, (uint32_t)d, 2), (uint32_t)m, 2), (uint32_t)(y % 100), 2);
    p = seal(s, text(p, ok ? ",,,A" : ",,,N"));

    s = p;
    p = text(text(p, "$GNGGA,"), hms);
    *p++ = ',';
    p = text(p, pos);
    *p++ = ',';
    p = digits(p, f->quality, 1);
    *p++ = ',';
    p = digits(p, f->sats, 2);
    *p++ = ',';
    p = number(p, f->hdop, 2, 2);
    *p++ = ',';
    p = number(p, f->alt, 5, 1);
    p = text(p, ",M,");
    p = number(p, geoid, 4, 1); // four places: south of India it is below -100 m, and the sign takes one
    p = seal(s, text(p, ",M,,"));

    if (carries & CARRIES_ERR) { // only the semi-major axis is kept; 999.9 when the receiver gave none for this second
        s = p;
        p = text(text(p, "$GNGST,"), hms);
        p = text(p, ",,");
        p = number(p, f->err == ERR_UNKNOWN ? 9999 : f->err, 3, 1);
        p = seal(s, text(p, ",,,,,"));
    }
    if (carries & CARRIES_X1) { // 9999.9999: no reading of the barometer
        s = p;
        p = text(text(p, "$PX1BA,"), hms);
        *p++ = ',';
        p = f->pres ? number(p, (int32_t)(f->pres * 25), 4, 4) : text(p, "9999.9999");
        p = seal(s, p);
    }
    return (size_t)(p - out);
}

} // namespace x1
