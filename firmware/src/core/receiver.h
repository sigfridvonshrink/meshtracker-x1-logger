// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Getting the receiver awake, set up and talking, and back when it falls silent. Decides only; main.cpp acts.
//
// After a reset the AG3335 says its first sentences and goes to sleep. It hears commands only once its wake line has
// been pulsed, and stays awake only after $PAIR382,1, which it forgets at every reset.
#pragma once
#include "nmea.h"

namespace x1 {

class Receiver
{
  public:
    enum class Act : uint8_t { None, Send, Wake, Restart }; // Send: `command`; Wake: pulse; Restart: power off and on
    void started(uint32_t now, const NmeaIn &in);           // powered, reset and pulsed
    Act poll(uint32_t now, const NmeaIn &in);
    const char *command = nullptr;

    bool ready() const { return state_ == Ready; }
    int gstAnswer() const { return gst_; } // the answer to "send GST": 0 accepted, -1 none
    uint8_t refused() const { return refused_; }
    uint32_t wakes = 0, restarts = 0;

  private:
    enum State : uint8_t { Waking, Flow, FlowOff, Setting, Ready } state_ = Waking;
    Act setting(uint32_t now); // on to the settings
    Act ask(uint32_t now, const char *text);
    void waking(uint32_t now);
    bool heard(const NmeaIn &in) const { return in.gga != gga_; }
    uint32_t since_ = 0, sent_ = 0, pulsed_ = 0, lastGga_ = 0, gga_ = 0, acks_ = 0, pairs_ = 0;
    bool flowSet_ = false; // its flow control switched off in this start of the X1: once, whatever it answers after
    uint8_t step_ = 0, tries_ = 0, refused_ = 0;
    int gst_ = -1;
};

// Whether the receiver came up without its backup memory (spec/firmware.md RUL-lost_memory_told_by_rmc), told by its own clock: one that kept it
// says the date in its first $GNRMC, one that lost it says 1980. NmeaIn keeps a date from 2026 on only (clockDay), so
// a lost one is DATED sentences without it: a first one still blank decides nothing, and silence neither.
class ColdStart
{
  public:
    static constexpr uint32_t DATED = 3;
    void started(const NmeaIn &in) { open_ = true, rmc_ = in.rmc; } // after OwnClock::started(), which clears clockDay
    void given() { open_ = false; } // the receiver given a time in this start: its clock tells nothing any more
    // True once, when the start proves cold. Asked before OwnClock::take() at each pass.
    bool lost(const NmeaIn &in)
    {
        if (!open_) return false;
        if (in.clockDay) return open_ = false;
        if (in.rmc - rmc_ < DATED) return false;
        open_ = false;
        return true;
    }

  private:
    bool open_ = false;
    uint32_t rmc_ = 0;
};

// The receiver woken for its time alone, the X1 switched off (spec/firmware.md RUL-receiver_woken_for_time, RUL-time_ask_stay_awake, RUL-time_ask_gives_up). It keeps its clock in its backup mode; the X1's
// own is lost at every start of the controller, and the morning start's alarm with it. Decides only; main.cpp acts.
class TimeAsk
{
  public:
    enum class Act : uint8_t { None, Start, Wake, Stay, Sleep, Off }; // Start: power on; Wake: pulse; Stay: $PAIR382,1; Sleep: $PAIR650,0; Off: power off
    static constexpr uint32_t GIVE_UP_MS = 10000, WAKE_MS = 2000, STAY_MS = 200, SLEEP_MS = 1000;
    // wanted: a morning start is set, the clock has no time, and nothing else is going on. got: the clock has been set. in: its sentences.
    Act poll(uint32_t now, bool wanted, bool got, const NmeaIn &in)
    {
        const bool ack = in.acks != acks_;
        acks_ = in.acks;
        switch (state_) {
        case Idle:
            if (!wanted) return Act::None;
            state_ = Listening, since_ = pulsed_ = now, sent_ = now - STAY_MS;
            return Act::Start;
        case Listening:
            stays_ |= ack && in.ackId == 382;
            // Its first sentences may have no date yet, and after them it falls asleep unless it is told to stay: as in Receiver.
            if (got || now - since_ >= GIVE_UP_MS) return tookMs = got ? now - since_ : 0, state_ = Sleeping, since_ = now, Act::Sleep;
            if (stays_) return Act::None;
            if (now - pulsed_ >= WAKE_MS) return pulsed_ = now, Act::Wake;
            if (now - sent_ >= STAY_MS) return sent_ = now, Act::Stay;
            return Act::None;
        case Sleeping:
            if (now - since_ < SLEEP_MS) return Act::None;
            state_ = Done;
            return Act::Off;
        default: return Act::None; // once a start of the controller: a receiver without its time has none a minute later either
        }
    }
    bool busy() const { return state_ == Listening || state_ == Sleeping; }
    bool done() const { return state_ == Done; }
    bool idle() const { return state_ == Idle; } // not tried yet in this start of the controller
    void end() { state_ = Done; } // the X1 switched on: the receiver is the logger's now
    uint32_t tookMs = 0;          // how long until its time came; 0: it did not

  private:
    enum State : uint8_t { Idle, Listening, Sleeping, Done } state_ = Idle;
    bool stays_ = false;
    uint32_t since_ = 0, pulsed_ = 0, sent_ = 0, acks_ = 0;
};

} // namespace x1
