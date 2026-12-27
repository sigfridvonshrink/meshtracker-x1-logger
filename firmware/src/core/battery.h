// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The battery: charge from voltage by the table in use, the charging curve, the nag while charging, the cycles. Its log: batterylog.h.
#pragma once
#include "epo.h"

namespace x1 {

constexpr uint16_t MV_EMPTY = 3300; // switch off

// The table in use: a percent every 10 mV from the switch-off, 3.30 V (spec/firmware.md RUL-table_percent_every_10_mv, RUL-table_of_a_new_x1, RUL-table_the_app_sent_last). A new
// X1's, measured, until the app sent one; what is told and kept is the app's message itself (TABLE_MAX bytes at most).
constexpr uint8_t MSG_TABLE = 0x04;
constexpr uint16_t DRAIN_DEFAULT = 186; // hundredths of a percent an hour: a new X1's, 53.7 h from full
class ChargeTable
{
  public:
    static constexpr uint16_t FIRST = MV_EMPTY, STEP = 10;
    static constexpr uint8_t MAX = 128;
    static constexpr size_t HEAD = 7, BYTES_MAX = HEAD + MAX + 2; // type, flags, drain, first step, count; the CRC-16
    ChargeTable() { reset(); }
    void reset(); // a new X1's
    // The app's message, checked against damage alone: whole, its CRC, 0 % at 3.30 V, never lower at a higher voltage,
    // 100 % at the top. False: what was in use stays.
    bool take(const uint8_t *m, size_t n);
    uint8_t percent(int mv) const;
    uint16_t drain() const { return drain_; }
    uint16_t crc() const { return crc_; }   // 0: a new X1's
    bool own() const { return fromApp_; }   // the app's is in use
    bool fullRun() const { return flags_ & 1; } // after a full run: kept at once
    bool measured() const { return flags_ & 2; }     // every step of it
    uint16_t top() const { return (uint16_t)(FIRST + STEP * (n_ - 1)); }
    // Whether `now` is to be written over `kept` (RUL-table_written_once_a_day, RUL-table_written_for_a_change, RUL-table_full_run_at_once): one from a full run at once; else at most once a
    // day, and only for a change of 1 % or more. Days since 2000-01-01, 0 when not known.
    static bool worthKeeping(const ChargeTable &kept, uint16_t keptDay, const ChargeTable &now, uint16_t day);

  private:
    uint8_t p_[MAX], n_, flags_;
    uint16_t drain_, crc_;
    bool fromApp_;
};
extern ChargeTable chargeTable; // the one in use

uint8_t percentOf(int mv);      // at rest, by the table in use
uint8_t stepOf(uint8_t percent); // 1..5: below 20, 40, 60, 80, the rest

// The nag past 80 % on the cable with the logger off (spec/firmware.md RUL-nag_until_unplugging), and its asks to the phone (RUL-asks_before_a_noise). The marks
// are the charge as it is counted on the cable (ChargeCount), latched upward, never in the first minute. The light is red and
// fast past 80 % always; the sound only with the phone's leave: two beeps every minute, past 85 % five every 10 s. No
// phone in an ask's window is leave; until an answer what is in force goes on, but the nag's first sound
// waits for the 80 % window to end. The nag off holds to the unplugging; once full, a
// phone's nag on no longer undoes it (the app re-ticks its box at full for the next charge). Full is latched too: the
// charger topping up, or the cell settling below the mark, does not end it.
class ChargeNag
{
  public:
    static constexpr uint32_t SETTLE_S = 60, ASK_EVERY_S = 600, PAIR_EVERY_S = 60, FIVE_EVERY_S = 10;
    static constexpr uint8_t MARK = 80, LOUD = 85;
    struct Step {
        uint8_t ask = 0;   // a window to open: 0 none, else its cause, CAUSE_AT_80 or CAUSE_ASK
        uint8_t beeps = 0; // 0, 2 or 5
    };
    void plugged() { *this = ChargeNag(); } // a new charge: nothing passed, leave to nag
    void lowered() { past80_ = past85_ = asked80_ = quiet_ = sounding_ = false; } // the charge told fell (RUL-nag_marks_begin_again): its marks again, the leave kept
    // Every second on the cable: seconds since the plug, the charge, the logger, full, and whether a
    // push window is open now (no sound begins meanwhile: the phone's answer may forbid it).
    Step update(uint32_t seconds, uint8_t percent, bool loggerOn, bool full, bool windowOpen);
    void answered(uint8_t leave);   // a header's leave, at any push on the cable (LEAVE_*)
    void unanswered() { noise_ = true; } // an ask's window ended with no phone: leave to nag
    bool past() const { return past80_; }
    bool red(bool full) const { return past80_ && !((full || full_) && nagOff_); } // the light: red and fast; full and the nag off, green
    bool fullSeen() const { return full_; } // full at any time in this charge, its first minute aside: it stays so to the unplugging
    bool nagOff() const { return nagOff_; }
    bool nagOffSeen() const { return nagOffSeen_; } // at any time in this charge
    bool noise() const { return noise_; }
    bool aloud() const { return past80_ && !loggerOn_ && noise_ && !nagOff_ && !quiet_; }
    uint32_t secondsPast() const { return past80_ ? lastS_ - pastFrom_ : 0; } // past 80 %, logger on or off

