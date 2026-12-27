// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "batterylog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace x1 {

static constexpr uint32_t MAGIC = 0x4C423158; // "X1BL"
static uint16_t g16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t g32(const uint8_t *p) { return g16(p) | (uint32_t)g16(p + 2) << 16; }
static void p16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, (uint16_t)v), p16(p + 2, (uint16_t)(v >> 16)); }

// ---------------------------------------------------------------- a line

static constexpr int TEMP_ZERO = 400; // -40.0 °C is 0; 1023 none

void writeLine(const LogLine &l, uint8_t out[LINE_BYTES])
{
    uint32_t b = LOG_NO_UTC;
    if (l.kind == LineKind::Reading) {
        const Reading &r = l.r;
        const uint32_t mv = r.mv > 8191 ? 8191 : r.mv;
        uint32_t t = 1023;
        if (r.temp != NO_TEMP) t = r.temp < -TEMP_ZERO ? 0 : r.temp > 1022 - TEMP_ZERO ? 1022 : (uint32_t)(r.temp + TEMP_ZERO);
        b = mv << 17 | t << 7 | (uint32_t)r.logger << 6 | (uint32_t)r.plugged << 5 | (uint32_t)r.charging << 4 | (uint32_t)r.rest << 3 | (uint32_t)r.loaded << 2;
    } else if (l.kind == LineKind::None) {
        b = 0;
    } else if (l.utc >= LOG_EPOCH && l.utc - LOG_EPOCH < LOG_NO_UTC) {
        b = l.utc - LOG_EPOCH;
    }
    const uint64_t v = (uint64_t)l.kind << 52 | (uint64_t)(l.a & LOG_SECONDS_MAX) << 30 | b;
    for (int i = 0; i < 7; i++) out[i] = (uint8_t)(v >> (8 * (6 - i)));
    out[7] = crc8(out, 7);
}

bool readLine(const uint8_t in[LINE_BYTES], LogLine &l)
{
    l = LogLine();
    const uint8_t kind = in[0] >> 4;
    if (kind > (uint8_t)LineKind::Reading || in[7] != crc8(in, 7)) return false;
    uint64_t v = 0;
    for (int i = 0; i < 7; i++) v = v << 8 | in[i];
    const uint32_t b = (uint32_t)v & LOG_NO_UTC;
    l.kind = (LineKind)kind, l.a = (uint32_t)(v >> 30) & LOG_SECONDS_MAX;
    if (l.kind == LineKind::Reading) {
        l.r.mv = (uint16_t)(b >> 17);
        const uint32_t t = b >> 7 & 1023;
        if (t != 1023) l.r.temp = (int16_t)((int)t - TEMP_ZERO);
        l.r.logger = b >> 6 & 1, l.r.plugged = b >> 5 & 1, l.r.charging = b >> 4 & 1, l.r.rest = b >> 3 & 1, l.r.loaded = b >> 2 & 1;
    } else if (l.kind != LineKind::None && b != LOG_NO_UTC) {
        l.utc = LOG_EPOCH + b;
    }
    return true;
}

// ---------------------------------------------------------------- which readings are kept

int Settled::add(int mv)
{
    v_[n_++ % 6] = mv;
    const int k = n_ < 6 ? (int)n_ : 6;
    int sum = 0;
    for (int i = 0; i < k; i++) sum += v_[i];
    return (sum + k / 2) / k;
}

int LinePicker::stepped(const Reading &r) const
{
    const int dv = (int)r.mv - last_.mv;
    return dv >= (dir_ < 0 ? BACK_MV : STEP_MV) ? 1 : -dv >= (dir_ > 0 ? BACK_MV : STEP_MV) ? -1 : 0;
}

bool LinePicker::due(uint32_t seconds, const Reading &r) const
{
    if (!has_ || r.rest || r.logger != last_.logger || r.plugged != last_.plugged || r.charging != last_.charging) return true;
    if (seconds - at_ >= EVERY_S || stepped(r)) return true;
    if (r.temp == NO_TEMP) return false;
    const int dt = (int)r.temp - last_.temp;
    return last_.temp == NO_TEMP || dt >= STEP_TEMP || -dt >= STEP_TEMP;
}

