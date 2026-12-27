// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "signals.h"

namespace x1 {

static constexpr uint16_t SHORT = 150, LONG = 700;
const uint16_t kVibrateOn[] = {LONG, 0}, kVibrateOff[] = {SHORT, SHORT, 0}, kVibrateNo[] = {SHORT, SHORT, SHORT, 0};

static constexpr uint32_t FLASH_ON = 60, FLASH_EVERY = 360, LONG_ON = 800, PULSE = 1000, PULSE_EVERY = 1300, GROUP_GAP = 2500;

uint32_t chargeGroupMs(uint8_t step) { return step * PULSE_EVERY + GROUP_GAP; }

static bool flashes(uint32_t t, uint32_t n) { return t / FLASH_EVERY < n && t % FLASH_EVERY < FLASH_ON; }
static Light pulse(uint32_t p) { return p >= PULSE ? Light{0, 0, 0} : Light{(uint8_t)((p < PULSE / 2 ? p : PULSE - p) * 255 / (PULSE / 2)), 0, 0}; } // rises and falls

Light lightAt(Show s, bool plugged, uint8_t step, uint32_t t)
{
    const uint32_t in = t % (plugged ? 3000 : 10000);
    switch (s) {
    case Show::Searching: return in < LONG_ON ? Light{0, 255, 0} : Light{0, 0, 0};
    case Show::Logging: return flashes(in, 1) ? Light{0, 255, 0} : Light{0, 0, 0};
    case Show::Best: return flashes(in, 2) ? Light{0, 0, 255} : Light{0, 0, 0};
    case Show::BatteryLow: return pulse(in); // the charge's shape, its lowest count (RUL-charge_as_slow_pulses)
    case Show::WriteError: return t % 200 < 100 ? Light{255, 0, 0} : Light{0, 0, 0};
    case Show::Full: return {0, 255, 0};
    case Show::Nag: return t % 400 < 200 ? Light{255, 0, 0} : Light{0, 0, 0}; // fast, without pause; slower than a write error's
    case Show::Charging: {
        const uint32_t g = t % chargeGroupMs(step), p = g % PULSE_EVERY;
        return g >= step * PULSE_EVERY ? Light{0, 0, 0} : pulse(p);
    }
    default: return {0, 0, 0};
    }
}

Show showOf(const Situation &s)
{
    if (!s.logging) return !s.plugged ? Show::Dark : s.nag ? Show::Nag : s.full ? Show::Full : Show::Charging;
    if (s.writeError) return Show::WriteError;
    if (!s.fix) return Show::Searching;
    return s.best ? Show::Best : Show::Logging;
}

bool lowTurns(const Situation &s) { return s.logging && s.batteryLow && !s.writeError; }

bool Indicator::groupDue(bool plugged, bool low, uint32_t now)
{
    if (plugged != plugged_ || low != low_) plugged_ = plugged, low_ = low, restart(now);
    const uint32_t g = (now - since_) / (plugged ? 3000 : 10000);
    const bool due = g != group_;
    group_ = g;
    return due && !lowsTurn();
}

Light Indicator::at(Show s, bool plugged, uint8_t step, uint32_t now)
{
    const auto logs = [](Show x) { return x == Show::Logging || x == Show::Best; };
    if (s != shown_ && !(logs(s) && logs(shown_))) restart(now);
    shown_ = s;
    return lightAt(lowsTurn() ? Show::BatteryLow : s, plugged, step, now - since_);
}

bool Indicator::fades(Show s, uint32_t now) const
{
    return lowsTurn() ? (now - since_) % (plugged_ ? 3000 : 10000) < PULSE : s == Show::Charging; // battery low: its pulse only, the dimmer off after it
}

Light pushLightAt(PushShow s, uint32_t t)
{
    switch (s) {
    case PushShow::Waiting: return t % 1000 < 100 ? Light{255, 255, 255} : Light{0, 0, 0};
    case PushShow::Leaving: return t % 1000 < 300 && t % 200 < 100 ? Light{255, 255, 255} : Light{0, 0, 0};
    case PushShow::Receiving: return t / 125 % 2 ? Light{0, 0, 255} : Light{0, 255, 0};
    case PushShow::Error: return t % 250 < 125 ? Light{255, 0, 0} : Light{0, 0, 0};
    default: return Light{0, 0, 0};
    }
}

NagSound::Act NagSound::poll(uint32_t now)
{
    if (!busy_ || now - at_ < wait_) return Act::None;
    at_ = now;
    if (step_++ < beeps_) return wait_ = BEEP_EVERY_MS, Act::Beep;
    return busy_ = false, Act::BeepsOver;
}

} // namespace x1
