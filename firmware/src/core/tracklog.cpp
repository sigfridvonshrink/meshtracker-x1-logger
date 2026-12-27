// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "tracklog.h"
#include <stddef.h>
#include <string.h>

namespace x1 {

static constexpr uint32_t MAGIC = 0x4B543158; // "X1TK"
static constexpr uint8_t VERSION = 5; // 5: the pressure alone beside a fix (pagecodec.h); older sectors are not read
static constexpr uint32_t HEAD = 32;
static constexpr uint32_t RESCUE_MAGIC = 0x52503158; // "X1PR"

static uint32_t addrOf(uint32_t ring) { return (TRACK_FIRST_SECTOR + ring) * SECTOR; }
static void p16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, (uint16_t)v), p16(p + 2, (uint16_t)(v >> 16)); }
static uint16_t g16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t g32(const uint8_t *p) { return g16(p) | (uint32_t)g16(p + 2) << 16; }

static constexpr uint32_t END = 26, END_LEN = 4;

// header: magic 4, seq 4, file 4, first 4, startSod 4, day 2, geoid 2, flags 1, version 1, end 4, crc16 2
// end: the second of the day of the file's last fix 3, their crc8 1; FF until the file ends. The crc16 takes them as FF.
static bool headOk(const uint8_t *h)
{
    uint8_t b[HEAD - 2];
    memcpy(b, h, sizeof b);
    memset(b + END, 0xFF, END_LEN);
    return g32(h) == MAGIC && h[25] == VERSION && g16(h + 30) == crc16(b, sizeof b) && g32(h + 4) != 0;
}

bool SectorReader::load(Flash &fl, uint32_t ring)
{
    ok_ = fl.read(addrOf(ring), buf_, SECTOR) && headOk(buf_);
    inPage_ = false;
    pos_ = HEAD;
    if (!ok_) return false;
    seq_ = g32(buf_ + 4);
    file_ = g32(buf_ + 8);
    first_ = g32(buf_ + 12);
    startSod_ = g32(buf_ + 16);
    day_ = g16(buf_ + 20);
    geoid_ = (int16_t)g16(buf_ + 22);
    carries_ = buf_[24] & 3;
    return true;
}

bool SectorReader::next(Fix &f)
{
    while (ok_) {
        if (!inPage_) {
            if (pos_ >= SECTOR) return false;
            pageLen_ = pos_ == HEAD ? PAGE - HEAD : PAGE;
            inPage_ = pr_.begin(buf_ + pos_, pageLen_, pos_ == HEAD);
            if (!inPage_) { // never written, or damaged: the pages after it go on from it, and are lost with it
                pos_ = SECTOR;
                return false;
            }
        }
        if (pr_.next(cur_)) {
            cur_.day = day_;
            f = cur_;
            return true;
        }
        inPage_ = false;
        if (pr_.broken()) { // a page that did not read to its end: nothing after it can be read
            pos_ = SECTOR;
            return false;
        }
        pos_ += pageLen_;
    }
    return false;
}

void TrackLog::mount()
{
    memset(tail_, 0, sizeof tail_);
    open_ = false;
    cur_ = TRACK_SECTORS - 1;
    seq_ = 0;
    file_ = 0;
    for (uint32_t s = 0; s < TRACK_SECTORS; s++) {
        uint8_t h[HEAD];
        head_[s] = {0, 0, 0};
        if (!fl_.read(addrOf(s), h, HEAD) || !headOk(h)) continue;
        head_[s] = {g32(h + 4), g32(h + 8), g32(h + 12)};
        if (head_[s].seq > seq_) seq_ = head_[s].seq, cur_ = s;
        if (head_[s].file > file_) file_ = head_[s].file;
    }
    // Only a sector that is where its number says counts; anything else is a leftover.
    for (uint32_t k = 0; k < TRACK_SECTORS; k++) {
        Head &h = head_[(cur_ + TRACK_SECTORS - k) % TRACK_SECTORS];
        if (h.seq && h.seq + k != seq_) h.seq = 0;
    }
}

bool TrackLog::advance(const Fix &f, uint8_t carries, int16_t geoid)
{
    const uint32_t s = (cur_ + 1) % TRACK_SECTORS, seq = seq_ + 1;
    head_[s].seq = 0; // the oldest file loses its first sector here, and with it goes whole
    pos_ = SECTOR;
    uint8_t h[HEAD];
    memset(h, 0xFF, HEAD);
    p32(h, MAGIC);
    p32(h + 4, seq);
    p32(h + 8, file_);
    p32(h + 12, fixes_);
    p32(h + 16, startSod_);
    p16(h + 20, f.day);
    p16(h + 22, (uint16_t)geoid);
    h[24] = carries;
    h[25] = VERSION;
    p16(h + 30, crc16(h, 30));
    // Only a sector that took its header moves the ring on: a flash that erases but does not write costs this one sector,
    // however many fixes try it.
    if (!fl_.erase(addrOf(s)) || !fl_.program(addrOf(s), h, HEAD)) return false;
    cur_ = s, seq_ = seq;
    head_[s] = {seq_, file_, fixes_};
    pos_ = HEAD;
    return true;
}