void LinePicker::taken(uint32_t seconds, const Reading &r)
{
    if (!has_ || r.logger != last_.logger || r.plugged != last_.plugged) {
        dir_ = 0; // another state: the voltage jumps, and says nothing of where it is going
    } else if (const int to = stepped(r)) {
        dir_ = to;
    } else if (seconds - at_ < EVERY_S) { // a line for the temperature, say: the steps and the hour go on from the line before
        const uint16_t mv = last_.mv;
        last_ = r, last_.mv = mv;
        return;
    }
    has_ = true, at_ = seconds, last_ = r;
}

// ---------------------------------------------------------------- the journal

// A sector: magic 4, seq 4 (from 1 since the log was last emptied), id 2, the boot's number as it was opened 4, crc8 1,
// blank to 32; then its lines.
void BatteryLog::mount(uint16_t freshId)
{
    id_ = freshId, cur_ = LOG_SECTORS - 1, seq_ = sectors_ = n_ = boot_ = 0;
    owed_ = first_ = true, base_ = seen_ = 0;
    pick_.restart(), frozen_ = false, redate();
    uint32_t seq[LOG_SECTORS], boots[LOG_SECTORS];
    uint16_t ids[LOG_SECTORS];
    for (uint32_t s = 0; s < LOG_SECTORS; s++) {
        uint8_t h[HEAD];
        seq[s] = 0;
        if (fl_.read(s * SECTOR, h, HEAD) && g32(h) == MAGIC && h[14] == crc8(h, 14)) seq[s] = g32(h + 4);
        ids[s] = g16(h + 8), boots[s] = g32(h + 10);
        if (seq[s] > seq_) seq_ = seq[s], cur_ = s;
    }
    if (!seq_) return;
    id_ = ids[cur_];
    while (sectors_ < LOG_SECTORS && seq_ > sectors_) {
        const uint32_t s = sectorOf(seq_ - sectors_);
        if (seq[s] != seq_ - sectors_ || ids[s] != id_) break;
        sectors_++;
    }
    boot_ = boots[sectorOf(seq_ - sectors_ + 1)];
    for (uint32_t k = seq_ - sectors_ + 1; k <= seq_; k++) {
        uint32_t used = 0;
        uint8_t b[PAGE];
        for (uint32_t i = 0; i < PER; i++) {
            const uint32_t at = i % (PAGE / LINE_BYTES);
            if (!at) fl_.read(sectorOf(k) * SECTOR + HEAD + i * LINE_BYTES, b, (PER - i) * LINE_BYTES < PAGE ? (PER - i) * LINE_BYTES : PAGE);
            const uint8_t *p = b + at * LINE_BYTES;
            bool blank = true;
            for (size_t j = 0; j < LINE_BYTES; j++) blank &= p[j] == 0xFF;
            if (blank) continue;
            used = i + 1; // after the last place written, whole or torn
            LogLine l;
            if (!readLine(p, l)) continue;
            if (l.kind == LineKind::Boot) boot_ = l.a;
        }
        n_ = k == seq_ ? used : PER;
    }
}

bool BatteryLog::put(const LogLine &l)
{
    if (!seq_ || n_ >= PER) { // the next sector, its old lines gone
        const uint32_t s = (cur_ + 1) % LOG_SECTORS;
        uint8_t h[HEAD];
        memset(h, 0xFF, HEAD);
        p32(h, MAGIC), p32(h + 4, seq_ + 1), p16(h + 8, id_), p32(h + 10, boot_);
        h[14] = crc8(h, 14);
        if (sectors_ == LOG_SECTORS) sectors_--; // it holds the oldest
        if (!fl_.erase(s * SECTOR) || !fl_.program(s * SECTOR, h, HEAD)) return false;
        cur_ = s, seq_++, sectors_++, n_ = 0;
    }
    uint8_t b[LINE_BYTES];
    writeLine(l, b);
    return fl_.program(cur_ * SECTOR + HEAD + LINE_BYTES * n_++, b, LINE_BYTES);
}