  private:
    bool past80_ = false, past85_ = false, asked80_ = false, quiet_ = false, sounding_ = false;
    bool noise_ = true, nagOff_ = false, nagOffSeen_ = false, loggerOn_ = false, full_ = false;
    uint32_t askAt_ = 0, soundAt_ = 0, pastFrom_ = 0, lastS_ = 0;
};

// One charge, plug to unplugging (RUL-last_charge_fields).
struct ChargeRecord {
    uint8_t before = 255, after = 255; // %; after 255: no charge known
    uint16_t minutes = 0, past80 = 0;  // on the cable; past 80 % of them
    bool beforeEstimate = false, afterEstimate = false, nagOff = false, counted = false;
};

// The charging curve in use (RUL-curve_empty_to_done, RUL-curve_51_points, RUL-curve_point_fields): from empty to the charger's "done", a point every 2 %: the seconds of charging from
// empty with the logger off, and the cable's voltage there. The app's; until it sent one, the curve of a new X1, measured.
constexpr uint8_t MSG_CURVE = 0x06;
class ChargeCurve
{
  public:
    static constexpr uint8_t POINTS = 51, STEP = 2, UNKNOWN = 255; // STEP: percent; UNKNOWN: a voltage step not known
    static constexpr size_t HEAD = 2, BYTES = HEAD + 3 * POINTS + 2; // type, flags; the CRC-16
    void reset() { *this = ChargeCurve(); } // the X1's own: a new one's
    // The app's message, checked against damage alone: whole, its CRC, the seconds from 0 and rising, the known voltages
    // never falling. False: what was in use stays.
    bool take(const uint8_t *m, size_t n);
    uint16_t crc() const { return crc_; } // 0: the X1's own
    bool own() const { return fromApp_; } // the app's is in use
    uint32_t full() const { return point(POINTS - 1); } // seconds, empty to full
    double seconds(double percent) const; // straight between two points; held within the curve
    double percent(double seconds) const;
    uint32_t stepSeconds(double seconds) const; // that the 2 % around this place take
    // Where the cable's voltage may stand on the curve, seconds: from the first place that has `mv` - BAND_MV to the last that
    // has `mv` + BAND_MV. A voltage between two points that are not neighbours, or before the first known one, gives the
    // widest place it can have, and `exact` is false. False: nothing to be had from the voltage, none being known
    // or the cable's not more than TOP_MV below the last.
    static constexpr int BAND_MV = 30, TOP_MV = 30;
    bool bounds(int mv, double &from, double &to, bool &exact) const;
    // Whether `now` is to be written over `kept`: when it differs, at most once a day. Days since 2000-01-01, 0 not known.
    static bool worthKeeping(const ChargeCurve &kept, uint16_t keptDay, const ChargeCurve &now, uint16_t day);