void TrackLog::keep()
{
    rescue_->crc = crc16((const uint8_t *)rescue_, offsetof(PageRescue, crc));
}

bool TrackLog::openPage(const Fix &f, int16_t geoid)
{
    if (pos_ >= SECTOR && !advance(f, carries_, geoid)) return false;
    const uint32_t len = pos_ == HEAD ? PAGE - HEAD : PAGE;
    pw_.begin(rescue_->buf, len, pos_ == HEAD); // a sector's first page starts afresh; the others go on
    rescue_->magic = RESCUE_MAGIC;
    rescue_->seq = head_[cur_].seq;
    rescue_->sector = (uint16_t)cur_, rescue_->pos = (uint16_t)pos_, rescue_->len = (uint16_t)len;
    keep();
    pageOpen_ = true;
    return true;
}

bool TrackLog::flush()
{
    if (!pageOpen_) return true;
    pageOpen_ = false;
    if (!pw_.count()) return (void)(rescue_->magic = 0), true; // nothing in it: the place stays blank, for the next page
    pw_.seal();
    // Still to be rescued until it is in the flash (RUL-restart_keeps_page): the mark goes after the write, and its check
    // is of the page as sealed. A restart in the middle of the write finds the place no longer blank and leaves it.
    rescue_->crc = crc16((const uint8_t *)rescue_, offsetof(PageRescue, crc));
    const bool written = fl_.program(addrOf(cur_) + pos_, rescue_->buf, rescue_->len);
    rescue_->magic = 0;
    if (!written) {
        pos_ = SECTOR; // never write after a torn page: the next fix takes a new sector
        return false;
    }
    pos_ += rescue_->len;
    endSod_ = last_.sod;
    return true;
}

bool TrackLog::writeEnd(uint32_t ring, uint32_t sod)
{
    uint8_t b[END_LEN] = {(uint8_t)sod, (uint8_t)(sod >> 8), (uint8_t)(sod >> 16)}, now[END_LEN];
    b[3] = crc8(b, 3);
    if (!fl_.read(addrOf(ring) + END, now, END_LEN)) return false;
    for (uint32_t i = 0; i < END_LEN; i++)
        if ((now[i] & b[i]) != b[i]) return false; // damaged: programming only clears bits, it cannot come right
    return fl_.program(addrOf(ring) + END, b, END_LEN);
}

void TrackLog::end(bool flushed)
{
    // One that is not taken costs nothing: list() finds the second and writes it.
    if (open_ && flushed && endSod_ != NO_END) writeEnd(cur_, endSod_);
    open_ = false;
}

bool TrackLog::close()
{
    const bool ok = flush();
    end(ok);
    return ok;
}

bool TrackLog::rescue()
{
    PageRescue &r = *rescue_;
    const bool mine = r.magic == RESCUE_MAGIC && r.crc == crc16((const uint8_t *)&r, offsetof(PageRescue, crc)) &&
                      r.sector < TRACK_SECTORS && r.len <= PAGE && r.len > 2 && r.pos + r.len <= SECTOR &&
                      r.buf[0] >= 1 && r.buf[0] <= PAGE_MAX_FIXES && head_[r.sector].seq == r.seq && r.seq;
    r.magic = 0;
    if (!mine) return false;
    uint8_t now[PAGE];
    if (!fl_.read(addrOf(r.sector) + r.pos, now, r.len)) return false;
    for (uint32_t i = 0; i < r.len; i++)
        if (now[i] != 0xFF) return false; // written since, or torn: left as it is
    PageWriter::sealPage(r.buf, r.len);
    memset(tail_, 0, sizeof tail_); // a closed file grows by this page
    return fl_.program(addrOf(r.sector) + r.pos, r.buf, r.len);
}

bool TrackLog::append(const Fix &f, uint8_t carries, int16_t geoid)
{
    if (open_ && f.day == day_ && f.sod <= last_.sod && last_.sod - f.sod < 5) return true;
    // Another day, or a clock that was wrong and has been set right: a new file.
    bool ok = true;
    if (open_ && (f.day != day_ || f.sod <= last_.sod)) ok = close();
    if (!open_) {
        ok = flush() && ok;
        file_++;
        fixes_ = 0;
        day_ = f.day;
        startSod_ = f.sod;
        endSod_ = NO_END;
        carries_ = carries;
        pos_ = SECTOR; // a file opens a sector of its own
        open_ = true;
    }
    if (!pageOpen_ && !openPage(f, geoid)) {
        if (fixes_ == 0) open_ = false;
        return false;
    }
    if (!pw_.add(f)) { // the page is full: to the flash, and the fix opens the next
        ok = flush() && ok;
        if (!openPage(f, geoid) || !pw_.add(f)) {
            if (fixes_ == 0) open_ = false;
            return false;
        }
    }
    keep();
    last_ = f;
    fixes_++;
    return ok;
}

