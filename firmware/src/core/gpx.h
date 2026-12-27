// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// GPX 1.1 out, plain, no extensions: the same fixes as nmea.h's, for the drive's GPX folder. Speed, course, accuracy and pressure, which
// GPX has no field for, are in the NMEA files alone.
#pragma once
#include "fix.h"

namespace x1 {

constexpr size_t GPX_POINT = 160;   // a point's bytes, every one: blanks fill it, which XML does not mind
constexpr size_t GPX_HEAD = 240;    // the most a header takes
constexpr uint32_t GPX_GAP_S = 60;  // seconds without a fix after which the track is cut, so that no line is drawn across
extern const char GPX_FOOT[];       // after the last point
// `name`: the track's, the file's own without its ending. The same length for names as long, in one firmware.
size_t gpxHead(char *out, const char *version, const char *name);
// One point, exactly GPX_POINT bytes. Null: one that cannot be read, blanks alone. `first`: the file's first; `before`: the fix before
// it, null when that one cannot be read, which cuts the track too.
void gpxPoint(const Fix *f, const Fix *before, bool first, char *out);

} // namespace x1
