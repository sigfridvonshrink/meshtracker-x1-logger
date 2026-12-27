// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
#include "drive.h"
#include <stdio.h>
#include <string.h>

namespace x1 {

// The sentences a full flash can give at the very most: 254 fixes a page (PAGE_MAX_FIXES), 16 pages a sector, 2032
// sectors, 222 bytes a fix as NMEA and 160 as GPX -- 3.16 GB, and a cluster's slack per file. 200 000 clusters of 16 KB
// are 3.28 GB, so every fix the flash can hold has its place on the drive (RUL-drive_holds_a_full_flash); the FAT is made
// up as it is read, so its size costs no RAM. Should the files still not fit, the oldest are left out (snapshot()).
static constexpr uint32_t BPS = 512, SPC = 32, CLUSTER = BPS * SPC, CLUSTERS = 200000, RESERVED = 32;
static_assert(uint64_t(PAGE_MAX_FIXES) * (SECTOR / PAGE) * TRACK_SECTORS * (222 + 160) + 2000ull * CLUSTER <= uint64_t(CLUSTERS) * CLUSTER, "the drive holds a full flash");
static_assert(uint64_t(CLUSTERS) * CLUSTER < (1ull << 32), "byte counts on the drive fit 32 bits");
static constexpr uint32_t FAT_SECTORS = ((CLUSTERS + 2) * 4 + BPS - 1) / BPS;
static constexpr uint32_t DATA = RESERVED + 2 * FAT_SECTORS, TOTAL = DATA + CLUSTERS * SPC;
static constexpr uint32_t PER_FILE = 3; // two long-name entries and the short one: names of 14 to 26 characters

static void p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); }
static void p32(uint8_t *p, uint32_t v) { p16(p, v), p16(p + 2, v >> 16); }
static uint32_t clustersOf(uint32_t size) { return (size + CLUSTER - 1) / CLUSTER; }

uint32_t Drive::sectors() { return TOTAL; }
uint32_t Drive::clusters() { return CLUSTERS; }

uint32_t Drive::sizeOf(size_t i) const { return headLen_ + file_[i].fixes * blockLen_[file_[i].carries]; }

bool Drive::snapshot()
{
    const bool whole = tracks_.flush(); // the page in RAM, so that the drive shows every fix up to now
    headLen_ = (uint32_t)headerLine(head_, version_);
    for (uint8_t c = 0; c < 4; c++) blockLen_[c] = (uint32_t)fixBlock(nullptr, c, 0, block_);
    char head[GPX_HEAD];
    gpxHeadLen_ = (uint32_t)gpxHead(head, version_, "X1_YYYY-MM-DD_HHMMSS");
    curOk_ = blockOk_ = false; // list() may leave another sector in rd_
    nTracks_ = tracks_.list(file_, MAX_FILES, &rd_);
    logFrom_ = battery_.oldest(), logLines_ = battery_.next() - logFrom_;
    battery_.freeze(chargeTable);
    logUtc_ = battery_.newest();
    for (;;) {
        // cluster 2..: the root directory, the two folders, then every file in one piece, a track's GPX after its NMEA
        rootClusters_ = clustersOf((rootHead() + 2) * 32);
        dirClusters_ = clustersOf((uint32_t)(2 + PER_FILE * nTracks_) * 32);
        uint64_t c = 2 + rootClusters_ + 2 * dirClusters_;
        for (size_t i = 0; i <= nTracks_; i++) {
            const uint32_t size = i < nTracks_ ? sizeOf(i) : (uint32_t)(strlen(BatteryLog::heading()) + logLines_ * BatteryLog::ROW);
            entry_[i] = {(uint32_t)c, size};
            c += clustersOf(size) + (i < nTracks_ ? clustersOf(gpxSizeOf(i)) : 0);
        }
        used_ = (uint32_t)(c - 2);
        if (c - 2 <= CLUSTERS || !nTracks_) break;
        memmove(file_, file_ + 1, (nTracks_ - 1) * sizeof file_[0]); // more than the volume holds: the oldest left out
        nTracks_--;
    }
    return whole;
}

size_t Drive::fileAt(uint32_t cluster) const
{
    size_t lo = 0, hi = nTracks_ + 1;
    while (lo < hi) { // the last file that starts at or before the cluster
        const size_t m = (lo + hi) / 2;
        if (entry_[m].cluster <= cluster) lo = m + 1;
        else hi = m;
    }
    if (!lo || cluster >= entry_[lo - 1].cluster + clustersOf(entry_[lo - 1].size) + (lo - 1 < nTracks_ ? clustersOf(gpxSizeOf(lo - 1)) : 0)) return SIZE_MAX;
    return lo - 1;
}

