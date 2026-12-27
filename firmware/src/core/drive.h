// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// The USB drive: a read-only FAT32 volume made up, sector by sector, from the logs. Nothing of it is stored.
#pragma once
#include "batterylog.h"
#include "gpx.h"
#include "nmea.h"
#include "tracklog.h"
#include <string.h>

namespace x1 {

class Drive
{
  public:
    Drive(TrackLog &t, BatteryLog &b, const char *version) : tracks_(t), battery_(b), version_(version) {}
    // Writes the track page in RAM, then fixes the files shown, as they are now. False: the flash did not take that page;
    // the drive shows the rest.
    bool snapshot();
    static uint32_t sectors();
    void read(uint32_t lba, uint8_t *out); // one 512-byte sector
    size_t trackCount() const { return nTracks_; }
    uint32_t clustersUsed() const { return used_; }
    static uint32_t clusters();
    // The Bluetooth pairing PIN, shown as an empty file X1_PIN_<six digits>.txt (spec/firmware.md RUL-pin_file); 0..999999.
    void setPin(uint32_t pin) { pin_ = pin % 1000000, hasPin_ = true; }
    // The Bluetooth address, shown as an empty file X1_MAC_<xx-xx-xx-xx-xx-xx>.txt (RUL-address_file), as the chip holds it from the
    // factory: its DEVICEADDR registers, the two top bits set as Bluetooth asks of a static random address.
    void setAddress(uint32_t low, uint32_t high);
    const char *addressName() const { return mac_; }

  private:
    struct Entry { // a track's NMEA file; its GPX file begins at the cluster after its last
        uint32_t cluster, size;
    };
    uint32_t sizeOf(size_t i) const;
    uint32_t gpxSizeOf(size_t i) const { return gpxHeadLen_ + file_[i].fixes * (uint32_t)GPX_POINT + (uint32_t)strlen(GPX_FOOT); }
    static void nameOf(const TrackFile &f, char out[24]); // "X1_2026-06-01_081500"
    void fat(uint32_t sector, uint8_t *out) const;
    enum class Dir : uint8_t { Root, Nmea, Gpx };
    void dirSector(Dir dir, uint32_t sector, uint8_t *out) const;
    void rootEntry(uint32_t i, uint8_t *e) const;
    void trackEntry(Dir dir, uint32_t i, uint8_t *e) const;
    uint32_t dirAt(Dir dir) const { return dir == Dir::Root ? 2 : 2 + rootClusters_ + (dir == Dir::Gpx ? dirClusters_ : 0); } // its first cluster
    uint32_t newestStamp() const;
    void battery(uint32_t off, char *out, uint32_t n); // X1_battery.csv
    void track(const TrackFile &f, uint32_t off, uint8_t *out, uint32_t n);
    void gpx(const TrackFile &f, uint32_t off, uint8_t *out, uint32_t n);
    const Fix *fixAt(const TrackFile &f, uint32_t idx); // null: one that cannot be read
    const char *block(const TrackFile &f, uint32_t idx, bool gpx);
    size_t fileAt(uint32_t cluster) const; // index into entry_ or SIZE_MAX

    TrackLog &tracks_;
    BatteryLog &battery_;
    const char *version_;
    TrackFile file_[MAX_FILES];
    Entry entry_[MAX_FILES + 1]; // the tracks, then the battery log
    size_t nTracks_ = 0;
    uint32_t rootClusters_ = 1, dirClusters_ = 1, used_ = 0, pin_ = 0, logFrom_ = 0, logLines_ = 0, logUtc_ = 0; // logUtc_: its newest dated line's, 0 none
    bool hasPin_ = false;
    char mac_[29] = "";
    uint32_t rootHead() const { return 4 + (*mac_ ? 4 : 0) + (hasPin_ ? 3 : 0); } // the label, X1_battery.csv, then the address's file and the PIN's
    char head_[80];
    uint32_t headLen_ = 0, blockLen_[4] = {}, gpxHeadLen_ = 0;

    // where the last block came from, so that reading on is one step
    SectorReader rd_;
    uint32_t curFile_ = 0, curIdx_ = 0, curSeq_ = 0;
    bool curOk_ = false, curGot_ = false;
    Fix curFix_;
    // the block made last, a fix's sentences or its GPX point
    uint32_t blockFile_ = 0, blockIdx_ = 0;
    bool blockOk_ = false, blockGpx_ = false;
    char block_[GPX_POINT > MAX_BLOCK ? GPX_POINT : MAX_BLOCK];
};

} // namespace x1
