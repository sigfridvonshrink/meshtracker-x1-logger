// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "battery.h"
#include "fix.h"
#include <string.h>

namespace x1 {

// A new X1's table: a percent every 10 mV from the switch-off, one run from full with the logger on
// (reference/logging_curve.csv); the app's Curve.fresh is the same (tools/test_charge_curve.py).
static const uint8_t NEW_P[] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 4, 4, 4, 4,
    5, 5, 5, 7, 12, 14, 15, 18, 19, 21, 24, 27, 29, 33, 35, 38, 41, 44, 47, 49, 51, 53, 55, 57, 57, 59, 61,
    62, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 74, 76, 76, 78, 78, 80, 81, 82, 83, 84, 84, 86,
    86, 87, 88, 89, 90, 91, 92, 94, 94, 95, 96, 97, 98, 99, 100};

ChargeTable chargeTable;
ChargeCurve chargeCurve;

void ChargeTable::reset()
{
    memset(p_, 100, sizeof p_);
    memcpy(p_, NEW_P, sizeof NEW_P);
    n_ = sizeof NEW_P, flags_ = 0, drain_ = DRAIN_DEFAULT, crc_ = 0, fromApp_ = false;
}

bool ChargeTable::take(const uint8_t *m, size_t n)
{
    if (n < HEAD + 2 + 2 || m[0] != MSG_TABLE) return false;
    const uint8_t count = m[6];
    if (count < 2 || count > MAX || n != HEAD + count + 2u) return false;
    const uint16_t crc = (uint16_t)(m[n - 2] | m[n - 1] << 8);
    if (crc != crc16(m, n - 2) || (m[4] | m[5] << 8) != FIRST) return false;
    const uint8_t *p = m + HEAD;
    if (p[0] != 0 || p[count - 1] != 100 || !(m[2] | m[3])) return false;
    for (uint8_t i = 1; i < count; i++)
        if (p[i] < p[i - 1]) return false;
    memcpy(p_, p, count);
    n_ = count, flags_ = m[1], drain_ = (uint16_t)(m[2] | m[3] << 8), crc_ = crc, fromApp_ = true;
    return true;
}

uint8_t ChargeTable::percent(int mv) const
{
    if (mv <= FIRST) return 0;
    const int i = (mv - FIRST) / STEP;
    if (i >= n_ - 1) return 100;
    return (uint8_t)(p_[i] + (p_[i + 1] - p_[i]) * ((mv - FIRST) % STEP) / STEP);
}

bool ChargeTable::worthKeeping(const ChargeTable &kept, uint16_t keptDay, const ChargeTable &now, uint16_t day)
{
    if (!now.fromApp_ || (kept.fromApp_ && kept.crc_ == now.crc_)) return false;
    if (!kept.fromApp_ || now.fullRun()) return true;
    if (day && day == keptDay) return false;
    const int d = (int)now.drain_ - kept.drain_;
    if ((d < 0 ? -d : d) * 100 >= kept.drain_) return true;
    if (now.n_ != kept.n_) return true;
    return memcmp(now.p_, kept.p_, now.n_) != 0; // a whole percent at any step
}

uint8_t percentOf(int mv) { return chargeTable.percent(mv); }

bool ChargeCurve::take(const uint8_t *m, size_t n)
{
    if (n != BYTES || m[0] != MSG_CURVE) return false;
    const uint16_t crc = (uint16_t)(m[n - 2] | m[n - 1] << 8);
    if (crc != crc16(m, n - 2)) return false;
    ChargeCurve c;
    uint8_t high = 0;
    for (int i = 0; i < POINTS; i++) {
        const uint8_t *p = m + HEAD + 3 * i;
        c.s_[i] = (uint16_t)(p[0] | p[1] << 8), c.v_[i] = p[2];
        if (i ? c.s_[i] <= c.s_[i - 1] : c.s_[i] != 0) return false;
        if (p[2] == UNKNOWN) continue;
        if (p[2] < high) return false;
        high = p[2];
    }
    c.crc_ = crc, c.fromApp_ = true;
    *this = c;
    return true;
}

int ChargeCurve::stepAt(double s) const
{
    int i = 0;
    while (i < POINTS - 2 && s >= point(i + 1)) i++;
    return i;
}

double ChargeCurve::seconds(double p) const
{
    if (p <= 0) return 0;
    if (p >= 100) return full();
    const int i = (int)(p / STEP);
    return point(i) + (p - i * STEP) / STEP * (point(i + 1) - point(i));
}