void Drive::fat(uint32_t sector, uint8_t *out) const
{
    for (uint32_t i = 0; i < BPS / 4; i++) {
        const uint32_t c = sector * (BPS / 4) + i;
        uint32_t v = 0;
        if (c == 0) v = 0x0FFFFFF8;
        else if (c == 1) v = 0x0FFFFFFF;
        else {
            const uint32_t files = dirAt(Dir::Gpx) + dirClusters_;
            uint32_t end = 0; // of the piece this cluster is in
            if (c < files) end = c < dirAt(Dir::Nmea) ? dirAt(Dir::Nmea) : c < dirAt(Dir::Gpx) ? dirAt(Dir::Gpx) : files;
            else {
                const size_t f = fileAt(c);
                if (f != SIZE_MAX) {
                    end = entry_[f].cluster + clustersOf(entry_[f].size);
                    if (c >= end) end += clustersOf(gpxSizeOf(f));
                }
            }
            if (end) v = c + 1 < end ? c + 1 : 0x0FFFFFFF;
        }
        p32(out + i * 4, v);
    }
}

// FAT's date in the high half, its time, in steps of 2 s, in the low one.
static constexpr uint32_t DAY0 = 0x00210000; // 1980-01-01: a file with no date
static uint32_t stamp(uint16_t day, uint32_t sod)
{
    int y, m, d;
    dateFromDays(day, y, m, d);
    return (uint32_t)((y - 1980) << 9 | m << 5 | d) << 16 | sod / 3600 << 11 | sod / 60 % 60 << 5 | sod % 60 / 2;
}

static void shortEntry(uint8_t *e, const char *name11, uint8_t attr, uint8_t lower, uint32_t cluster, uint32_t size, uint32_t created, uint32_t written)
{
    memset(e, 0, 32);
    memcpy(e, name11, 11);
    e[11] = attr;
    e[12] = lower;
    p32(e + 14, created), p16(e + 18, written >> 16); // read last: the day it was written
    p16(e + 20, cluster >> 16);
    p32(e + 22, written);
    p16(e + 26, cluster & 0xFFFF);
    p32(e + 28, size);
}

static void longEntry(uint8_t *e, const char *name, int part, bool last, const char *name11)
{
    static const uint8_t at[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++) sum = (uint8_t)(((sum & 1) << 7) + (sum >> 1) + (uint8_t)name11[i]);
    memset(e, 0, 32);
    e[0] = (uint8_t)(part + 1) | (last ? 0x40 : 0);
    e[11] = 0x0F;
    e[13] = sum;
    const size_t len = strlen(name);
    for (size_t i = 0; i < 13; i++) {
        const size_t k = (size_t)part * 13 + i;
        p16(e + at[i], k < len ? (uint8_t)name[k] : k == len ? 0 : 0xFFFF);
    }
}

void Drive::setAddress(uint32_t low, uint32_t high)
{
    snprintf(mac_, sizeof mac_, "X1_MAC_%02X-%02X-%02X-%02X-%02X-%02X.txt", (unsigned)((high >> 8 & 0xFF) | 0xC0), (unsigned)(high & 0xFF),
             (unsigned)(low >> 24), (unsigned)(low >> 16 & 0xFF), (unsigned)(low >> 8 & 0xFF), (unsigned)(low & 0xFF));
}

// An empty file, its name all there is to it: its entry `k`, of `parts` for the long name (13 characters each) and one more.
static void nameOnly(uint8_t *e, uint32_t k, const char *name, const char *name11, uint32_t parts)
{
    if (k < parts) longEntry(e, name, (int)(parts - 1 - k), k == 0, name11);
    else shortEntry(e, name11, 0x21, 0, 0, 0, DAY0, DAY0);
}

void Drive::nameOf(const TrackFile &f, char out[24])
{
    int y, m, d;
    dateFromDays(f.day, y, m, d);
    const unsigned hh = f.startSod / 3600, mm = f.startSod / 60 % 60, ss = f.startSod % 60;
    snprintf(out, 24, "X1_%04u-%02u-%02u_%02u%02u%02u", (unsigned)y % 10000, (unsigned)m % 100, (unsigned)d % 100, hh % 100, mm, ss);
}

uint32_t Drive::newestStamp() const { return nTracks_ ? stamp(file_[nTracks_ - 1].day, file_[nTracks_ - 1].endSod) : DAY0; }

