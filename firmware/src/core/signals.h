// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// What the light shows: a function of the state and the time, so every pattern is tested without the device.
#pragma once
#include <stdint.h>

namespace x1 {

enum class Show : uint8_t { Dark, Searching, Logging, Best, BatteryLow, WriteError, Charging, Full, Nag };

struct Light {
    uint8_t r, g, b; // 0..255
};

// t: ms since the pattern began. plugged: 3 s between flash groups instead of 10. step: the charge, 1..5.
Light lightAt(Show s, bool plugged, uint8_t step, uint32_t t);
uint32_t chargeGroupMs(uint8_t step); // one group of charge pulses, with its pause

// While Bluetooth is on for the phone's push (spec/firmware.md RUL-push_light_replaces and the rules after it): waiting, one short white flash a second -- two when
// the X1 is switching off (Leaving), so that it is not read as a switch-on; the push coming in, blue and green in turn, four times a second; a push with errors, red at that pace for 3 s.
enum class PushShow : uint8_t { None, Waiting, Leaving, Receiving, Error };
Light pushLightAt(PushShow s, uint32_t t);

// "Best accuracy": each flash tells of the fixes since the one before it -- blue when more than half were at or under
// the limit.
class BestVote
{
  public:
    void fix(uint16_t err, uint16_t limit) { good_ += err <= limit, all_++; }
    void decide() { best_ = 2 * good_ > all_, good_ = all_ = 0; }
    void lost() { best_ = false, good_ = all_ = 0; }
    bool best() const { return best_; }

  private:
    bool best_ = false;
    uint32_t good_ = 0, all_ = 0;
};

struct Situation {
    bool logging, plugged, full, writeError, batteryLow, fix, best;
    bool nag; // off, on the cable, past 80 %: red, flashing fast (spec/firmware.md RUL-nag_light_always)
};
Show showOf(const Situation &s); // the state; battery low is not in it: its light takes turns with the state's
bool lowTurns(const Situation &s); // battery low, logging, and no write error above both: the groups of flashes alternate

// Runs the patterns over time. A new state starts its pattern at once; between the two kinds of logging only the colour
// changes, and only at the start of a group, as the vote is taken there. With `low` the groups take turns: the even ones,
// counted from 0 where the pattern began, are the state's, the odd ones battery low's (red, one slow pulse). `low` coming
// or going begins the pattern anew, so the state's group is always the first, and no flash is cut into another.
class Indicator
{
  public:
    // True once as each group of the state's flashes begins: the moment to decide(). First in every turn of the loop, then at().
    bool groupDue(bool plugged, bool low, uint32_t now);
    Light at(Show s, bool plugged, uint8_t step, uint32_t now);
    void restart(uint32_t now) { since_ = now, group_ = 0; }
    bool fades(Show s, uint32_t now) const; // after at(): the light is a pulse now, to be dimmed and not switched
    bool lowsTurn() const { return low_ && group_ % 2; } // the group under way is battery low's

  private:
    Show shown_ = Show::Dark;
    bool plugged_ = false, low_ = false;
    uint32_t since_ = 0, group_ = 0;
};

// The vibrations, in ms, 0-terminated, at power events alone: one long, switched on; two short, switching off; three
// short, too empty to switch on.
extern const uint16_t kVibrateOn[], kVibrateOff[], kVibrateNo[];

// The nag's sounds (spec/firmware.md RUL-nag_two_beeps, RUL-nag_five_beeps, RUL-beeps_hold_nothing_up) as steps in time, for a loop that goes on meanwhile: the beeps alone. A step is
// given once, when due; one asked for late moves the later ones by as much, so that every length and gap keeps its own at
// least.
class NagSound
{
  public:
    // Beep: a tone of BEEP_MS begins. BeepsOver: the last one's gap has passed.
    enum class Act : uint8_t { None, Beep, BeepsOver };
    static constexpr uint32_t BEEP_MS = 200, BEEP_EVERY_MS = 400;
    void start(uint8_t beeps, uint32_t now) { beeps_ = beeps, step_ = 0, at_ = now, wait_ = 0, busy_ = true; }
    Act poll(uint32_t now);
    void stop() { busy_ = false; }
    bool busy() const { return busy_; }

  private:
    uint8_t beeps_ = 0, step_ = 0; // step_: the next one
    bool busy_ = false;
    uint32_t at_ = 0, wait_ = 0; // the last step's time, and how long after it the next is due
};

// Milliseconds from a 32-bit count of 1024 Hz ticks, wrapping at 2^32 ms and nowhere else: the ticks' own wrap, after 48.5
// days, is counted. Asked at least once in every such span.
class LongClock
{
  public:
    uint32_t ms(uint32_t ticks)
    {
        if (ticks < last_) wraps_++;
        last_ = ticks;
        return (uint32_t)(((uint64_t)wraps_ << 32 | ticks) * 1000 / 1024);
    }

  private:
    uint32_t last_ = 0, wraps_ = 0;
};

} // namespace x1