bool BatteryLog::begin(uint32_t &seconds, uint32_t utc)
{
    if (!owed_ && (seconds < seen_ || seconds - base_ > LOG_SECONDS_MAX)) owed_ = true; // 48 days on, or the counter over its end
    seen_ = seconds;
    if (owed_) {
        base_ = first_ && seconds <= LOG_SECONDS_MAX ? 0 : seconds;
        LogLine l;
        l.kind = LineKind::Boot, l.a = ++boot_;
        if (utc) l.utc = utc - (seconds - base_);
        if (!put(l)) return boot_--, false;
        owed_ = first_ = false;
        pick_.restart();
    }
    seconds -= base_;
    return true;
}

bool BatteryLog::keep(uint32_t seconds, const Reading &r, uint32_t utc)
{
    if (!begin(seconds, utc)) return false;
    LogLine l;
    l.kind = LineKind::Reading, l.a = seconds, l.r = r;
    pick_.taken(seconds, r);
    return put(l);
}

bool BatteryLog::sample(uint32_t seconds, const Reading &r, uint32_t utc)
{
    if (!begin(seconds, utc)) return false;
    if (!pick_.due(seconds, r)) return true;
    LogLine l;
    l.kind = LineKind::Reading, l.a = seconds, l.r = r;
    pick_.taken(seconds, r);
    return put(l);
}

bool BatteryLog::anchor(uint32_t seconds, uint32_t utc)
{
    if (!begin(seconds, 0)) return false;
    LogLine l;
    l.kind = LineKind::Anchor, l.a = seconds, l.utc = utc;
    return put(l);
}

bool BatteryLog::raw(uint32_t position, uint8_t out[LINE_BYTES])
{
    if (position < oldest() || position >= next()) return false;
    return fl_.read(sectorOf(position / PER + 1) * SECTOR + HEAD + position % PER * LINE_BYTES, out, LINE_BYTES);
}

OffCable BatteryLog::offCable()
{
    OffCable o;
    uint8_t b[LINE_BYTES];
    LogLine l;
    for (uint32_t p = next(); p-- > oldest();) {
        if (!raw(p, b) || !readLine(b, l) || l.kind != LineKind::Reading) continue;
        if (l.r.loaded) break;
        if (!l.r.plugged) return o.mv = l.r.mv, o;
        o.plugged = true;
    }
    return OffCable();
}

bool BatteryLog::replace(const uint8_t *lines, uint32_t n, uint16_t id)
{
    // The oldest first: cut off half-way, what is left is still a log, the newest part of the old one.
    bool ok = true;
    for (uint32_t i = 1; i <= LOG_SECTORS; i++) ok &= fl_.erase((cur_ + i) % LOG_SECTORS * SECTOR);
    id_ = id, cur_ = LOG_SECTORS - 1, seq_ = sectors_ = n_ = boot_ = 0;
    owed_ = true, first_ = false;
    frozen_ = false, redate();
    for (uint32_t i = 0; i < n; i++) {
        LogLine l;
        if (!readLine(lines + i * LINE_BYTES, l)) return false;
        if (l.kind == LineKind::Boot) boot_ = l.a;
        ok &= put(l);
    }
    return ok;
}

// ---------------------------------------------------------------- the drive's file

const char *BatteryLog::heading() { return "boot,seconds,utc,kind,millivolts,celsius,percent,logger,plugged,charging,rest,loaded\r\n"; }

void BatteryLog::date(uint32_t position)
{
    uint8_t b[LINE_BYTES];
    LogLine l;
    datedZero_ = 0, datedBoot_ = 0;
    uint32_t from = position;
    bool opened = false;
    for (;; from--) {
        if (raw(from, b) && readLine(b, l) && l.kind == LineKind::Boot) {
            datedBoot_ = l.a, datedZero_ = l.utc, opened = true;
            break;
        }
        if (from <= oldest()) break;
    }
    if (!opened) { // its first line has gone: the oldest sector's head still tells its number
        uint8_t h[HEAD];
        if (fl_.read(sectorOf(oldest() / PER + 1) * SECTOR, h, HEAD)) datedBoot_ = g32(h + 10);
    }
    datedFrom_ = from;
    uint32_t to = opened ? from + 1 : from;
    const uint32_t end = frozen_ ? frozenTo_ : next();
    for (; to < end; to++) {
        if (!raw(to, b) || !readLine(b, l)) continue;
        if (l.kind == LineKind::Boot) break;
        if (l.kind == LineKind::Anchor && l.utc) datedZero_ = l.utc - l.a; // the last one: a fix's, if there was one (RUL-log_dated_by_last_anchor)
    }
    datedTo_ = to;
}

