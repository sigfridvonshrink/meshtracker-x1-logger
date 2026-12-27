// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The track files in the flash: a ring of 4 KB sectors, one file per switch-on and UTC day.
//
// A sector: a 32-byte header, then pages (pagecodec.h; the first one 224 bytes, after the header), each built in RAM
// and written whole: when full, when the file closes, and when the drive is shown. The coder runs on from page to
// page and starts afresh with each sector: damage or a page cut short costs that page and the rest of its sector. Sectors of older versions are not read. When the ring is full the next sector taken is the first one of
// the oldest file; a file without its first sector is no file, so the oldest goes whole, at once, also across a reset.
//
// The header of a file's last sector has the second of the file's last fix, written into it when the file ends; the
// header's CRC leaves those bytes out. A file ended by a reset or a power loss gets them from list().
#pragma once
#include "batterylog.h"
#include "codec.h"
#include "flash.h"
#include "pagecodec.h"

namespace x1 {

constexpr uint32_t TRACK_FIRST_SECTOR = LOG_SECTORS; // before them the battery log
constexpr uint32_t TRACK_SECTORS = FLASH_SECTORS - TRACK_FIRST_SECTOR;
constexpr size_t MAX_FILES = 1000; // shown on the drive, the newest

// The page being built, kept where a reset of the controller leaves it (main.cpp: RAM not cleared at start), so that
// a restart after a hang writes it instead of losing it. Power lost loses it.
struct PageRescue {
    uint32_t magic;
    uint32_t seq; // of the sector it belongs to
    uint16_t sector, pos, len;
    uint8_t buf[PAGE];
    uint16_t crc; // of everything before
};

struct TrackFile {
    uint32_t id;
    uint32_t seq;      // of its first sector
    uint32_t fixes;    // blocks on the drive
    uint32_t startSod; // of its first fix
    uint32_t endSod;   // of its last one that is in the flash
    uint16_t sector;   // its first, in the ring
    uint16_t sectors;
    uint16_t day;
    uint8_t carries;
};

class SectorReader
{
  public:
    bool load(Flash &fl, uint32_t ringSector);
    bool valid() const { return ok_; }
    uint32_t seq() const { return seq_; }
    uint32_t file() const { return file_; }
    uint32_t first() const { return first_; }
    uint32_t startSod() const { return startSod_; }
    uint16_t day() const { return day_; }
    uint8_t carries() const { return carries_; }
    int16_t geoid() const { return geoid_; }
    bool next(Fix &f); // the next readable fix

  private:
    uint8_t buf_[SECTOR];
    bool ok_ = false, inPage_ = false;
    uint8_t carries_ = 0;
    uint32_t pageLen_ = 0;
    PageReader pr_;
    uint32_t seq_ = 0, file_ = 0, first_ = 0, startSod_ = 0, pos_ = 0;
    uint16_t day_ = 0;
    int16_t geoid_ = 0;
    Fix cur_;
};

class TrackLog
{
  public:
    // `rescue`: where the page being built is kept (PageRescue); none, and it is kept in the TrackLog.
    explicit TrackLog(Flash &f, PageRescue *rescue = nullptr) : fl_(f), rescue_(rescue ? rescue : &own_) {}
    void mount(); // reads every sector header; nothing is written
    // After mount(): a page left by a reset of the controller, written where it belongs if that is still blank. True:
    // one was written.
    bool rescue();
    // Appends a fix, into the page in RAM. One repeated or up to 4 s older than the last is ignored (true). False: the
    // flash did not take a page (the fix itself is kept, in the next one).
    bool append(const Fix &f, uint8_t carries, int16_t geoid);
    bool flush(); // the page in RAM to the flash; the next fix opens a new page
    bool close(); // flush(), and the file ends

    // The files as they stand, oldest first. Returns how many. A closed file's last sector is read once: a second call
    // reads the flash only for the file still open and for what is new since. `scratch`: to find the last fix of a file
    // that ended without its second written, which is then written; none, and such a file's `endSod` is its `startSod`.
    size_t list(TrackFile *out, size_t max, SectorReader *scratch = nullptr);
    // Called once before each such file is decoded: many at one plug-in could outlast the watchdog.
    void onDecode(void (*f)()) { decoding_ = f; }
    // Positions: the ring sector and seq holding block `idx` of a file, and the index of its first block.
    bool locate(const TrackFile &f, uint32_t idx, uint32_t &ringSector, uint32_t &seq, uint32_t &first) const;
    Flash &flash() { return fl_; }
    uint32_t openFixes() const { return open_ ? fixes_ : 0; }

  private:
    struct Head {
        uint32_t seq, file, first; // seq 0: nothing valid there
    };
    // What a file's last sector tells list(): 12 bytes for each of the files shown, 12 KB in all.
    struct __attribute__((packed)) Tail {
        uint32_t seq; // of that sector; 0: nothing known
        uint32_t startSod : 17, endSod : 17, carries : 2, fixes : 12, day : 16; // fixes: in that sector, 16 pages of 254 at most
    };
    static_assert(sizeof(Tail) == 12, "Tail is packed");
    static constexpr uint32_t NO_END = UINT32_MAX;
    bool tail(uint32_t ringSector, uint32_t file, Tail &t, SectorReader *scratch); // from tail_, or read; false: unreadable
    uint32_t lastFix(uint32_t ringSector, uint32_t file, SectorReader &r); // decoded: its second; NO_END: none readable
    bool writeEnd(uint32_t ringSector, uint32_t sod); // into the header of a file's last sector
    void end(bool flushed); // the open file ends: its last second written, if its last page was
    // The next sector, its header written. False: the flash did not take it; the ring stands where it was, and the next
    // fix tries the same sector again.
    bool advance(const Fix &f, uint8_t carries, int16_t geoid);
    bool openPage(const Fix &f, int16_t geoid);
    void keep(); // the rescue copy's checksum, after every change to the page

    Flash &fl_;
    PageRescue own_ = {};
    PageRescue *rescue_;
    void (*decoding_)() = nullptr;
    PageWriter pw_;
    bool pageOpen_ = false;
    Head head_[TRACK_SECTORS];
    uint32_t cur_ = TRACK_SECTORS - 1, seq_ = 0, file_ = 0;
    bool open_ = false;
    uint8_t carries_ = 0;
    uint32_t pos_ = 0, fixes_ = 0, startSod_ = 0, endSod_ = NO_END; // endSod_: the open file's last fix in the flash
    uint16_t day_ = 0;
    Fix last_;
    Tail tail_[MAX_FILES] = {}; // by the file's id; two files on one place only read their sectors again
};

} // namespace x1
