// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// NMEA in: the receiver's RMC + GGA (+ GST) of one second -> a Fix.   NMEA out: fixed-width sentences for the drive.
#pragma once
#include "fix.h"

namespace x1 {

class NmeaIn
{
  public:
    // Feeds one character. True when `out` holds a complete fix; it belongs to the second before the one now arriving.
    bool feed(char c, Fix &out);
    // The second still being collected, if complete (used at switch-off).
    bool flush(Fix &out);
    // At every switch-on: the second being collected and the line in progress are forgotten, so that nothing the receiver
    // said before the switch-off comes out as the first fix after it. The counters and the last $PAIR answer stay.
    void restart();

    bool hasFix() const { return fixNow_; } // the last GGA had a fix
    int16_t geoid() const { return geoid_; } // 0.1 m
    // The receiver's own clock: the last RMC's date from 2026 on (days since 2000) and second, with a fix or without;
    // day 0: none said since it was last cleared.
    uint16_t clockDay = 0;
    uint32_t clockSod = 0;
    uint32_t sentences = 0, badChecksum = 0, gga = 0, rmc = 0, gst = 0;
    uint8_t satsSeen = 0;
    // The receiver's own talk: the last $PAIR line, and the last answer to a command ($PAIR001,id,result).
    uint32_t pairs = 0, acks = 0;
    uint16_t ackId = 0;
    uint8_t ackResult = 0;
    char pair[96] = "";

  private:
    bool line(Fix &out);
    bool take(Fix &out);
    char buf_[128];
    size_t n_ = 0;
    uint32_t sod_ = 0xFFFFFFFF;
    bool haveRmc_ = false, haveGga_ = false, fixNow_ = false;
    int16_t geoid_ = 0;
    Fix f_;
};

// The X1's clock from the receiver's own, before any fix (spec/firmware.md RUL-clock_from_receiver_before_fix, RUL-given_time_not_taken_back): once a start of the receiver, and never
// once it has been given a time in that start, which would only come back.
class OwnClock
{
  public:
    void started(NmeaIn &in) { open_ = true, in.clockDay = 0; }
    void given() { open_ = false; }
    // True once, with the days since 2000 and the second. A fix since the switch-on closes it: its time is the better.
    bool take(const NmeaIn &in, bool fixed, uint16_t &day, uint32_t &sod)
    {
        if (fixed) open_ = false;
        if (!open_ || !in.clockDay) return false;
        open_ = false, day = in.clockDay, sod = in.clockSod;
        return true;
    }

  private:
    bool open_ = false;
};

// "$PAIR062,0,1" -> with "*hh\r\n" appended. Returns the length.
size_t nmeaCommand(const char *body, char *out, size_t max);

constexpr size_t MAX_BLOCK = 240;
size_t headerLine(char *out, const char *version); // "$PX1LG,3,..." -- the same length for one firmware
// The sentences of one fix; every block of a file has the same length. Null fix: a void block, which readers drop.
// carries: CARRIES_ERR adds $GNGST, CARRIES_X1 adds $PX1BA (pressure in hPa).
size_t fixBlock(const Fix *f, uint8_t carries, int16_t geoid, char *out);

} // namespace x1
