// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "pagecodec.h"
#include "codec.h"
#include <string.h>

namespace x1 {

static constexpr size_t WHOLE_BYTES = FULL_LEN - 1; // encodeFull's bytes before its CRC
static constexpr uint16_t MOVING = 100;             // 0.01 knot: faster, the position is predicted from its last two
static constexpr uint32_t TOP = 1u << 24;
static constexpr int64_t TOO_BIG = (int64_t)1 << (Chain::SIZES - 1); // a change this large goes as a whole fix

void Chain::reset()
{
    for (uint16_t &x : p) x = 2048;
    memset(still, 1, sizeof still);
    hasLast = hasPrev = false;
}

namespace {
int32_t courseChange(uint16_t from, uint16_t to) { return (((int32_t)to - from + 1800) % 3600 + 3600) % 3600 - 1800; }

// Where the position is expected, from the chain: its last change again while moving, no change standing.
void expected(const Chain &c, int64_t &lat, int64_t &lon)
{
    lat = c.last.lat, lon = c.last.lon;
    if (c.hasPrev && c.last.speed > MOVING) lat += (int64_t)c.last.lat - c.prev.lat, lon += (int64_t)c.last.lon - c.prev.lon;
}

// The changes from the chain's last fix to `b`, field by field, in the order of PAGE_FIELDS.
void changes(const Chain &c, const Fix &b, int64_t r[PAGE_FIELDS])
{
    const Fix &a = c.last;
    int64_t lat, lon;
    expected(c, lat, lon);
    r[0] = (int64_t)b.lat - lat;
    r[1] = (int64_t)b.lon - lon;
    r[2] = (int64_t)b.alt - a.alt;
    r[3] = (int64_t)b.speed - a.speed;
    r[4] = courseChange(a.course, b.course);
    r[5] = (int64_t)b.hdop - a.hdop;
    r[6] = (int64_t)b.sats - a.sats;
    r[7] = (int64_t)b.err - a.err;
    r[8] = (int64_t)b.pres - a.pres;
}

void apply(const Chain &c, const int64_t r[PAGE_FIELDS], Fix &f)
{
    const Fix &a = c.last;
    int64_t lat, lon;
    expected(c, lat, lon);
    f = a;
    f.sod = a.sod + 1;
    f.lat = (int32_t)(lat + r[0]);
    f.lon = (int32_t)(lon + r[1]);
    f.alt = (int32_t)(a.alt + r[2]);
    f.speed = (uint16_t)(a.speed + r[3]);
    f.course = (uint16_t)((((int64_t)a.course + r[4]) % 3600 + 3600) % 3600);
    f.hdop = (uint16_t)(a.hdop + r[5]);
    f.sats = (uint8_t)(a.sats + r[6]);
    f.err = (uint16_t)(a.err + r[7]);
    f.pres = (uint32_t)((int64_t)a.pres + r[8]);
}

// Whether `b` may follow `a` as changes: the next second, and nothing that a change cannot carry.
bool follows(const Fix &a, const Fix &b)
{
    return b.day == a.day && b.sod == a.sod + 1 && b.quality == a.quality &&
           (a.err == ERR_UNKNOWN) == (b.err == ERR_UNKNOWN) && (a.pres == 0) == (b.pres == 0) && a.course < 3600 &&
           b.course < 3600;
}

void adapt(uint16_t &p, int b)
{
    if (b) p = (uint16_t)(p - (p >> 4));
    else p = (uint16_t)(p + ((4096 - p) >> 4));
    if (p < 32) p = 32;
    if (p > 4064) p = 4064;
}

constexpr size_t fieldBase(size_t field) { return 1 + field * Chain::PER_FIELD; }
constexpr size_t classAt(size_t field, int i) { return fieldBase(field) + 3 + (size_t)i; }
constexpr size_t topAt(size_t field, int cls, int which) { return fieldBase(field) + 3 + Chain::SIZES + (size_t)cls * 3 + (size_t)which; }
} // namespace

// ---------------------------------------------------------------- writing

void PageWriter::out(Enc &e, uint8_t b)
{
    if (e.first) return (void)(e.first = false);
    if (e.pos < len_ - 2) buf_[e.pos] = b;
    else e.over = true;
    e.pos++;
    if (e.pos > top_) top_ = e.pos;
}

void PageWriter::shiftOut(Enc &e)
{
    if ((uint32_t)e.low < 0xFF000000u || (e.low >> 32) != 0) {
        const uint8_t carry = (uint8_t)(e.low >> 32);
        uint8_t t = e.cache;
        do {
            out(e, (uint8_t)(t + carry));
            t = 0xFF;
        } while (--e.pending);
        e.cache = (uint8_t)(e.low >> 24);
    }
    e.pending++;
    e.low = (e.low & 0x00FFFFFF) << 8;
}

void PageWriter::codeBit(Enc &e, uint16_t index, int b)
{
    uint16_t &p = chain_.p[index];
    undo_[undoN_].index = index, undo_[undoN_].old = p, undoN_++;
    const uint32_t bound = (e.range >> 12) * p;
    if (b) e.low += bound, e.range -= bound;
    else e.range = bound;
    adapt(p, b);
    while (e.range < TOP) e.range <<= 8, shiftOut(e);
}

void PageWriter::plainBits(Enc &e, uint64_t v, int n)
{
    for (int i = n - 1; i >= 0; i--) {
        e.range >>= 1;
        if ((v >> i) & 1) e.low += e.range;
        while (e.range < TOP) e.range <<= 8, shiftOut(e);
    }
}

void PageWriter::value(Enc &e, size_t field, int64_t r)
{
    codeBit(e, (uint16_t)(fieldBase(field) + chain_.still[field]), r != 0);
    chain_.still[field] = r == 0;
    if (!r) return;
    codeBit(e, (uint16_t)(fieldBase(field) + 2), r < 0);
    const uint64_t m = r < 0 ? (uint64_t)-r : (uint64_t)r;
    int cls = 0;
    while (cls < Chain::SIZES - 1 && (m >> (cls + 1))) cls++;
    for (int i = 0; i < cls; i++) codeBit(e, (uint16_t)classAt(field, i), 1);
    if (cls < Chain::SIZES - 1) codeBit(e, (uint16_t)classAt(field, cls), 0);
    if (cls < 1) return;
    const int top = (int)((m >> (cls - 1)) & 1);
    codeBit(e, (uint16_t)topAt(field, cls, 0), top);
    if (cls < 2) return;
    codeBit(e, (uint16_t)topAt(field, cls, 1 + top), (int)((m >> (cls - 2)) & 1));
    if (cls > 2) plainBits(e, m & (((uint64_t)1 << (cls - 2)) - 1), cls - 2);
}

size_t PageWriter::finish(Enc e)
{
    for (int i = 0; i < 5; i++) shiftOut(e);
    return e.over ? SIZE_MAX : e.pos;
}

void PageWriter::begin(uint8_t *buf, size_t len, bool fresh)
{
    buf_ = buf, len_ = len, top_ = 1;
    memset(buf_, 0, len_);
    enc_ = Enc();
    if (fresh || !chain_.hasLast) chain_.reset(); // nothing to go on from: afresh all the same (never so in a sector)
}

bool PageWriter::add(const Fix &f)
{
    // The fix as a whole one would bring it back, so that changes and whole fixes never disagree (widths, caps).
    uint8_t t[FULL_LEN];
    Fix g;
    encodeFull(f, t);
    g.day = f.day;
    decodeFull(t, g);
    const uint8_t c = count();
    if (!buf_ || c >= PAGE_MAX_FIXES) return false;
    bool whole = !chain_.hasLast || !follows(chain_.last, g);
    int64_t r[PAGE_FIELDS] = {};
    if (!whole) {
        changes(chain_, g, r);
        for (int64_t x : r) whole |= x >= TOO_BIG || x <= -TOO_BIG;
    }
    uint8_t still[PAGE_FIELDS];
    memcpy(still, chain_.still, sizeof still);
    undoN_ = 0;
    Enc e = enc_;
    codeBit(e, 0, whole);
    if (whole)
        for (size_t i = 0; i < WHOLE_BYTES; i++) plainBits(e, t[i], 8);
    else
        for (size_t i = 0; i < PAGE_FIELDS; i++) value(e, i, r[i]);
    if (finish(e) > len_ - 2) { // it does not fit: everything as it was, the page's end written again as it stood
        while (undoN_) undoN_--, chain_.p[undo_[undoN_].index] = undo_[undoN_].old;
        memcpy(chain_.still, still, sizeof still);
        const size_t was = top_ < len_ - 2 ? top_ : len_ - 2;
        size_t end = finish(enc_);
        if (end > len_ - 2) end = len_ - 2; // cannot be: it fitted before
        if (was > end) memset(buf_ + end, 0, was - end);
        top_ = end;
        return false;
    }
    enc_ = e;
    buf_[0] = (uint8_t)(c + 1);
    chain_.hasPrev = !whole;
    if (!whole) chain_.prev = chain_.last;
    chain_.last = g, chain_.hasLast = true;
    return true;
}

// Never FFFF: a page cut off before its CRC was written then never passes.
static uint16_t pageCrc(const uint8_t *buf, size_t len)
{
    const uint16_t c = crc16(buf, len - 2);
    return c == 0xFFFF ? 0x7FFF : c;
}

void PageWriter::sealPage(uint8_t *buf, size_t len)
{
    const uint16_t c = pageCrc(buf, len);
    buf[len - 2] = (uint8_t)c, buf[len - 1] = (uint8_t)(c >> 8);
}

void PageWriter::seal() { sealPage(buf_, len_); }

// ---------------------------------------------------------------- reading

uint8_t PageReader::byte()
{
    const uint8_t b = pos_ < len_ - 2 ? buf_[pos_] : 0;
    pos_++;
    return b;
}

int PageReader::codeBit(uint16_t index)
{
    uint16_t &p = chain_.p[index];
    const uint32_t bound = (range_ >> 12) * p;
    int b;
    if (code_ < bound) range_ = bound, b = 0;
    else code_ -= bound, range_ -= bound, b = 1;
    adapt(p, b);
    while (range_ < TOP) range_ <<= 8, code_ = code_ << 8 | byte();
    return b;
}

uint64_t PageReader::plainBits(int n)
{
    uint64_t v = 0;
    for (int i = 0; i < n; i++) {
        range_ >>= 1;
        const int b = code_ >= range_;
        if (b) code_ -= range_;
        v = v << 1 | (uint64_t)b;
        while (range_ < TOP) range_ <<= 8, code_ = code_ << 8 | byte();
    }
    return v;
}

bool PageReader::value(size_t field, int64_t &r)
{
    const int changed = codeBit((uint16_t)(fieldBase(field) + chain_.still[field]));
    chain_.still[field] = !changed;
    r = 0;
    if (!changed) return true;
    const int neg = codeBit((uint16_t)(fieldBase(field) + 2));
    int cls = 0;
    while (cls < Chain::SIZES - 1 && codeBit((uint16_t)classAt(field, cls))) cls++;
    uint64_t m = (uint64_t)1 << cls;
    if (cls >= 1) {
        const int top = codeBit((uint16_t)topAt(field, cls, 0));
        m |= (uint64_t)top << (cls - 1);
        if (cls >= 2) {
            m |= (uint64_t)codeBit((uint16_t)topAt(field, cls, 1 + top)) << (cls - 2);
            if (cls > 2) m |= plainBits(cls - 2);
        }
    }
    r = neg ? -(int64_t)m : (int64_t)m;
    return true;
}

bool PageReader::whole(const uint8_t *buf, size_t len)
{
    if (len < 8 || buf[0] == 0 || buf[0] > PAGE_MAX_FIXES) return false; // FF: never written
    return pageCrc(buf, len) == (uint16_t)(buf[len - 2] | buf[len - 1] << 8);
}

bool PageReader::begin(const uint8_t *buf, size_t len, bool fresh)
{
    buf_ = buf, len_ = len, pos_ = 1, done_ = 0, count_ = 0, bad_ = false;
    if (fresh) chain_.reset();
    if (!fresh && !chain_.hasLast) return false; // it goes on from a page this reader has not read
    if (!whole(buf, len)) return false;
    count_ = buf[0];
    range_ = 0xFFFFFFFF, code_ = 0;
    for (int i = 0; i < 4; i++) code_ = code_ << 8 | byte();
    return true;
}

bool PageReader::next(Fix &f)
{
    if (done_ >= count_) return false;
    Fix g;
    if (codeBit(0)) {
        uint8_t t[FULL_LEN];
        for (size_t i = 0; i < WHOLE_BYTES; i++) t[i] = (uint8_t)plainBits(8);
        t[FULL_LEN - 1] = crc8(t, FULL_LEN - 1);
        if (!decodeFull(t, g)) return bad_ = true, done_ = count_, chain_.hasLast = false, false;
        chain_.hasPrev = false;
    } else {
        if (!chain_.hasLast) return bad_ = true, done_ = count_, false; // nothing to change from: not a page of this chain
        int64_t r[PAGE_FIELDS];
        for (size_t i = 0; i < PAGE_FIELDS; i++) value(i, r[i]);
        apply(chain_, r, g);
        chain_.prev = chain_.last, chain_.hasPrev = true;
    }
    if (pos_ > len_ + 8) return bad_ = true, done_ = count_, chain_.hasLast = false, false; // read far past its end: not a page
    chain_.last = g, chain_.hasLast = true;
    done_++;
    f = g;
    return true;
}

} // namespace x1