double ChargeCurve::percent(double s) const
{
    if (s <= 0) return 0;
    if (s >= full()) return 100;
    const int i = stepAt(s);
    return i * STEP + (s - point(i)) * STEP / (point(i + 1) - point(i));
}

uint32_t ChargeCurve::stepSeconds(double s) const
{
    const int i = stepAt(s);
    return point(i + 1) - point(i);
}

bool ChargeCurve::bounds(int mv, double &from, double &to, bool &exact) const
{
    int last = POINTS - 1;
    while (last >= 0 && !mvAt(last)) last--;
    if (last < 0 || mv + TOP_MV >= mvAt(last)) return false;
    exact = true;
    const auto between = [this](int a, int b, int v) { return point(a) + (double)(v - mvAt(a)) * (point(b) - point(a)) / (mvAt(b) - mvAt(a)); };
    // the first place with the lower voltage: past the last known point below it
    const int low = mv - BAND_MV, high = mv + BAND_MV;
    int a = -1, b = 0;
    for (; !mvAt(b) || mvAt(b) < low; b++)
        if (mvAt(b)) a = b;
    if (a >= 0 && b == a + 1) from = between(a, b, low);
    else from = a < 0 ? 0 : point(a), exact = exact && b == 0;
    // the last place with the higher one: before the first known point above it
    for (a = b = last; a >= 0 && (!mvAt(a) || mvAt(a) > high); a--)
        if (mvAt(a)) b = a;
    if (a >= 0 && b == a + 1) to = between(a, b, high);
    else to = point(b), exact = exact && b == 0;
    return true;
}

bool ChargeCurve::worthKeeping(const ChargeCurve &kept, uint16_t keptDay, const ChargeCurve &now, uint16_t day)
{
    if (!now.fromApp_ || (kept.fromApp_ && kept.crc_ == now.crc_)) return false;
    return !kept.fromApp_ || !day || day != keptDay;
}

uint8_t stepOf(uint8_t p) { return p >= 80 ? 5 : (uint8_t)(1 + p / 20); }

ChargeNag::Step ChargeNag::update(uint32_t s, uint8_t percent, bool loggerOn, bool full, bool windowOpen)
{
    Step st;
    loggerOn_ = loggerOn;
    if (s < SETTLE_S) return st; // the first minute only settles: the voltage jumps at plug-in
    full_ |= full;
    if (!past80_ && percent >= MARK) past80_ = true, pastFrom_ = s;
    past85_ |= percent >= LOUD;
    lastS_ = s;
    if (!past80_) return st;
    if (loggerOn) return sounding_ = false, st; // logging: the light shows the logging, and nothing asks or sounds
    if (quiet_ && !windowOpen) quiet_ = false;   // the 80 % window has ended: the nag starts
    if (!asked80_) {
        asked80_ = quiet_ = true, askAt_ = s;
        st.ask = CAUSE_AT_80;
        return st;
    }
    if (s - askAt_ >= ASK_EVERY_S) askAt_ = s, st.ask = CAUSE_ASK;
    if (!aloud()) return sounding_ = false, st;
    if (st.ask || windowOpen) return st; // held while Bluetooth is on; due again as soon as it is off
    if (!sounding_ || s - soundAt_ >= (past85_ ? FIVE_EVERY_S : PAIR_EVERY_S)) {
        sounding_ = true, soundAt_ = s;
        st.beeps = past85_ ? 5 : 2;
    }
    return st;
}

void ChargeNag::answered(uint8_t leave)
{
    noise_ = (leave & LEAVE_NOISE) != 0;
    // Once full, the nag off holds to the unplugging: the app ticks its box again at full, for the next charge (RUL-app_nag_ticks_itself)
    nagOff_ = (leave & LEAVE_NAG_OFF) || (full_ && nagOff_);
    nagOffSeen_ |= nagOff_;
}

void ChargeCount::plugged(bool read, uint32_t ageS, int batteryMv, const OffCable &log, int cableMv)
{
    BeforePlug b;
    if (!read && percent_ != 255) b.counted = percent_, b.estimate = estimate();
    else if (read && ageS < 600) b.mv = batteryMv;
    else if (log.mv) b.mv = log.mv, b.estimate = log.plugged;
    else b.mv = cableMv, b.estimate = true;
    *this = ChargeCount();
    before_ = b, percent_ = b.percent();
}

