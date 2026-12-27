// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The orbit files the phone pushes (spec/app.md): the protocol, and the two slots that keep them in the
// controller's own flash (spec/firmware.md RUL-orbits_in_controller_flash, RUL-orbit_slots). Everything here runs on the host too: the flash is an interface.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace x1 {

constexpr uint8_t EPO_PROTOCOL = 4; // the one version spoken (RUL-msg_version_4_only)
constexpr size_t EPO_KINDS = 3; // 0 GPS + GLONASS (EPO_GR_3_1.DAT), 1 Galileo (EPO_GAL_7.DAT), 2 BDS (EPO_BDS_3.DAT)
constexpr uint32_t EPO_CAP[EPO_KINDS] = {64 * 1024, 64 * 1024, 48 * 1024}; // a file larger is refused
constexpr uint32_t NVM_PAGE = 4096;
constexpr uint32_t SLOT_SIZE = NVM_PAGE + 64 * 1024 + 64 * 1024 + 48 * 1024; // its header page, then the files

uint32_t crc32(const uint8_t *p, size_t n, uint32_t crc = 0); // IEEE, as zlib and java.util.zip.CRC32

// The controller's flash, as the slots see it: 4 KB pages, writes of whole 32-bit words.
struct Nvm {
    virtual ~Nvm() {}
    virtual bool read(uint32_t addr, void *out, size_t n) = 0;
    virtual bool write(uint32_t addr, const void *in, size_t n) = 0; // addr and n multiples of 4
    virtual bool erase(uint32_t addr) = 0;                           // one page
    virtual bool flush() { return true; } // what a write cache holds, to the flash
    // True: a write erases what it needs itself (the core's page cache does), so nothing is erased in advance.
    virtual bool erasesItself() const { return false; }
};

struct EpoFile {
    bool present = false;
    uint32_t firstHour = 0; // GPS hour of its first record, as the phone reads it: newer is larger
    uint32_t size = 0, crc = 0;
};

// The morning start, as the phone sends it (spec/app.md RUL-msg_01_morning_start, RUL-msg_01_clock_change, spec/firmware.md RUL-morning_start_content): the phone's local time.
struct MorningSchedule {
    bool on = false;
    uint16_t minute = 0;  // of the local day, 0..1439
    int16_t offset = 0;   // the phone's local time minus UTC, minutes, when it sent this
    uint16_t lastDay = 0; // the local date of the last start, days since 2000-01-01
    uint32_t changeAt = 0;   // the phone's zone's next clock change, Unix seconds; 0: none known
    int16_t offsetAfter = 0; // the offset from then on, minutes
};

struct EpoHeader { // message 01
    uint8_t version = 0;
    uint32_t utc = 0; // Unix seconds
    uint16_t ms = 0;
    bool hasPos = false;
    int16_t lat10 = 0, lon10 = 0; // tenths of a degree
    EpoFile files[EPO_KINDS];
    MorningSchedule morning;
    uint8_t leave = 0;    // LEAVE_NOISE, LEAVE_NAG_OFF (below)
    uint16_t logId = 0;   // what the phone holds of the battery log: its id, 0 none,
    uint32_t logNext = 0; // and the next position it lacks (batterylog.h)
};
// False: not a header. Of another version, only `version` is read: the caller refuses it.
bool parseHeader(const uint8_t *p, size_t n, EpoHeader &h);

// Messages to the phone, on `result`.
enum : uint8_t { MSG_WANT = 0x81, MSG_RESULT = 0x82, MSG_DONE = 0x83, MSG_REFUSED = 0x84 };

// The leave (spec/firmware.md RUL-answer_is_the_leave, RUL-leave_tells_nag_unticked): bit 0 noise allowed (the phone not in Do Not Disturb), bit 1 the app's
// "Charge: nag when over 80 %" unticked.
constexpr uint8_t LEAVE_NOISE = 1, LEAVE_NAG_OFF = 2;

// What opened the window, told in `81`.
enum : uint8_t { CAUSE_BUTTON = 0, CAUSE_MORNING = 1, CAUSE_CABLE_IN = 2, CAUSE_CABLE_OUT = 3, CAUSE_AT_80 = 4, CAUSE_ASK = 5,
                 CAUSE_SWITCH_OFF = 6, // just before the X1 switches itself off (spec/firmware.md RUL-window_at_every_switch_off)
                 CAUSE_FULL = 7 };     // full on the cable (RUL-full_opens_window)

// The battery's flags in `81`.
enum : uint8_t { BATT_PLUGGED = 1, BATT_CHARGING = 2, BATT_KNOWN = 4, BATT_TABLE = 8, BATT_LOGGER = 16, // the charge told is no estimate; the table in use measured in every step
                 BATT_FULL = 32 }; // full: on the cable, the charger idle above 4.25 V
