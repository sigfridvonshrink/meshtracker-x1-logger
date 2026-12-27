// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The battery log (spec/firmware.md RUL-log_of_the_cells_life, RUL-log_line_seconds, RUL-log_boot_line, RUL-log_anchor_line, RUL-battery_log_sectors, RUL-log_line_8_bytes): the cell's whole life in one journal of 8-byte lines, in the
// flash's first 16 sectors. How it is sent to the phone (spec/app.md RUL-msg_85_when_sent, RUL-msg_85_log, RUL-app_log_lines_lacked), and a log
// loaded over USB (RUL-serial_load_command, RUL-load_replaces_log).
//
// A line, most significant bits first: type 4, A 22, B 30, CRC-8 of the seven bytes before. A place never written is all
// ones. A line's position counts every place since the log was last emptied, torn ones included: it only grows.
#pragma once
#include "flash.h"
#include "battery.h"
#include "fix.h"
#include "rtc.h"

namespace x1 {

constexpr uint32_t LOG_SECTORS = 16; // sectors 0..15 of the flash; the tracks after them
constexpr size_t LINE_BYTES = 8;
constexpr uint32_t LOG_EPOCH = 1767225600; // 2026-01-01 UTC: what the log's times count from
constexpr uint32_t LOG_NO_UTC = 0x3FFFFFFF;
constexpr uint32_t LOG_SECONDS_MAX = 0x3FFFFF; // 48 days: past it a new boot line starts the count again
constexpr int16_t NO_TEMP = 32767;

// None: a place that cannot be read, as it is told to the phone; never written.
enum class LineKind : uint8_t { None = 0, Boot = 1, Anchor = 2, Reading = 3 };

struct Reading {
    uint16_t mv = 0;
    int16_t temp = NO_TEMP; // 0.1 °C
    bool logger = false, plugged = false, charging = false;
    bool rest = false;   // one minute after an unplugging
    bool loaded = false; // came over USB (RUL-load_lines_marked)
};

struct LogLine {
    LineKind kind = LineKind::None;
    uint32_t a = 0;   // the boot's number, or seconds since the boot
    uint32_t utc = 0; // Unix seconds, 0 none: a boot's, an anchor's
    Reading r;
};
void writeLine(const LogLine &l, uint8_t out[LINE_BYTES]);
bool readLine(const uint8_t in[LINE_BYTES], LogLine &l); // false: never written, torn or damaged

// A reading on battery for the log: the mean of the last six (a minute), so that one reading's noise makes no line.
class Settled
{
  public:
    void restart() { n_ = 0; }
    int add(int mv);

  private:
    int v_[6] = {};
    uint32_t n_ = 0;
};

// Which readings make a line (RUL-log_steps_count_from, RUL-log_temperature_moves_nothing). The voltage's steps and the hour count from the last line that the voltage's rule,
// the hour, the first reading or a change of the logger or the cable made; a line for anything else leaves both, and the
// direction, as they are.
class LinePicker
{
  public:
    static constexpr int STEP_MV = 10, BACK_MV = 20, STEP_TEMP = 2;
    static constexpr uint32_t EVERY_S = 3600;
    void restart() { has_ = false; }
    bool due(uint32_t seconds, const Reading &r) const;
    void taken(uint32_t seconds, const Reading &r);

  private:
    int stepped(const Reading &r) const; // the voltage's rule: 1 a step up, -1 one down, 0 none
    bool has_ = false;
    int dir_ = 0; // the voltage's direction: -1 falling, 1 rising, 0 not known
    uint32_t at_ = 0;
    Reading last_; // the last line's, but for the voltage: that of the line the steps count from
};

class BatteryLog
{
  public:
    static constexpr uint32_t HEAD = 32, PER = (SECTOR - HEAD) / LINE_BYTES;
    explicit BatteryLog(Flash &f) : fl_(f) {}
    // `freshId`: the id if there is no log yet (not 0). A new boot begins: its line is written with the first other one.
    void mount(uint16_t freshId);
    // The time of this boot as the controller counts it, and UTC if the clock is trusted (0: not). Of every call the
    // seconds only grow.
    bool sample(uint32_t seconds, const Reading &r, uint32_t utc); // keeps a line if one is due
    bool keep(uint32_t seconds, const Reading &r, uint32_t utc);   // keeps a line, due or not
    bool anchor(uint32_t seconds, uint32_t utc);
    // The newest reading off the cable, for the charge before the plug (RUL-before_plug_from_log, RUL-before_plug_never_loaded). Read back from the last line to it: for once
    // a plug-in. A loaded line ends the search: it and all before it are another run's (RUL-before_plug_never_loaded).
    OffCable offCable();

    uint16_t id() const { return id_; }
    uint32_t oldest() const { return seq_ ? (seq_ - sectors_) * PER : 0; } // positions: the oldest place held,
    uint32_t next() const { return seq_ ? (seq_ - 1) * PER + n_ : 0; }     // and the next one to be written
    bool raw(uint32_t position, uint8_t out[LINE_BYTES]); // the place as it is; false: not held
    uint32_t boot() const { return boot_; }
    // Everything there was goes, for these lines (RUL-load_replaces_log, RUL-load_new_id, RUL-load_new_boot_line; checked before, LogLoader). A new boot begins after them.
    bool replace(const uint8_t *lines, uint32_t n, uint16_t id);