bool ChargeCount::at(uint32_t s, bool busy, bool logger, bool full, int cableMv)
{
    const uint32_t d = s > at_ ? s - at_ : 0;
    at_ = s;
    full_ |= full;
    const double entry = chargeCurve.seconds(before_.percent()), end = chargeCurve.full();
    double p = entry + walked_;
    if (busy) {
        busy_ += d;
        // The logger on: a second gives the curve's gain there less the drain's, here in the curve's own seconds. The drain is
        // in hundredths of a percent an hour.
        if (!logger) p += d;
        else for (uint32_t i = 0; i < d; i++) p += 1 - (double)chargeTable.drain() * chargeCurve.stepSeconds(p) / (360000.0 * ChargeCurve::STEP);
    }
    p = p < 0 ? 0 : p > end ? end : p;
    double from, to;
    bool exact, placed = false;
    if (busy && !logger && s >= SETTLED_S && chargeCurve.bounds(cableMv, from, to, exact)) {
        p = p < from ? from : p > to ? to : p;
        placed = exact && before_.estimate;
    }
    constexpr double WHOLE = 1e-6; // a percent just reached is reached, whatever the arithmetic's last digit
    uint8_t told = (uint8_t)(chargeCurve.percent(p) + WHOLE);
    if (placed) before_.counted = told, before_.estimate = false;
    walked_ = p - (placed ? chargeCurve.seconds(before_.percent()) : entry);
    if (told > 99) told = 99;
    if (full_) told = 100;
    const bool fell = placed && told < percent_; // a guess put right by the voltage: the one fall there is
    if (told >= percent_ || fell) percent_ = told;
    return fell;
}

void ChargeCount::unplugged(uint32_t minutes, uint32_t past80, bool nagOff)
{
    result_ = ChargeRecord();
    result_.before = before_.percent(), result_.after = percent_;
    result_.minutes = (uint16_t)(minutes < 65535 ? minutes : 65535), result_.past80 = (uint16_t)(past80 < 65535 ? past80 : 65535);
    result_.beforeEstimate = before_.estimate, result_.afterEstimate = estimate(), result_.nagOff = nagOff;
    resting_ = true;
}

const ChargeRecord &ChargeCount::rested(int mv)
{
    resting_ = false;
    result_.before = before_.percent(), result_.after = percentOf(mv); // both by the table in use: the unplugging's push may have brought it
    result_.afterEstimate = false;
    return result_;
}

const ChargeRecord &ChargeCount::replugged()
{
    resting_ = false;
    result_.afterEstimate = true;
    return result_;
}

static uint32_t g32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void p32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

bool Cycles::add(ChargeRecord r)
{
    r.counted = false;
    const int gain = r.before > 100 || r.after > 100 ? 0 : (int)r.after - r.before;
    if (gain >= CYCLE_MIN_GAIN) {
        r.counted = true;
        cycles_ += (uint32_t)gain;
    }
    last_ = r;
    return r.counted;
}

bool Cycles::command(const char *l, uint32_t &hundredths)
{
    if (*l++ != 'C') return false;
    uint32_t v = 0;
    size_t n = 0;
    for (; *l >= '0' && *l <= '9'; l++, n++) {
        if (n == 6) return false;
        v = v * 10 + (uint32_t)(*l - '0');
    }
    if (!n || *l) return false;
    hundredths = v;
    return true;
}

void Cycles::write(uint8_t *b) const
{
    b[0] = 'Z';
    p32(b + 1, cycles_);
    uint8_t *l = b + 5;
    l[0] = last_.before, l[1] = last_.after;
    l[2] = (uint8_t)last_.minutes, l[3] = (uint8_t)(last_.minutes >> 8);
    l[4] = (uint8_t)last_.past80, l[5] = (uint8_t)(last_.past80 >> 8);
    l[6] = (uint8_t)((last_.beforeEstimate ? 1 : 0) | (last_.afterEstimate ? 2 : 0) | (last_.nagOff ? 4 : 0) | (last_.counted ? 8 : 0));
    b[CYCLES_BYTES - 1] = crc8(b, CYCLES_BYTES - 1);
}

bool Cycles::read(const uint8_t *b, size_t n)
{
    *this = Cycles();
    if (n != CYCLES_BYTES || b[0] != 'Z' || b[CYCLES_BYTES - 1] != crc8(b, CYCLES_BYTES - 1)) return false; // of another layout
    cycles_ = g32(b + 1);
    const uint8_t *l = b + 5;
    last_.before = l[0], last_.after = l[1];
    last_.minutes = (uint16_t)(l[2] | l[3] << 8), last_.past80 = (uint16_t)(l[4] | l[5] << 8);
    last_.beforeEstimate = l[6] & 1, last_.afterEstimate = l[6] & 2, last_.nagOff = l[6] & 4, last_.counted = l[6] & 8;
    return true;
}

} // namespace x1
