// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "receiver.h"
#include <stdlib.h>
#include <string.h>

namespace x1 {

// Not saved in the receiver ($PAIR513): sent at every start.
static const struct {
    const char *text;
    uint16_t id;
} kSetup[] = {
    {"$PAIR066,1,1,1,1,0,0", 66}, // GPS, GLONASS, Galileo, BeiDou
    {"$PAIR050,1000", 50},        // one fix a second
    {"$PAIR070,0", 70},           // never hold the position at low speed: the track stays raw
    {"$PAIR498,3", 498},          // EPOC, its own orbit prediction, for GPS + Galileo (spec/firmware.md RUL-epoc_gps_galileo)
    {"$PAIR496,1", 496},          // and on
    {"$PAIR062,1,0", 62},         // GLL, GSA, GSV, VTG, ZDA off
    {"$PAIR062,2,0", 62},  {"$PAIR062,3,0", 62}, {"$PAIR062,5,0", 62}, {"$PAIR062,6,0", 62},
    {"$PAIR062,0,1", 62}, // GGA
    {"$PAIR062,4,1", 62}, // RMC
    {"$PAIR062,8,1", 62}, // GST, the last: its answer is kept
};
static constexpr uint8_t STEPS = sizeof kSetup / sizeof kSetup[0];

void Receiver::waking(uint32_t now)
{
    state_ = Waking;
    since_ = pulsed_ = now;
    sent_ = now - 1000;
}

void Receiver::started(uint32_t now, const NmeaIn &in)
{
    waking(now);
    gga_ = in.gga;
    acks_ = in.acks;
    lastGga_ = now;
}

Receiver::Act Receiver::ask(uint32_t now, const char *text)
{
    tries_++, sent_ = now;
    command = text;
    return Act::Send;
}

Receiver::Act Receiver::setting(uint32_t now)
{
    state_ = Setting, step_ = tries_ = refused_ = 0, gst_ = -1;
    sent_ = now - 1000;
    return Act::None;
}

Receiver::Act Receiver::poll(uint32_t now, const NmeaIn &in)
{
    const bool ack = in.acks != acks_;
    acks_ = in.acks;
    const bool spoke = heard(in);
    if (spoke) gga_ = in.gga, lastGga_ = now;

    if (now - lastGga_ > 30000) { // nothing helps: from the beginning
        restarts++;
        lastGga_ = now;
        waking(now);
        return Act::Restart;
    }
    switch (state_) {
    case Waking:
        if (ack && in.ackId == 382) {
            state_ = Flow, tries_ = 0, pairs_ = in.pairs;
            return ask(now, "$PAIR867,0,0");
        } else if (now - pulsed_ >= 2000) {
            pulsed_ = now, wakes++;
            return Act::Wake;
        } else if (now - sent_ >= 200) {
            sent_ = now;
            command = "$PAIR382,1";
            return Act::Send;
        }
        return Act::None;
    // The port's flow control, on in a receiver as it leaves the factory: it takes 0x11 and 0x13 out of the orbits' binary
    // messages. Asked at every start; when on, switched off, which the receiver keeps, but takes up only at its next start.
    case Flow:
        if (in.pairs != pairs_) {
            pairs_ = in.pairs;
            if (!strncmp(in.pair, "$PAIR867,", 9)) {
                if (atoi(in.pair + 9) == 0 || flowSet_) return setting(now);
                state_ = FlowOff, tries_ = 0;
                return ask(now, "$PAIR866,0,0,0");
            }
        }
        if (now - sent_ < 500) return Act::None;
        return tries_ < 3 ? ask(now, "$PAIR867,0,0") : setting(now);
    case FlowOff:
        if (ack && in.ackId == 866 && in.ackResult != 1) {
            flowSet_ = true;
            if (in.ackResult) return setting(now);
            restarts++;
            lastGga_ = now;
            waking(now);
            return Act::Restart;
        }
        if (now - sent_ < 500) return Act::None;
        if (tries_ < 3) return ask(now, "$PAIR866,0,0,0");
        flowSet_ = true;
        return setting(now);
    case Setting:
        if (tries_ && ack && in.ackId == kSetup[step_].id && in.ackResult != 1) { // 1: "working on it"
            if (step_ == STEPS - 1) gst_ = in.ackResult;
            refused_ += in.ackResult != 0;
            step_++, tries_ = 0;
        } else if (tries_ >= 3 && now - sent_ >= 500) {
            refused_++, step_++, tries_ = 0;
        }
        if (step_ == STEPS) {
            state_ = Ready;
            lastGga_ = now;
            return Act::None;
        }
        if (!tries_ || now - sent_ >= 500) {
            tries_++, sent_ = now;
            command = kSetup[step_].text;
            return Act::Send;
        }
        return Act::None;
    case Ready:
        if (now - lastGga_ > 5000) { // asleep again, or reset by itself
            const uint32_t silentSince = lastGga_;
            waking(now);
            lastGga_ = silentSince;
            wakes++;
            return Act::Wake;
        }
        return Act::None;
    }
    return Act::None;
}

} // namespace x1