void Drive::rootEntry(uint32_t i, uint8_t *e) const
{
    memset(e, 0, 32);
    const uint32_t head = rootHead();
    if (i == 0) return shortEntry(e, "X1 LOGGER  ", 0x08, 0, 0, 0, DAY0, DAY0);
    if (i < 3) return longEntry(e, "X1_battery.csv", (int)(2 - i), i == 1, "X1BATT  CSV");
    if (i == 3) {
        const uint32_t u = logUtc_ - UNIX_2000, at = logUtc_ ? stamp((uint16_t)(u / 86400), u % 86400) : DAY0;
        return shortEntry(e, "X1BATT  CSV", 0x21, 0, entry_[nTracks_].cluster, entry_[nTracks_].size, at, at);
    }
    if (*mac_ && i < 8) return nameOnly(e, i - 4, mac_, "X1MAC   TXT", 3);
    if (i < head) {
        char name[24];
        snprintf(name, sizeof name, "X1_PIN_%06lu.txt", (unsigned long)pin_);
        return nameOnly(e, i + 3 - head, name, "X1PIN   TXT", 2);
    }
    if (i == head) return shortEntry(e, "NMEA       ", 0x11, 0, dirAt(Dir::Nmea), 0, newestStamp(), newestStamp());
    if (i == head + 1) return shortEntry(e, "GPX        ", 0x11, 0, dirAt(Dir::Gpx), 0, newestStamp(), newestStamp());
}

// A folder's entries: itself, the one above it, then its tracks.
void Drive::trackEntry(Dir dir, uint32_t i, uint8_t *e) const
{
    memset(e, 0, 32);
    if (i == 0) return shortEntry(e, ".          ", 0x11, 0, dirAt(dir), 0, newestStamp(), newestStamp());
    if (i == 1) return shortEntry(e, "..         ", 0x11, 0, 0, 0, newestStamp(), newestStamp()); // 0: the root
    const size_t n = (i - 2) / PER_FILE;
    const uint32_t part = (i - 2) % PER_FILE;
    if (n >= nTracks_) return;
    const bool gpx = dir == Dir::Gpx;
    char name[32], s11[16];
    const TrackFile &f = file_[n];
    nameOf(f, name);
    strcat(name, gpx ? ".gpx" : ".nmea");
    snprintf(s11, sizeof s11, "X1T%05lu%s", (unsigned long)(f.id % 100000), gpx ? "GPX" : "NME");
    if (part < 2) return longEntry(e, name, (int)(1 - part), part == 0, s11);
    const Entry &x = entry_[n]; // its dates: the first fix's and the last's
    shortEntry(e, s11, 0x21, 0, x.cluster + (gpx ? clustersOf(x.size) : 0), gpx ? gpxSizeOf(n) : x.size, stamp(f.day, f.startSod), stamp(f.day, f.endSod));
}

void Drive::dirSector(Dir dir, uint32_t sector, uint8_t *out) const
{
    for (uint32_t i = 0; i < BPS / 32; i++) {
        const uint32_t k = sector * (BPS / 32) + i;
        if (dir == Dir::Root) rootEntry(k, out + i * 32);
        else trackEntry(dir, k, out + i * 32);
    }
}

const Fix *Drive::fixAt(const TrackFile &f, uint32_t idx)
{
    bool ok = false;
    if (curOk_ && curFile_ == f.id && idx == curIdx_) return curGot_ ? &curFix_ : nullptr;
    uint32_t ring, seq, first;
    if (tracks_.locate(f, idx, ring, seq, first)) {
        uint32_t skip = 0;
        ok = true;
        if (!(curOk_ && curFile_ == f.id && curSeq_ == seq && idx == curIdx_ + 1 && idx != first)) {
            ok = rd_.load(tracks_.flash(), ring) && rd_.seq() == seq;
            skip = idx - first;
        }
        const bool mine = ok; // the reader holds this sector: only then may the next block go on from it
        for (uint32_t i = 0; ok && i <= skip; i++) ok = rd_.next(curFix_);
        curSeq_ = mine ? seq : 0;
    } else {
        curSeq_ = 0;
    }
    curOk_ = true, curGot_ = ok, curFile_ = f.id, curIdx_ = idx;
    return ok ? &curFix_ : nullptr;
}

const char *Drive::block(const TrackFile &f, uint32_t idx, bool gpx)
{
    if (blockOk_ && blockFile_ == f.id && blockIdx_ == idx && blockGpx_ == gpx) return block_;
    if (gpx) {
        Fix last;
        const Fix *before = idx ? fixAt(f, idx - 1) : nullptr; // read on in step, it is the one read last
        if (before) last = *before, before = &last;
        gpxPoint(fixAt(f, idx), before, !idx, block_);
    } else {
        const Fix *fix = fixAt(f, idx);
        fixBlock(fix, f.carries, rd_.geoid(), block_);
    }
    blockOk_ = true, blockFile_ = f.id, blockIdx_ = idx, blockGpx_ = gpx;
    return block_;
}