// The fixes are counted, not decoded: a page tells how many it holds, its CRC that it is whole, and it is read only
// after the ones before it (SectorReader::next()), so the first one missing or damaged ends the count.
bool TrackLog::tail(uint32_t ring, uint32_t file, Tail &t, SectorReader *scratch)
{
    Tail &k = tail_[file % MAX_FILES];
    const bool grows = open_ && file == file_; // every other file is closed: its last sector stays as it is
    if (!grows && k.seq == head_[ring].seq) return t = k, true;
    uint8_t b[PAGE];
    if (!fl_.read(addrOf(ring), b, PAGE) || !headOk(b)) return false;
    t.seq = head_[ring].seq, t.startSod = g32(b + 16) & 0x1FFFF, t.carries = b[24] & 3, t.day = g16(b + 20);
    uint32_t end = b[END] | (uint32_t)b[END + 1] << 8 | (uint32_t)b[END + 2] << 16;
    if (crc8(b + END, 3) != b[END + 3] || end >= 86400) end = NO_END;
    uint32_t n = 0;
    for (uint32_t pos = 0; pos < SECTOR; pos += PAGE) {
        if (pos && !fl_.read(addrOf(ring) + pos, b, PAGE)) return false;
        const uint32_t at = pos ? 0 : HEAD;
        if (!PageReader::whole(b + at, PAGE - at)) break;
        n += b[at];
    }
    t.fixes = n & 0xFFF;
    if (grows) end = endSod_;
    else if (end == NO_END && scratch && head_[ring].first + n) { // ended by a reset or a power loss, its second not written
        if (decoding_) decoding_();
        end = lastFix(ring, file, *scratch);
        if (end == NO_END) end = t.startSod;
        writeEnd(ring, end); // so that this is once for each such file
    }
    t.endSod = (end == NO_END ? t.startSod : end) & 0x1FFFF;
    if (!grows && end != NO_END) k = t;
    return true;
}

// In the file's last sector, or in the one before when that has none: opened, and the power lost before its first page.
uint32_t TrackLog::lastFix(uint32_t ring, uint32_t file, SectorReader &r)
{
    const uint32_t seq = head_[ring].seq;
    for (uint32_t back = 0; back < 2; back++) {
        const uint32_t s = (ring + TRACK_SECTORS - back) % TRACK_SECTORS;
        Fix f;
        bool any = false;
        if (head_[s].seq + back != seq || head_[s].file != file || !r.load(fl_, s)) break;
        while (r.next(f)) any = true;
        if (any) return f.sod;
    }
    return NO_END;
}

size_t TrackLog::list(TrackFile *out, size_t max, SectorReader *scratch)
{
    size_t n = 0;
    if (!seq_ || !max) return 0;
    // From the newest sector back, so that the newest files are the ones kept when there are more than `max`.
    uint32_t end = 0; // how far back the current file's last sector is
    bool inFile = false;
    uint32_t id = 0;
    for (uint32_t k = 0; k < TRACK_SECTORS && k < seq_ && n < max; k++) {
        const uint32_t s = (cur_ + TRACK_SECTORS - k) % TRACK_SECTORS;
        const Head &h = head_[s];
        if (!h.seq) continue;
        if (!inFile || h.file != id) inFile = true, id = h.file, end = k;
        if (h.first != 0) continue;
        const uint32_t lastSector = (cur_ + TRACK_SECTORS - end) % TRACK_SECTORS;
        inFile = false;
        Tail t;
        if (!tail(lastSector, id, t, scratch)) continue;
        const uint32_t fixes = head_[lastSector].first + t.fixes;
        if (!fixes) continue;
        out[n++] = {id, h.seq, fixes, t.startSod, t.endSod, (uint16_t)s, (uint16_t)(k - end + 1), (uint16_t)t.day, (uint8_t)t.carries};
    }
    for (size_t i = 0; i < n / 2; i++) { // oldest first
        TrackFile t = out[i];
        out[i] = out[n - 1 - i];
        out[n - 1 - i] = t;
    }
    return n;
}

bool TrackLog::locate(const TrackFile &f, uint32_t idx, uint32_t &ring, uint32_t &seq, uint32_t &first) const
{
    bool found = false;
    for (uint32_t k = 0; k < f.sectors; k++) {
        const uint32_t s = (f.sector + k) % TRACK_SECTORS;
        if (head_[s].seq != f.seq + k || head_[s].file != f.id) continue; // damaged, or taken since
        if (head_[s].first > idx) break;
        ring = s, seq = head_[s].seq, first = head_[s].first, found = true;
    }
    return found;
}

} // namespace x1