void BatteryLog::row(uint32_t position, char out[ROW])
{
    uint8_t b[LINE_BYTES];
    LogLine l;
    char t[ROW + 24], when[24] = "                    ", temp[8] = "     ";
    if (!raw(position, b) || !readLine(b, l) || l.kind == LineKind::None) {
        snprintf(t, sizeof t, "%7s,%7s,%20s,X,%4s,%5s,%3s, , , , , \r\n", "", "", "", "", "", "");
        memcpy(out, t, ROW);
        return;
    }
    if (position < datedFrom_ || position >= datedTo_) date(position);
    const uint32_t s = l.kind == LineKind::Boot ? 0 : l.a;
    if (datedZero_) {
        const uint32_t u = datedZero_ + s - UNIX_2000, sod = u % 86400;
        int y, m, d;
        dateFromDays((uint16_t)(u / 86400), y, m, d);
        snprintf(when, sizeof when, "%04u-%02u-%02uT%02u:%02u:%02uZ", (unsigned)y % 10000, (unsigned)m % 100, (unsigned)d % 100, (unsigned)(sod / 3600),
                 (unsigned)(sod / 60 % 60), (unsigned)(sod % 60));
    }
    const unsigned long boot = datedBoot_ % 10000000, sec = s;
    if (l.kind == LineKind::Reading) {
        const Reading &r = l.r;
        const int a = r.temp < 0 ? -r.temp : r.temp;
        if (r.temp != NO_TEMP) snprintf(temp, sizeof temp, "%c%02d.%d", r.temp < 0 ? '-' : '+', a / 10 % 100, a % 10);
        const uint8_t percent = (frozen_ ? frozenTable_ : chargeTable).percent(r.mv);
        snprintf(t, sizeof t, "%07lu,%07lu,%s,R,%04u,%s,%03u,%d,%d,%d,%d,%d\r\n", boot, sec, when, r.mv, temp, percent, r.logger, r.plugged, r.charging,
                 r.rest, r.loaded);
    } else {
        snprintf(t, sizeof t, "%07lu,%07lu,%s,%c,%4s,%5s,%3s, , , , , \r\n", boot, sec, when, l.kind == LineKind::Boot ? 'B' : 'A', "", "", "");
    }
    memcpy(out, t, ROW);
}

uint32_t BatteryLog::newest()
{
    uint8_t b[LINE_BYTES];
    LogLine l;
    uint32_t last = 0; // the newest line's second in the boot being read
    bool any = false;
    for (uint32_t p = frozen_ ? frozenTo_ : next(); p-- > oldest();) {
        if (!raw(p, b) || !readLine(b, l) || l.kind == LineKind::None) continue;
        const bool opens = l.kind == LineKind::Boot;
        const uint32_t s = opens ? 0 : l.a;
        if (!any) last = s, any = true;
        if (l.utc) return l.utc - s + last; // read backwards, the first anchor met is the boot's last, as in date()
        if (opens) any = false;
    }
    return 0;
}

// ---------------------------------------------------------------- to the phone

uint32_t LogSender::startOf(const BatteryLog &log, uint16_t id, uint32_t next)
{
    return id == log.id() && next >= log.oldest() && next <= log.next() ? next : log.oldest();
}

void LogSender::begin(BatteryLog &log, uint32_t from, size_t room, uint32_t now)
{
    *this = LogSender();
    log_ = &log, id_ = log.id(), end_ = log.next(), heard_ = now;
    confirmed_ = at_ = from_ = from < end_ ? from : end_;
    if (room < OVERHEAD + LINE_BYTES) return (void)(state_ = State::Failed);
    const size_t fit = (room - OVERHEAD) / LINE_BYTES;
    per_ = (uint8_t)(fit < LINES ? fit : LINES);
    state_ = State::Sending;
}