    // `X1_battery.csv` (RUL-battery_file_columns, RUL-battery_file_same_width): the heading, then a row a place, all of one width.
    static constexpr size_t ROW = 65;
    static const char *heading();
    void redate() { datedTo_ = 0; } // the anchors may have changed since: before the rows are read anew
    // The rows as they are now (RUL-battery_file_percent, RUL-battery_file_dates_at_plug_in): the percents by this table, the dates by the anchors there are, whatever comes
    // after. Until it is called, and after mount() or replace(), the table in use and every anchor.
    void freeze(const ChargeTable &table) { frozenTable_ = table, frozenTo_ = next(), frozen_ = true, redate(); }
    void row(uint32_t position, char out[ROW]);
    // UTC of the newest row that has one, 0 none. It reads back from the last line to that row's boot, all of the log
    // when no boot is dated: for once a plug-in.
    uint32_t newest();

  private:
    bool put(const LogLine &l);
    bool begin(uint32_t &seconds, uint32_t utc); // the boot line if it is still owed, and again after 48 days
    void date(uint32_t position); // the boot around a position, for row()
    uint32_t sectorOf(uint32_t seq) const { return (cur_ + LOG_SECTORS - (seq_ - seq) % LOG_SECTORS) % LOG_SECTORS; }

    Flash &fl_;
    uint16_t id_ = 0;
    uint32_t cur_ = LOG_SECTORS - 1, seq_ = 0, sectors_ = 0, n_ = 0; // seq_: 0 empty; n_: lines in the sector cur_
    uint32_t boot_ = 0;     // the newest boot's number
    bool owed_ = true;      // its line not written yet
    bool first_ = true;     // the first since the controller's start: its second 0 is that start
    uint32_t base_ = 0, seen_ = 0;
    LinePicker pick_;
    // row()'s: the boot [datedFrom_, datedTo_) and what second 0 of it was
    uint32_t datedFrom_ = 0, datedTo_ = 0, datedBoot_ = 0, datedZero_ = 0;
    ChargeTable frozenTable_; // freeze()'s
    uint32_t frozenTo_ = 0;
    bool frozen_ = false;
};

// The log to the phone, once its files are in: messages of up to 29 lines, a receipt awaited after every 8 and at the
// end, and on from the position the receipt gives.
enum : uint8_t { MSG_LOG = 0x85, MSG_TABLE_RECEIPT = 0x86, MSG_CURVE_RECEIPT = 0x87, MSG_LOG_RECEIPT = 0x05 };
class LogSender
{
  public:
    static constexpr size_t OVERHEAD = 10, LINES = 29, BYTES_MAX = OVERHEAD + LINES * LINE_BYTES;
    static constexpr uint8_t BATCH = 8, TRIES = 3, LAST = 0x80;
    static constexpr uint32_t WAIT_MS = 2000;
    static constexpr size_t RECEIPT_BYTES = 9;
    enum class State : uint8_t { Idle, Sending, Done, Failed };
    // Where the telling will start, from what the phone's header says it holds: told in `81`, so that a first message lost
    // is missed.
    static uint32_t startOf(const BatteryLog &log, uint16_t id, uint32_t next);
    // From there; `room`: the longest notification the link takes.
    void begin(BatteryLog &log, uint32_t from, size_t room, uint32_t now);
    void stop() { state_ = State::Idle; }
    // The next message, 0 when none is to go now. sent(): it went; not called, the same comes again.
    size_t message(uint8_t out[BYTES_MAX], uint32_t now);
    void sent(uint32_t now);
    void receipt(const uint8_t *m, size_t n, uint32_t now);
    State state() const { return state_; }
    uint32_t from() const { return from_; }
    uint32_t confirmed() const { return confirmed_; }
    uint32_t end() const { return end_; }

  private:
    BatteryLog *log_ = nullptr;
    State state_ = State::Idle;
    uint16_t id_ = 0;
    uint32_t from_ = 0, confirmed_ = 0, at_ = 0, end_ = 0, heard_ = 0;
    uint8_t out_ = 0, stuck_ = 0, per_ = LINES, going_ = 0;
    bool lastSent_ = false;
};

// A log loaded over the serial port: "L<lines> <crc32 hex>\n", then each line as 16 hex digits and "\n". Nothing is
// given on until every one is in and right.
class LogLoader
{
  public:
    static constexpr uint32_t LINES_MAX = 4000, QUIET_MS = 10000;
    enum class Step : uint8_t { More, Ready, Whole, Refused }; // Ready: the first line taken, room to be given
    void begin() { *this = LogLoader(); }
    void touch(uint32_t now) { heard_ = now; }
    Step feed(char c, uint32_t now);
    void room(uint8_t *p) { buf_ = p; } // lines() * LINE_BYTES
    bool quiet(uint32_t now) const { return now - heard_ >= QUIET_MS; }
    uint32_t lines() const { return want_; }
    const char *why() const { return why_; }

  private:
    Step refuse(const char *why) { why_ = why; return Step::Refused; }
    Step check();
    uint8_t *buf_ = nullptr;
    uint32_t want_ = 0, got_ = 0, crc_ = 0, heard_ = 0;
    char text_[24] = {};
    uint8_t n_ = 0;
    bool headed_ = false;
    const char *why_ = "";
};

} // namespace x1
