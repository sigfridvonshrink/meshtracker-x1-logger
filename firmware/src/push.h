// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The phone's push over Bluetooth (spec/app.md): the window, the service, the messages, the orbit slots.
// Bluetooth is started at the first window only, and is off but for those 60 s.
#pragma once
#include "core/batterylog.h"
#include "core/epo.h"
#include "core/rtc.h"
#include "core/signals.h"

// The one clock of main.cpp and of the push, ms since the controller's start: it wraps at 2^32 ms exactly, so that `now -
// since` holds across it. The core's millis() goes back to 0 at 4 194 304 000 instead. Defined in main.cpp.
uint32_t clockMs();

namespace push {

// What a push needs of main: the battery log and the lock its flash is shared under; the table and the
// charging curve in use, and one taken.
struct Host {
    x1::BatteryLog *log;
    void (*lock)();
    void (*unlock)();
    uint16_t (*tableCrc)();                                       // 0: the X1's own
    bool (*table)(const uint8_t *message, size_t n, uint32_t utc); // false: damaged, not taken
    uint16_t (*curveCrc)();                                       // 0: the X1's own
    bool (*curve)(const uint8_t *message, size_t n, uint32_t utc); // likewise
    const char *version;                                          // the firmware's, "2.0.0"
};
void setup(const Host &h);   // draws the pairing PIN (RUL-pin_new_at_every_start); mounts the orbit slots; no radio yet
uint32_t pin();              // the PIN now, for the drive only: never printed
bool pinChanged();           // a new one was drawn since the last call (after a pairing was tried)
// Bluetooth on for at most 60 s (RUL-window_60_s_from_last_cause, RUL-user_cause_restarts_window, RUL-pairing_has_30_s_more): at switch-on, a double click, the morning start, the cable in or out, the
// charge's asks (x1::CAUSE_*). A window open with no push yet takes the new cause, and for a user's one -- all but the
// charge's asks and its end -- its 60 s begin again; one with a push already, or ending, is followed by the new window.
// A pairing under way at the end of the 60 s has 30 s more, until its link ends.
void open(uint32_t now, uint8_t cause = x1::CAUSE_BUTTON);
void poll(uint32_t now);     // in loop(): messages, results, the 60 s
uint16_t random16();         // from the controller's generator, never 0
// A window has ended since the last call. `asked`: the charge asked for leave in it (CAUSE_AT_80, CAUSE_ASK), whatever
// cause it took after; `pushed`: a header came.
bool ended(bool &asked, bool &pushed);
// A push's header has come since the last call: what the receiver is to be given. `at`: the clockMs() it arrived at, which
// its time belongs to; the slot's copying comes between (seconds).
bool header(x1::EpoHeader &h, uint32_t &at);
const x1::MorningSchedule &morning(); // the morning start as last sent by the phone (kept through switch-offs)
const x1::MorningSchedule &morningBefore(); // as it was before the last header took its place
x1::PushShow show(uint32_t now); // what the light shows meanwhile (RUL-push_light_replaces)
bool on();
bool erring(uint32_t now); // a failed push's red light still to be shown out
bool waiting(); // on, and nothing more: no link up, nothing come in
// The battery for the `81` answer (RUL-msg_81_battery): millivolts, the percent, its flags (x1::BATT_*) and the drain in hundredths of a percent an hour.
void battery(uint16_t mv, uint8_t percent, uint8_t flags, uint16_t rate);
// The charge for `81` (RUL-msg_81_charge, RUL-msg_81_charge_cause); its cause is the window's own.
void charge(const x1::ChargeTell &c);
const x1::EpoSlots &slots();
bool forget(); // the orbit files held, forgotten (`E` over USB)
uint32_t pushes(); // headers taken since the start, for `i`
uint32_t lost();   // messages lost: the queue to loop() full
void describe(char *out, size_t n); // for `i`: the heap, the RAM for a file, what came in
void describePairing(char *out, size_t n); // for `i`: how the last pairing went, and the bonds kept; nothing secret

// The small files of the controller's flash, in the bond store's file system: each rewritten whole. The new content goes
// to a second name, is read back, and is renamed over the old: at every instant one whole copy is there. False: not
// kept, tried twice; the old one stays.
bool writeWhole(const char *path, const uint8_t *b, size_t n);
// Its content, up to n bytes; how many, 0: none. A second name left by a reset goes, or, with no first one, takes its
// place: the reader's own check decides on it.
size_t readWhole(const char *path, uint8_t *b, size_t n);

} // namespace push
