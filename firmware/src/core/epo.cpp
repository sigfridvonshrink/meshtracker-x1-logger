// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "epo.h"
#include "fix.h"
#include <string.h>

namespace x1 {

static constexpr uint32_t SLOT_MAGIC = 0x50453158; // "X1EP"
static constexpr size_t HEAD_LEN = 52;             // magic 4, seq 4, 3 x (present 1, firstHour 4, size 4, crc 4), crc16 2, pad 3

static uint32_t g32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void p32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }

uint32_t crc32(const uint8_t *p, size_t n, uint32_t crc)
{
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

bool parseHeader(const uint8_t *p, size_t n, EpoHeader &h)
{
    h = EpoHeader();
    if (n < 14 || p[0] != 0x01) return false;
    h.version = p[1];
    if (h.version != EPO_PROTOCOL) return true; // the caller refuses it
    h.utc = g32(p + 2);
    h.ms = (uint16_t)(p[6] | p[7] << 8);
    if (h.utc < 1577836800u || h.ms > 999) return false; // before 2020, or not a time at all
    h.hasPos = p[8] == 1;
    h.lat10 = (int16_t)(p[9] | p[10] << 8);
    h.lon10 = (int16_t)(p[11] | p[12] << 8);
    const size_t nf = p[13];
    if (nf > EPO_KINDS || n < 14 + 13 * nf) return false;
    if (h.hasPos && (h.lat10 < -900 || h.lat10 > 900 || h.lon10 < -1800 || h.lon10 > 1800)) return false;
    for (size_t i = 0; i < nf; i++) {
        const uint8_t *f = p + 14 + 13 * i;
        if (f[0] >= EPO_KINDS || h.files[f[0]].present) return false;
        EpoFile &e = h.files[f[0]];
        e.present = true, e.firstHour = g32(f + 1), e.size = g32(f + 5), e.crc = g32(f + 9);
        if (!e.size) return false;
    }
    // the morning start: flags, minute, offset, last day, the zone's next change and the offset after it; the leave; the battery log held: its id, the next position
    const uint8_t *m = p + 14 + 13 * nf;
    if (n < 14 + 13 * nf + 20) return false;
    MorningSchedule &s = h.morning;
    s.on = m[0] & 1;
    s.minute = (uint16_t)(m[1] | m[2] << 8);
    s.offset = (int16_t)(m[3] | m[4] << 8);
    s.lastDay = (uint16_t)(m[5] | m[6] << 8);
    if (s.minute > 1439 || s.offset < -18 * 60 || s.offset > 18 * 60) return false;
    s.changeAt = g32(m + 7);
    s.offsetAfter = (int16_t)(m[11] | m[12] << 8);
    if (s.on && (s.offsetAfter < -18 * 60 || s.offsetAfter > 18 * 60)) return false;
    if (!s.on) s = MorningSchedule();
    h.leave = m[13] & (LEAVE_NOISE | LEAVE_NAG_OFF);
    h.logId = (uint16_t)(m[14] | m[15] << 8);
    h.logNext = g32(m + 16);
    return true;
}

void writeChargeTell(const ChargeTell &c, uint8_t *o)
{
    o[0] = c.cause, o[1] = c.before, o[2] = c.flags;
    o[3] = (uint8_t)c.minutes, o[4] = (uint8_t)(c.minutes >> 8);
    o[5] = (uint8_t)c.rate, o[6] = (uint8_t)(c.rate >> 8);
    p32(o + 7, c.cycles);
    o[11] = c.lastEnd;
    o[12] = (uint8_t)c.lastPast80, o[13] = (uint8_t)(c.lastPast80 >> 8);
    o[14] = (uint8_t)c.sinceUnplug, o[15] = (uint8_t)(c.sinceUnplug >> 8);
    o[16] = c.atSwitchOn;
}

void wantAnswer(uint8_t want, uint8_t flags, const uint8_t battery[BATTERY_BYTES], const ChargeTell &c, uint16_t table, uint16_t logId, uint32_t logFrom,
                uint16_t curve, const uint8_t firmware[FIRMWARE_BYTES], uint8_t out[WANT_BYTES])
{
    out[0] = MSG_WANT, out[1] = want, out[2] = flags;
    memcpy(out + 3, battery, BATTERY_BYTES);
    writeChargeTell(c, out + 3 + BATTERY_BYTES);
    uint8_t *e = out + 3 + BATTERY_BYTES + CHARGE_TELL_BYTES;
    e[0] = (uint8_t)table, e[1] = (uint8_t)(table >> 8);
    e[2] = (uint8_t)logId, e[3] = (uint8_t)(logId >> 8);
    p32(e + 4, logFrom);
    e[8] = (uint8_t)curve, e[9] = (uint8_t)(curve >> 8);
    memcpy(e + 10, firmware, FIRMWARE_BYTES);
}

void refusal(const uint8_t firmware[FIRMWARE_BYTES], uint8_t out[REFUSED_BYTES])
{
    out[0] = MSG_REFUSED, out[1] = EPO_PROTOCOL;
    memcpy(out + 2, firmware, FIRMWARE_BYTES);
}

void firmwareVersion(const char *text, uint8_t out[FIRMWARE_BYTES])
{
    uint8_t v[FIRMWARE_BYTES];
    memset(out, 0, FIRMWARE_BYTES);
    for (size_t i = 0; i < FIRMWARE_BYTES; i++) {
        uint32_t n = 0;
        const char *from = text;
        for (; *text >= '0' && *text <= '9' && text - from < 3; text++) n = n * 10 + (uint32_t)(*text - '0');
        if (text == from || n > 255 || *text++ != (i + 1 < FIRMWARE_BYTES ? '.' : 0)) return;
        v[i] = (uint8_t)n;
    }
    memcpy(out, v, FIRMWARE_BYTES);
}

void takenReceipt(uint8_t type, bool taken, uint16_t inUse, uint8_t out[TAKEN_BYTES])
{
    out[0] = type, out[1] = taken ? 0 : 1, out[2] = (uint8_t)inUse, out[3] = (uint8_t)(inUse >> 8);
}

uint32_t EpoSlots::fileAt(size_t kind)
{
    uint32_t a = NVM_PAGE;
    for (size_t k = 0; k < kind; k++) a += EPO_CAP[k];
    return a;
}

void EpoSlots::mount()
{
    active_ = -1, seq_ = 0, erasedPages_ = 0;
    for (auto &f : held_) f = EpoFile();
    for (int s = 0; s < 2; s++) {
        uint8_t h[HEAD_LEN];
        if (!nvm_.read(slotAddr(s), h, HEAD_LEN) || g32(h) != SLOT_MAGIC) continue;
        if ((uint16_t)(h[47] | h[48] << 8) != crc16(h, 47)) continue;
        const uint32_t seq = g32(h + 4);
        if (seq == 0 || seq == 0xFFFFFFFF || (active_ >= 0 && seq <= seq_)) continue;
        active_ = s, seq_ = seq;
        for (size_t k = 0; k < EPO_KINDS; k++) {
            const uint8_t *f = h + 8 + 13 * k;
            held_[k].present = f[0] == 1, held_[k].firstHour = g32(f + 1), held_[k].size = g32(f + 5), held_[k].crc = g32(f + 9);
            if (held_[k].size > EPO_CAP[k]) held_[k].present = false;
        }
    }
}

bool EpoSlots::prepareStep()
{
    if (prepared()) return true;
    const int free = active_ < 0 ? 0 : 1 - active_;
    const uint32_t a = slotAddr(free) + erasedPages_ * NVM_PAGE;
    bool blank = true;
    for (uint32_t o = 0; blank && o < NVM_PAGE; o += 256) {
        uint32_t w[64];
        blank = nvm_.read(a + o, w, sizeof w);
        for (uint32_t i = 0; blank && i < 64; i++) blank = w[i] == 0xFFFFFFFF;
    }
    if (blank || nvm_.erase(a)) erasedPages_++;
    return prepared();
}

bool EpoSlots::forget()
{
    // The slot not in use first: a cut between the two then leaves the one in use, never the other, whose header may
    // name files a failed push has since written over.
    const int used = active_ < 0 ? 0 : active_;
    const bool ok = nvm_.erase(slotAddr(1 - used)) && nvm_.erase(slotAddr(used)) && nvm_.flush();
    mount();
    return ok;
}

bool EpoSlots::read(size_t kind, uint32_t offset, void *out, size_t n) const
{
    if (active_ < 0 || kind >= EPO_KINDS || !held_[kind].present || offset + n > held_[kind].size) return false;
    return nvm_.read(slotAddr(active_) + fileAt(kind) + offset, out, n);
}

uint8_t EpoSlots::wanted(const EpoHeader &h, uint8_t &tooBig) const
{
    uint8_t want = 0;
    tooBig = 0;
    for (size_t k = 0; k < EPO_KINDS; k++) {
        const EpoFile &o = h.files[k], &m = held_[k];
        if (!o.present) continue;
        if (o.size > EPO_CAP[k]) tooBig |= (uint8_t)(1 << k);
        else if (!m.present || o.firstHour > m.firstHour || (o.firstHour == m.firstHour && o.crc != m.crc))
            want |= (uint8_t)(1 << k);
    }
    return want;
}

bool EpoSlots::begin(const EpoHeader &h, uint8_t want)
{
    h_ = h, want_ = want;
    memset(broken_, 0, sizeof broken_), memset(got_, 0, sizeof got_), memset(crc_, 0, sizeof crc_), memset(tailN_, 0, sizeof tailN_);
    if (!want) return true;
    while (!prepareStep()) {
    }
    const int free = active_ < 0 ? 0 : 1 - active_;
    for (size_t k = 0; k < EPO_KINDS; k++) { // what is kept goes over whole, so that a slot always holds a set
        if (want & (1 << k) || !held_[k].present) continue;
        uint8_t b[256];
        for (uint32_t o = 0; o < held_[k].size; o += sizeof b) {
            uint32_t n = held_[k].size - o < sizeof b ? held_[k].size - o : (uint32_t)sizeof b;
            memset(b, 0xFF, sizeof b);
            if (!nvm_.read(slotAddr(active_) + fileAt(k) + o, b, n)) return want_ = 0, false; // nothing is taken then
            n = (n + 3) & ~3u;
            if (!nvm_.write(slotAddr(free) + fileAt(k) + o, b, n)) return want_ = 0, false;
        }
    }
    return true;
}

bool EpoSlots::data(size_t kind, uint32_t offset, const uint8_t *p, size_t n)
{
    if (kind >= EPO_KINDS || !(want_ & (1 << kind)) || broken_[kind]) return false;
    if (offset != got_[kind] || offset + n > h_.files[kind].size) return broken_[kind] = true, false;
    crc_[kind] = crc32(p, n, crc_[kind]);
    const int free = active_ < 0 ? 0 : 1 - active_;
    const uint32_t at = slotAddr(free) + fileAt(kind);
    uint8_t buf[260];
    size_t m = tailN_[kind];
    memcpy(buf, tail_[kind], m);
    uint32_t start = got_[kind] - tailN_[kind]; // where buf begins in the file: a multiple of 4
    while (n) {
        const size_t take = n < sizeof buf - m ? n : sizeof buf - m;
        memcpy(buf + m, p, take);
        m += take, p += take, n -= take;
        const size_t whole = m & ~(size_t)3;
        if (whole && !nvm_.write(at + start, buf, whole)) return broken_[kind] = true, false;
        start += (uint32_t)whole;
        memmove(buf, buf + whole, m - whole);
        m -= whole;
    }
    tailN_[kind] = (uint8_t)m;
    got_[kind] = start + (uint32_t)m;
    memcpy(tail_[kind], buf, m);
    return true;
}

bool EpoSlots::flushTail(size_t kind)
{
    if (!tailN_[kind]) return true;
    uint8_t w[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    memcpy(w, tail_[kind], tailN_[kind]);
    const int free = active_ < 0 ? 0 : 1 - active_;
    const bool ok = nvm_.write(slotAddr(free) + fileAt(kind) + got_[kind] - tailN_[kind], w, 4);
    tailN_[kind] = 0;
    return ok;
}

bool EpoSlots::finish(size_t kind)
{
    if (kind >= EPO_KINDS || broken_[kind]) return false;
    if (!flushTail(kind)) return broken_[kind] = true, false;
    return nvm_.flush();
}

bool EpoSlots::complete(size_t kind, FileResult &result)
{
    if (kind >= EPO_KINDS || !(want_ & (1 << kind))) return false;
    if (broken_[kind]) return result = FileResult::Incomplete, true;
    if (got_[kind] != h_.files[kind].size) return false;
    if (crc_[kind] != h_.files[kind].crc) return result = FileResult::ChecksumWrong, true;
    result = finish(kind) ? FileResult::Taken : FileResult::Incomplete;
    return true;
}

// A file as the flash holds it in a slot: whole and with its CRC-32.
bool EpoSlots::stored(int slot, size_t kind, const EpoFile &f) const
{
    uint8_t b[256];
    uint32_t crc = 0;
    for (uint32_t o = 0; o < f.size; o += sizeof b) {
        const uint32_t n = f.size - o < sizeof b ? f.size - o : (uint32_t)sizeof b;
        if (!nvm_.read(slotAddr(slot) + fileAt(kind) + o, b, n)) return false;
        crc = crc32(b, n, crc);
    }
    return crc == f.crc;
}

void EpoSlots::end(FileResult out[EPO_KINDS], bool &committed)
{
    committed = false;
    bool all = want_ != 0;
    for (size_t k = 0; k < EPO_KINDS; k++) {
        out[k] = FileResult::Taken;
        if (!(want_ & (1 << k))) continue;
        if (!flushTail(k)) broken_[k] = true;
        if (broken_[k] || got_[k] != h_.files[k].size) out[k] = FileResult::Incomplete;
        else if (crc_[k] != h_.files[k].crc) out[k] = FileResult::ChecksumWrong;
        all &= out[k] == FileResult::Taken;
    }
    if (!want_) return;
    const int free = active_ < 0 ? 0 : 1 - active_;
    // Read back before the slot counts: the flash's write cache reports no failure of its own, so every file of the new
    // slot, pushed or copied over, is checked there against its CRC-32.
    if (all && nvm_.flush())
        for (size_t k = 0; k < EPO_KINDS; k++) {
            const EpoFile &f = want_ & (1 << k) ? h_.files[k] : held_[k];
            if (!f.present || stored(free, k, f)) continue;
            all = false;
            if (want_ & (1 << k)) out[k] = FileResult::Incomplete;
        }
    else all = false;
    if (all) {
        uint8_t h[HEAD_LEN];
        memset(h, 0xFF, HEAD_LEN);
        p32(h, SLOT_MAGIC);
        p32(h + 4, seq_ + 1);
        for (size_t k = 0; k < EPO_KINDS; k++) {
            const EpoFile &f = want_ & (1 << k) ? h_.files[k] : held_[k];
            uint8_t *q = h + 8 + 13 * k;
            q[0] = f.present ? 1 : 0;
            p32(q + 1, f.firstHour), p32(q + 5, f.size), p32(q + 9, f.crc);
        }
        const uint16_t c = crc16(h, 47);
        h[47] = (uint8_t)c, h[48] = (uint8_t)(c >> 8);
        committed = nvm_.flush() && nvm_.write(slotAddr(free), h, HEAD_LEN) && nvm_.flush(); // the header last
    }
    want_ = 0;
    mount(); // the new slot is in use if it was taken; either way the free one is to be erased again
}

} // namespace x1
