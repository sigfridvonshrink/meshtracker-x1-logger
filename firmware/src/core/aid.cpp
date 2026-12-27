// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "aid.h"
#include <stdio.h>
#include <stdlib.h>

namespace x1 {

static constexpr uint32_t ANSWER_MS = 1500; // a command unanswered for so long is sent again, twice at the most
static constexpr uint32_t REC = 72;          // one satellite's 6 hours

bool pinFromRandom(uint32_t bits, uint32_t &pin)
{
    bits &= 0xFFFFF;
    if (bits >= 1000000) return false;
    pin = bits;
    return true;
}

void HostAid::start(const EpoHeader &h, const EpoSlots &slots, uint32_t now)
{
    h_ = h, slots_ = &slots, at_ = now;
    hour_ = gpsHour(h.utc);
    kind_ = 0, offset_ = 0, set_ = slots.number(), waiting_ = false, tries_ = 0;
    sent = refused = unanswered = 0;
    lastRefusedId = 0, lastRefusedResult = 0;
    phase_ = Time;
}

bool HostAid::nextOrbit()
{
    if (slots_->number() != set_) set_ = slots_->number(), kind_ = 0, offset_ = 0;
    for (; kind_ < EPO_KINDS; kind_++, offset_ = 0) {
        const EpoFile &f = slots_->held(kind_);
        if (!f.present) continue;
        while (offset_ + REC <= f.size) {
            uint8_t r[REC];
            const uint32_t at = offset_;
            offset_ += REC;
            if (!slots_->read(kind_, at, r, REC)) break;
            unsigned sys, prn;
            if (kind_ > 0 && at == 0) { // Galileo's and BDS's files open with their ionosphere record
                sys = kind_ == 1 ? 2 : 3, prn = kind_ == 1 ? 0xFE : 0xFF;
            } else {
                const uint32_t hour = r[0] | r[1] << 8 | (uint32_t)r[2] << 16;
                if (!(hour <= hour_ && hour_ < hour + 6)) continue;
                const unsigned sv = r[3];
                if (kind_ == 0 && sv >= 1 && sv <= 32) sys = 0, prn = sv;
                else if (kind_ == 0 && sv >= 65 && sv <= 88) sys = 1, prn = sv - 64;
                else if (kind_ == 1 && sv >= 101 && sv <= 136) sys = 2, prn = sv - 100;
                else if (kind_ == 2 && sv >= 201 && sv <= 254) sys = 3, prn = sv - 200;
                else continue;
            }
            int n = snprintf(body_, sizeof body_, "$PAIR471,%u,%X", sys, prn);
            for (uint32_t w = 0; w < 18; w++) {
                const uint8_t *q = r + 4 * w;
                n += snprintf(body_ + n, sizeof body_ - (size_t)n, ",%lX", (unsigned long)(q[0] | q[1] << 8 | q[2] << 16 | (uint32_t)q[3] << 24));
            }
            return true;
        }
    }
    return false;
}

// The header's time counted on to `now` (RUL-xfer_receiver_given_time): made anew at every sending, a repeat included.
static void timeLine(char *out, size_t n, const EpoHeader &h, uint32_t at, uint32_t now)
{
    const uint32_t t = h.utc + (h.ms + (now - at)) / 1000;
    int y, m, d;
    dateFromDays((uint16_t)(t / 86400 - 10957), y, m, d); // days since 2000-01-01
    const uint32_t s = t % 86400;
    snprintf(out, n, "$PAIR590,%04d,%02d,%02d,%02lu,%02lu,%02lu", y, m, d, (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
}

const char *HostAid::poll(uint32_t now, const NmeaIn &in, bool ready)
{
    if (phase_ == Done || !ready) return nullptr;
    if (waiting_) {
        const bool answered = in.acks != acks_ && in.ackId == waitId_ && in.ackResult != 1; // 1: "working on it"
        if (answered) {
            if (in.ackResult != 0) refused++, lastRefusedId = waitId_, lastRefusedResult = (uint8_t)in.ackResult;
            waiting_ = false, tries_ = 0;
        } else if (now - sentAt_ >= ANSWER_MS) {
            if (tries_ < 2) {
                tries_++, sentAt_ = now, acks_ = in.acks;
                if (phase_ == Time) timeLine(body_, sizeof body_, h_, at_, now); // the time as it is now, not as at the first sending
                return body_;
            }
            unanswered++;
            waiting_ = false, tries_ = 0;
        } else {
            return nullptr;
        }
        if (phase_ == Time) phase_ = h_.hasPos ? Position : Orbits;
        else if (phase_ == Position) phase_ = Orbits;
    }
    switch (phase_) {
    case Time: {
        timeLine(body_, sizeof body_, h_, at_, now);
        waitId_ = 590;
        break;
    }
    case Position: {
        const int la = abs(h_.lat10), lo = abs(h_.lon10);
        snprintf(body_, sizeof body_, "$PAIR600,%s%d.%d00000,%s%d.%d00000,0.0,8000.0,8000.0,0,3000.0", h_.lat10 < 0 ? "-" : "",
                 la / 10, la % 10, h_.lon10 < 0 ? "-" : "", lo / 10, lo % 10); // 0.1 degree: within ~8 km. The bearing an integer: "0.0" is refused (result 4)
        waitId_ = 600;
        break;
    }
    case Orbits:
        if (!slots_ || !nextOrbit()) {
            phase_ = Done;
            return nullptr;
        }
        waitId_ = 471;
        break;
    case Done: return nullptr;
    }
    waiting_ = true, tries_ = 0, sentAt_ = now, acks_ = in.acks;
    sent++;
    return body_;
}

} // namespace x1
