// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// What a push gives the receiver at once (spec/app.md RUL-xfer_receiver_given_time, RUL-xfer_receiver_given_position, RUL-xfer_receiver_given_orbits): the time ($PAIR590), the position ($PAIR600),
// and the 6-hour orbits valid now from the set held (Host EPO, one satellite per $PAIR471). One command at a time,
// each waited for to its answer, once the receiver is set up. Decides only; main.cpp sends.
#pragma once
#include "epo.h"
#include "nmea.h"

namespace x1 {

// The pairing PIN from 20 random bits (the controller's random number generator): six digits, each as likely as any
// other. False: these bits are above 999999; draw again.
bool pinFromRandom(uint32_t bits, uint32_t &pin);

constexpr uint32_t GPS_EPOCH_UNIX = 315964800; // 1980-01-06
constexpr uint32_t GPS_LEAP = 18;              // GPS ahead of UTC, seconds
inline uint32_t gpsHour(uint32_t unix) { return (unix + GPS_LEAP - GPS_EPOCH_UNIX) / 3600; }

class HostAid
{
  public:
    // A push's header has come: what to give. `now` in ms, the time the header arrived.
    void start(const EpoHeader &h, const EpoSlots &slots, uint32_t now);
    void stop() { phase_ = Done; }
    bool busy() const { return phase_ != Done; }
    // The next command to send, or nullptr; `ready`: the receiver set up (Receiver::ready()).
    const char *poll(uint32_t now, const NmeaIn &in, bool ready);
    uint16_t sent = 0, refused = 0, unanswered = 0;
    uint16_t lastRefusedId = 0;   // the last command refused this push, by its $PAIR number
    uint8_t lastRefusedResult = 0; // and the receiver's result for it ($PAIR001)

  private:
    enum Phase : uint8_t { Time, Position, Orbits, Done } phase_ = Done;
    // Fills body_ with the next $PAIR471 valid now; false at the end. A push that stored another set meanwhile: that set's
    // hour from its first system on, since a place in the old files says nothing of the new ones.
    bool nextOrbit();
    const EpoSlots *slots_ = nullptr;
    EpoHeader h_;
    uint32_t at_ = 0, sentAt_ = 0, acks_ = 0, hour_ = 0, offset_ = 0, set_ = 0; // set_: the number of the set offset_ is in
    uint16_t waitId_ = 0;
    uint8_t kind_ = 0, tries_ = 0;
    bool waiting_ = false;
    char body_[200];
};

} // namespace x1