size_t LogSender::message(uint8_t out[BYTES_MAX], uint32_t now)
{
    if (state_ != State::Sending) return 0;
    if (out_ >= BATCH || lastSent_) { // a receipt is due
        if (now - heard_ >= WAIT_MS) state_ = State::Failed;
        return 0;
    }
    going_ = (uint8_t)(end_ - at_ < per_ ? end_ - at_ : per_);
    out[0] = MSG_LOG;
    p16(out + 1, id_), p32(out + 3, at_);
    out[7] = (uint8_t)(going_ | (at_ + going_ == end_ ? LAST : 0));
    for (uint32_t i = 0; i < going_; i++) {
        uint8_t *p = out + 8 + i * LINE_BYTES;
        LogLine l;
        if (!log_->raw(at_ + i, p) || !readLine(p, l)) writeLine(LogLine(), p); // a place that cannot be read is told as one
    }
    const size_t n = 8 + going_ * LINE_BYTES;
    p16(out + n, crc16(out, n));
    return n + 2;
}

void LogSender::sent(uint32_t now)
{
    at_ += going_, out_++, heard_ = now;
    lastSent_ = at_ == end_;
}

void LogSender::receipt(const uint8_t *m, size_t n, uint32_t now)
{
    if (state_ != State::Sending || n != RECEIPT_BYTES || m[0] != MSG_LOG_RECEIPT || g16(m + 7) != crc16(m, 7) || g16(m + 1) != id_) return;
    const uint32_t next = g32(m + 3);
    if (!out_ || next < confirmed_ || next > at_) return;
    heard_ = now;
    if (next == end_ && lastSent_) return (void)(confirmed_ = next, state_ = State::Done);
    if (next > confirmed_) stuck_ = 0;
    else if (++stuck_ >= TRIES) return (void)(state_ = State::Failed);
    confirmed_ = at_ = next, out_ = 0, lastSent_ = false;
}

// ---------------------------------------------------------------- over USB

// So many hex digits and nothing else: strtoul would also take a sign or a blank.
static bool hex(const char *p, int digits, uint32_t &v)
{
    v = 0;
    for (int i = 0; i < digits; i++) {
        const char c = p[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) return false;
        v = v << 4 | (uint32_t)d;
    }
    return true;
}

LogLoader::Step LogLoader::feed(char c, uint32_t now)
{
    heard_ = now;
    if (c == '\r') return Step::More;
    if (c != '\n') {
        if (n_ >= sizeof text_ - 1) return refuse("a line too long");
        text_[n_++] = c;
        return Step::More;
    }
    text_[n_] = 0;
    const uint8_t len = n_;
    n_ = 0;
    if (!headed_) {
        char *e;
        want_ = text_[0] >= '1' && text_[0] <= '9' ? strtoul(text_, &e, 10) : 0;
        if (!want_ || want_ > LINES_MAX || *e != ' ' || strlen(e + 1) != 8 || !hex(e + 1, 8, crc_)) return refuse("not L<lines> <crc32>");
        headed_ = true;
        return Step::Ready;
    }
    if (len != 2 * LINE_BYTES || !buf_) return refuse("a line that is not 16 hex digits");
    for (size_t i = 0; i < LINE_BYTES; i++) {
        uint32_t v;
        if (!hex(text_ + 2 * i, 2, v)) return refuse("a line that is not 16 hex digits");
        buf_[got_ * LINE_BYTES + i] = (uint8_t)v;
    }
    return ++got_ < want_ ? Step::More : check();
}

LogLoader::Step LogLoader::check()
{
    if (crc32(buf_, want_ * LINE_BYTES) != crc_) return refuse("the CRC-32 is wrong");
    uint32_t boot = 0, second = 0;
    for (uint32_t i = 0; i < want_; i++) {
        LogLine l;
        if (!readLine(buf_ + i * LINE_BYTES, l) || l.kind == LineKind::None) return refuse("a line's own CRC is wrong");
        if (l.kind == LineKind::Boot) {
            if (l.a <= boot) return refuse("the boots' numbers do not rise");
            boot = l.a, second = 0;
            continue;
        }
        if (!boot) return refuse("it does not begin with a boot");
        if (l.a < second) return refuse("a boot's seconds go back");
        second = l.a;
        if (l.kind == LineKind::Reading && !l.r.loaded) return refuse("a reading not marked loaded");
    }
    return Step::Whole;
}

} // namespace x1