void Drive::gpx(const TrackFile &f, uint32_t off, uint8_t *out, uint32_t n)
{
    const uint32_t points = f.fixes * (uint32_t)GPX_POINT, foot = (uint32_t)strlen(GPX_FOOT), size = gpxHeadLen_ + points + foot;
    char head[GPX_HEAD];
    if (off < gpxHeadLen_) {
        char name[24];
        nameOf(f, name);
        gpxHead(head, version_, name);
    }
    while (n && off < size) {
        const char *src;
        uint32_t at, have;
        if (off < gpxHeadLen_) src = head, at = off, have = gpxHeadLen_ - off;
        else if (off < gpxHeadLen_ + points) {
            at = (off - gpxHeadLen_) % GPX_POINT;
            src = block(f, (off - gpxHeadLen_) / GPX_POINT, true);
            have = GPX_POINT - at;
        } else src = GPX_FOOT, at = off - gpxHeadLen_ - points, have = foot - at;
        const uint32_t k = have < n ? have : n;
        memcpy(out, src + at, k);
        out += k, off += k, n -= k;
    }
}

void Drive::track(const TrackFile &f, uint32_t off, uint8_t *out, uint32_t n)
{
    const uint32_t w = blockLen_[f.carries], size = headLen_ + f.fixes * w;
    while (n && off < size) {
        const char *src;
        uint32_t at, have;
        if (off < headLen_) src = head_, at = off, have = headLen_ - off;
        else {
            at = (off - headLen_) % w;
            src = block(f, (off - headLen_) / w, false);
            have = w - at;
        }
        const uint32_t k = have < n ? have : n;
        memcpy(out, src + at, k);
        out += k, off += k, n -= k;
    }
}

void Drive::battery(uint32_t off, char *out, uint32_t n)
{
    const uint32_t head = (uint32_t)strlen(BatteryLog::heading()), size = head + logLines_ * BatteryLog::ROW;
    char row[BatteryLog::ROW];
    while (n && off < size) {
        const char *src = BatteryLog::heading();
        uint32_t at = off, have = head - off;
        if (off >= head) {
            at = (off - head) % BatteryLog::ROW, have = BatteryLog::ROW - at, src = row;
            battery_.row(logFrom_ + (off - head) / BatteryLog::ROW, row);
        }
        const uint32_t k = have < n ? have : n;
        memcpy(out, src + at, k);
        out += k, off += k, n -= k;
    }
}

void Drive::read(uint32_t lba, uint8_t *out)
{
    memset(out, 0, BPS);
    if (lba == 0 || lba == 6) { // boot sector and its copy
        static const uint8_t start[] = {0xEB, 0x58, 0x90, 'X', '1', 'L', 'O', 'G', 'G', 'E', 'R'};
        memcpy(out, start, sizeof start);
        p16(out + 11, BPS);
        out[13] = SPC;
        p16(out + 14, RESERVED);
        out[16] = 2;
        out[21] = 0xF8;
        p16(out + 24, 63), p16(out + 26, 255);
        p32(out + 32, TOTAL);
        p32(out + 36, FAT_SECTORS);
        p32(out + 44, 2); // root cluster
        p16(out + 48, 1), p16(out + 50, 6);
        out[64] = 0x80, out[66] = 0x29;
        p32(out + 67, 0x58314C47);
        memcpy(out + 71, "X1 LOGGER  FAT32   ", 19);
        p16(out + 510, 0xAA55);
    } else if (lba == 1 || lba == 7) { // FSInfo
        p32(out, 0x41615252), p32(out + 484, 0x61417272);
        p32(out + 488, CLUSTERS - used_), p32(out + 492, 2 + used_);
        p16(out + 510, 0xAA55);
    } else if (lba >= RESERVED && lba < DATA) {
        fat((lba - RESERVED) % FAT_SECTORS, out);
    } else if (lba >= DATA && lba < TOTAL) {
        const uint32_t c = 2 + (lba - DATA) / SPC, s = (lba - DATA) % SPC;
        if (c < dirAt(Dir::Gpx) + dirClusters_) {
            const Dir dir = c < dirAt(Dir::Nmea) ? Dir::Root : c < dirAt(Dir::Gpx) ? Dir::Nmea : Dir::Gpx;
            return dirSector(dir, (c - dirAt(dir)) * SPC + s, out);
        }
        const size_t f = fileAt(c);
        if (f == SIZE_MAX) return;
        const uint32_t off = (c - entry_[f].cluster) * CLUSTER + s * BPS, own = clustersOf(entry_[f].size) * CLUSTER; // the NMEA's clusters, the GPX after them
        if (f == nTracks_) battery(off, (char *)out, BPS);
        else if (off < own) track(file_[f], off, out, BPS);
        else gpx(file_[f], off - own, out, BPS);
    }
}

} // namespace x1