// The charge, as `81` tells it after the battery: 17 bytes (RUL-msg_81_charge).
enum : uint8_t {
    TELL_BEFORE_ESTIMATE = 1, // the charge before the plug an estimate
    TELL_CURVE_OWN = 2,       // the charging curve in use is the app's
    TELL_END_ESTIMATE = 4,    // the last charge's end an estimate
    TELL_ALOUD = 8,           // nagging aloud now
    TELL_NAG_OFF = 16,        // the nag off for this charge
    TELL_COUNTED = 32,        // the last charge counted in the cycles
};
struct ChargeTell {
    uint8_t cause = CAUSE_BUTTON;
    uint8_t before = 255; // the charge before the plug, %; 255 none
    uint8_t flags = 0;    // TELL_*
    uint16_t minutes = 0; // on the cable: of this charge while plugged, of the last one after
    uint16_t rate = 0;    // the charging rate: the curve's seconds from empty to 80 % over 80
    uint32_t cycles = 0;  // hundredths of a cycle
    uint8_t lastEnd = 255;       // the last charge's end, %; 255 none
    uint16_t lastPast80 = 0;     // its minutes past 80 %
    uint16_t sinceUnplug = 0xFFFF; // minutes since its unplugging; 65535 none or older
    uint8_t atSwitchOn = 255;      // the charge read at the last switch-on before the receiver started, %; 255 none (RUL-switch_on_charge_at_rest, RUL-switch_on_charge_told)
};
constexpr size_t CHARGE_TELL_BYTES = 17;
void writeChargeTell(const ChargeTell &c, uint8_t *out);
constexpr size_t BATTERY_BYTES = 6; // millivolts, percent, flags, the drain (RUL-msg_81_battery)
constexpr size_t FIRMWARE_BYTES = 3; // the firmware's version: 2, 0, 0
constexpr size_t WANT_BYTES = 3 + BATTERY_BYTES + CHARGE_TELL_BYTES + 2 + 6 + 2 + FIRMWARE_BYTES;
// The `81` answer to a header: the files wanted, the window's flags, the battery, the charge, the CRC-16 of the table
// in use (0: the X1's own), the battery log's id with the position it will be told from, and the CRC-16 of
// the charging curve in use (0: the X1's own); last the firmware's version, for the phone to show.
void wantAnswer(uint8_t want, uint8_t flags, const uint8_t battery[BATTERY_BYTES], const ChargeTell &c, uint16_t table, uint16_t logId, uint32_t logFrom,
                uint16_t curve, const uint8_t firmware[FIRMWARE_BYTES], uint8_t out[WANT_BYTES]);
// The refusal (`84`): the protocol's version spoken here and the firmware's own, so that the phone can tell which of the two is behind.
constexpr size_t REFUSED_BYTES = 2 + FIRMWARE_BYTES;
void refusal(const uint8_t firmware[FIRMWARE_BYTES], uint8_t out[REFUSED_BYTES]);
// "2.0.0" as its three numbers; zeros for a text that is not three numbers up to 255 with nothing after them.
void firmwareVersion(const char *text, uint8_t out[FIRMWARE_BYTES]);
// The receipt for the app's table (`86`) or its curve (`87`): taken 0, refused 1; the CRC-16 of the one in use after it.
constexpr size_t TAKEN_BYTES = 4;
void takenReceipt(uint8_t type, bool taken, uint16_t inUse, uint8_t out[TAKEN_BYTES]);

enum class FileResult : uint8_t { Taken = 0, ChecksumWrong = 1, TooBig = 2, Incomplete = 3 };

// The two slots. A slot holds a whole set; its header page, written last, is what makes it count.
class EpoSlots
{
  public:
    EpoSlots(Nvm &nvm, uint32_t base) : nvm_(nvm), base_(base) {}
    void mount();                       // finds the slot in use: the valid header with the highest number
    const EpoFile &held(size_t kind) const { return held_[kind]; }
    bool any() const { return active_ >= 0; }
    uint32_t number() const { return active_ < 0 ? 0 : seq_; } // of the set in use, another for each one taken; 0 none
    // The free slot, a page at a time (call until true): so that a push only writes.
    bool prepareStep();
    bool prepared() const { return nvm_.erasesItself() || erasedPages_ >= SLOT_SIZE / NVM_PAGE; }
    bool read(size_t kind, uint32_t offset, void *out, size_t n) const; // from the slot in use
    bool forget(); // both slots' headers erased: no set held (over USB, `E`)

    // A push: which files are wanted, given what the phone holds (bit k: kind k).
    uint8_t wanted(const EpoHeader &h, uint8_t &tooBig) const;
    bool begin(const EpoHeader &h, uint8_t want); // erases what is left of the free slot, copies over what is not wanted
    bool data(size_t kind, uint32_t offset, const uint8_t *p, size_t n);
    // A file complete: its last bytes and any write cache to the flash, so that it is stored when this returns true.
    bool finish(size_t kind);
    // A file of the push under way: all its bytes in (`done`), and if so its result (finished, so stored, when Taken).
    bool complete(size_t kind, FileResult &result);
    uint32_t received(size_t kind) const { return kind < EPO_KINDS ? got_[kind] : 0; }
    // At the end: each wanted file's result; the set is taken only if every one is (`committed`).
    void end(FileResult out[EPO_KINDS], bool &committed);

  private:
    uint32_t slotAddr(int s) const { return base_ + (uint32_t)s * SLOT_SIZE; }
    static uint32_t fileAt(size_t kind);
    bool flushTail(size_t kind);
    bool stored(int slot, size_t kind, const EpoFile &f) const;
    Nvm &nvm_;
    uint32_t base_;
    int active_ = -1;
    uint32_t seq_ = 0, erasedPages_ = 0;
    EpoFile held_[EPO_KINDS];
    // the push under way
    EpoHeader h_;
    uint8_t want_ = 0;
    bool broken_[EPO_KINDS] = {};
    uint32_t got_[EPO_KINDS] = {}, crc_[EPO_KINDS] = {};
    uint8_t tail_[EPO_KINDS][4] = {};
    uint8_t tailN_[EPO_KINDS] = {};
};

} // namespace x1