  private:
    uint32_t point(int i) const { return fromApp_ ? s_[i] : NEW_S[i]; }
    int stepAt(double seconds) const; // 0..POINTS - 2
    int mvAt(int i) const { const uint8_t v = fromApp_ ? v_[i] : NEW_V[i]; return v == UNKNOWN ? 0 : MV_EMPTY + 10 * v; } // 0: not known
    // A new X1's, metered from empty to the charger's stop (reference/charging_curve.csv); the app's
    // ChargingLearning has the same (tools/test_charge_curve.py).
    static constexpr uint16_t NEW_S[POINTS] = {
        0, 145, 289, 434, 578, 722, 868, 1014, 1162, 1311, 1462, 1613, 1766, 1919, 2073, 2227, 2382, 2537,
        2692, 2848, 3005, 3162, 3319, 3478, 3637, 3797, 3959, 4121, 4285, 4451, 4618, 4786, 4956, 5129, 5303,
        5479, 5659, 5841, 6026, 6216, 6418, 6637, 6876, 7141, 7439, 7781, 8183, 8668, 9277, 10090, 11270};
    static constexpr uint8_t NEW_V[POINTS] = {
        255, 67, 77, 80, 81, 81, 82, 83, 84, 85, 86, 87, 87, 88, 88, 88, 88, 89, 89, 89, 90, 90, 90, 91, 92,
        92, 93, 94, 94, 95, 96, 97, 98, 99, 100, 102, 103, 105, 106, 107, 107, 107, 107, 107, 107, 107, 108,
        108, 108, 108, 108};
    uint16_t s_[POINTS] = {};
    uint8_t v_[POINTS] = {};
    uint16_t crc_ = 0;
    bool fromApp_ = false;
};
extern ChargeCurve chargeCurve; // the one in use

// The battery log's newest reading off the cable (BatteryLog::offCable()).
struct OffCable {
    int mv = 0;           // 0: none
    bool plugged = false; // on the cable since: a start of the controller in the middle of a charge
};

// The charge before the plug (RUL-before_plug_kept_as_voltage). Read, it is a voltage, turned into a percent when told or used: the plug's own push
// may bring another table (RUL-table_the_app_sent_last), and a gain is only a gain on one scale. Counted, it is a percent.
struct BeforePlug {
    int mv = 0;
    uint8_t counted = 255; // %; 255: `mv` is what is known
    bool estimate = false;
    uint8_t percent() const { return counted != 255 ? counted : percentOf(mv); }
};

// The charge on the cable: the X1's place on the charging curve (RUL-curve_entered_before_plug, RUL-curve_walked_by_clock, RUL-curve_bounded_by_voltage), entered at the charge before the plug, walked by the
// seconds the charger is busy and bounded by the cable's voltage. What is told never falls, and stops at 99 until the charger
// is done. After the unplugging it stands until the first reading off the cable; the charge's result waits for the one a
// minute after. The place is kept as the seconds walked from the entry: a table or a curve that comes during the charge
// is used for the whole of it.
class ChargeCount
{
  public:
    // The charge before the plug, in this order: the last reading on battery (`read`: one was made since the start or the
    // last charge) when under 10 min old; the battery log's newest; the first on the cable, an estimate. Plugged in again
    // before any reading, it is the count's last value.
    void plugged(bool read, uint32_t ageS, int batteryMv, const OffCable &log, int cableMv);
    static constexpr uint32_t SETTLED_S = 120; // since the plug: from here on the voltage tells the place
    // On the cable: seconds since the plug, the charger, the logger, full, and the cable's voltage.
    // True: the charge told fell, a guessed charge before the plug put right by the voltage — the nag's marks begin again.
    bool at(uint32_t seconds, bool busy, bool logger, bool full, int cableMv);
    uint8_t percent() const { return percent_; } // 255: none counted since the start
    // The charge told is an estimate: the one before the plug is.
    bool estimate() const { return before_.estimate && !full_; }
    double place() const { return chargeCurve.seconds(before_.percent()) + walked_; } // seconds along the curve in use
    uint32_t busy() const { return busy_; } // seconds the charger was busy in this charge
    const BeforePlug &before() const { return before_; }

    // The result: at the unplugging as counted; complete with the reading one minute after (mV), or, plugged
    // in again before it, as counted, an estimate.
    void unplugged(uint32_t minutes, uint32_t past80, bool nagOff);
    bool resting() const { return resting_; } // unplugged, the result not complete
    const ChargeRecord &result() const { return result_; }
    const ChargeRecord &rested(int mv);
    const ChargeRecord &replugged();

  private:
    BeforePlug before_;
    uint8_t percent_ = 255;
    bool full_ = false, resting_ = false; // full_: at any time in this charge
    uint32_t at_ = 0, busy_ = 0;
    double walked_ = 0; // from the entry, seconds of the curve
    ChargeRecord result_;
};

// Whether the awake controller may go to its deepest sleep: off, unplugged, nothing shown or pressed, and no window
// open — the window just before a switch-off (RUL-off_when_window_ends) and the unplugging's (RUL-cable_out_opens_window) are waited for to their end.
struct Awake {
    bool logging, plugged, resting, showing, pressed, window;
    bool timeOwed = false; // a morning start set, the clock empty, the receiver not asked yet in this start (RUL-time_ask_before_sleep)
};
inline bool sleepDue(const Awake &a) { return !a.logging && !a.plugged && !a.resting && !a.showing && !a.pressed && !a.window && !a.timeOwed; }

constexpr uint8_t CYCLE_MIN_GAIN = 5;   // %: a shorter charge is neither counted nor written
constexpr size_t CYCLES_BYTES = 1 + 4 + 7 + 1;

// The battery cycles and the last charge: `/x1cycles`, written only at the end of a charge that counted.
class Cycles
{
  public:
    // A charge's complete result: counted, its gain added to the cycles, when it gained 5 % or more. True:
    // counted, so the file is to be written.
    bool add(ChargeRecord r);
    uint32_t cycles() const { return cycles_; } // hundredths: a percent of gain is a hundredth of a cycle
    // The serial line that sets the cycles (RUL-serial_sets_cycles, RUL-serial_cycles_digits): `C` and the hundredths, 1 to 6 digits, nothing else.
    static bool command(const char *l, uint32_t &hundredths);
    void set(uint32_t hundredths) { cycles_ = hundredths; } // the last charge stays as it is
    bool hasLast() const { return last_.after != 255; }
    const ChargeRecord &last() const { return last_; }
    void write(uint8_t *b) const;          // CYCLES_BYTES: 'Z', the cycles, the last charge, a check byte
    bool read(const uint8_t *b, size_t n); // false, and nothing known, unless whole and checked

  private:
    uint32_t cycles_ = 0;
    ChargeRecord last_;
};

} // namespace x1
