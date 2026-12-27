// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "gpx.h"
#include <string.h>

namespace x1 {

const char GPX_FOOT[] = "</trkseg></trk></gpx>\n";

static char *text(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    return p;
}

// At least `least` digits.
static char *digits(char *p, uint32_t v, int least)
{
    char b[10];
    int n = 0;
    while (v || n < least) b[n++] = (char)('0' + v % 10), v /= 10;
    while (n) *p++ = b[--n];
    return p;
}

// v, a number of 10^-frac.
static char *decimal(char *p, bool minus, uint32_t v, int frac)
{
    uint32_t scale = 1;
    for (int i = 0; i < frac; i++) scale *= 10;
    if (minus && v) *p++ = '-';
    p = digits(p, v / scale, 1);
    *p++ = '.';
    return digits(p, v % scale, frac);
}

// 1e-5 minute of arc as degrees to 8 decimals: finer than the fix, so nothing is lost.
static char *degrees(char *p, int32_t v)
{
    const uint64_t a = v < 0 ? (uint64_t)-(int64_t)v : (uint64_t)v, e8 = (a * 100 + 3) / 6;
    if (v < 0) *p++ = '-';
    p = digits(p, (uint32_t)(e8 / 100000000), 1);
    *p++ = '.';
    return digits(p, (uint32_t)(e8 % 100000000), 8);
}

size_t gpxHead(char *out, const char *version, const char *name)
{
    char *p = text(out, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gpx version=\"1.1\" creator=\"MeshTracker X1 logger ");
    p = text(p, version);
    p = text(p, "\" xmlns=\"http://www.topografix.com/GPX/1/1\">\n<trk><name>");
    p = text(text(p, name), "</name><trkseg>\n");
    return (size_t)(p - out);
}

void gpxPoint(const Fix *f, const Fix *before, bool first, char *out)
{
    char *p = out;
    if (f) {
        if (!first && (!before || f->sod > before->sod + GPX_GAP_S)) p = text(p, "</trkseg><trkseg>");
        p = degrees(text(p, "<trkpt lat=\""), f->lat);
        p = degrees(text(p, "\" lon=\""), f->lon);
        p = decimal(text(p, "\"><ele>"), f->alt < 0, (uint32_t)(f->alt < 0 ? -f->alt : f->alt), 1);
        int y, m, d;
        dateFromDays(f->day, y, m, d);
        p = digits(text(p, "</ele><time>"), (uint32_t)y, 4);
        *p++ = '-', p = digits(p, (uint32_t)m, 2);
        *p++ = '-', p = digits(p, (uint32_t)d, 2);
        *p++ = 'T', p = digits(p, f->sod / 3600, 2);
        *p++ = ':', p = digits(p, f->sod / 60 % 60, 2);
        *p++ = ':', p = digits(p, f->sod % 60, 2);
        p = digits(text(p, "Z</time><sat>"), f->sats, 1);
        p = decimal(text(p, "</sat><hdop>"), false, f->hdop, 2);
        p = text(p, "</hdop></trkpt>");
    }
    memset(p, ' ', (size_t)(out + GPX_POINT - 1 - p));
    out[GPX_POINT - 1] = '\n';
}

} // namespace x1
