// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// What the host tests of src/core share: a flash in RAM, a made-up drive, the drive's files read back, and the tests' parts.
#pragma once
#include "../src/core/drive.h"
#include "../src/core/gpx.h"
#include "../src/core/receiver.h"
#include "../src/core/baro.h"
#include "../src/core/signals.h"
#include "../src/core/epo.h"
#include "../src/core/aid.h"
#include "../src/core/flashepo.h"
#include "../src/core/rtc.h"
#include <algorithm>
#include <functional>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
using namespace x1;

inline int fails = 0, checks = 0;
// One byte into the binary parser; how many bytes it gives to the NMEA (0: held as part of an acknowledgement).
inline size_t fd(BinIn &b, uint8_t c) { uint8_t t[BinIn::MAX_TEXT]; return b.feed(c, t); }
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Ram : Flash { // NOR: programming only clears bits; power can be cut after so many written bytes
    std::vector<uint8_t> m = std::vector<uint8_t>(FLASH_SECTORS * SECTOR, 0xFF);
    long budget = -1, readBytes = 0;
    int crossed = 0, erases = 0;
    bool dead = false, noProgram = false; // noProgram: it erases, and takes no byte
    bool read(uint32_t a, void *o, size_t n) override { if (a + n > m.size()) return false; readBytes += (long)n; memcpy(o, &m[a], n); return true; }
    bool program(uint32_t a, const void *i, size_t n) override {
        if (a / PAGE != (a + n - 1) / PAGE) crossed++;
        if (noProgram) return false;
        const uint8_t *p = (const uint8_t *)i;
        for (size_t k = 0; k < n; k++) {
            if (budget == 0) { m[a + k] &= p[k] | 0x0F; budget = -2; return false; } // torn byte
            if (budget == -2 || dead) return false;
            if (budget > 0) budget--;
            m[a + k] &= p[k];
        }
        return !memcmp(&m[a], i, n);
    }
    bool erase(uint32_t a) override { if (budget == -2 || dead) return false; erases++; memset(&m[a], 0xFF, SECTOR); return true; }
};

inline bool same(const Fix &a, const Fix &b) {
    return a.day == b.day && a.sod == b.sod && a.lat == b.lat && a.lon == b.lon && a.alt == b.alt && a.speed == b.speed &&
           a.course == b.course && a.hdop == b.hdop && a.sats == b.sats && a.quality == b.quality && a.err == b.err &&
           a.pres == b.pres;
}

// A made-up drive: wandering heading and speed, satellites coming and going, now and then a jump.
struct Walk {
    Fix f; double v = 0, h = 1, p = 95000; bool err = true, baro = true;
    Walk(uint16_t day, uint32_t sod, int32_t lat, int32_t lon) { f.day = day, f.sod = sod, f.lat = lat, f.lon = lon, f.alt = 1200, f.hdop = 62, f.sats = 24, f.quality = 1, f.err = 9; }
    static int r(int n) { return rand() % (2 * n + 1) - n; }
    const Fix &step() {
        if (++f.sod == 86400) f.sod = 0, f.day++;
        v = fmin(40, fmax(0, v + r(20) / 10.0)), h += r(10) / 60.0;
        f.lat += (int)(v * 54 * cos(h)), f.lon += (int)(v * 84 * sin(h));
        f.alt += r(4), f.speed = (uint16_t)(v * 194.4);
        f.course = (uint16_t)(fmod(h * 572.96 + 360000, 3600));
        if (rand() % 20 == 0) f.sats = (uint8_t)(18 + rand() % 12), f.hdop = (uint16_t)(50 + rand() % 40);
        if (err && rand() % 4 == 0) f.err = (uint16_t)(5 + rand() % 15);
        if (rand() % 3000 == 0) f.alt += 400, f.lat += 30000;
        p += r(10) / 4.0 + (rand() % 2000 == 0 ? 3000 : 0); // breathing noise, a climb now and then
        f.pres = baro ? presUnits(p) : 0;
        return f;
    }
};

inline Ram *ram; inline TrackLog *tl; inline BatteryLog *bl; inline Drive *dr;
inline PageRescue keep; // the RAM a reset of the controller leaves as it was
inline bool rescued;
// A restart of the controller: the page being built survives in `keep`; powerLost() first, and it does not.
inline void boot() { delete dr, delete bl, delete tl; tl = new TrackLog(*ram, &keep), bl = new BatteryLog(*ram), dr = new Drive(*tl, *bl, "test"); tl->mount(), bl->mount(0x1234); rescued = tl->rescue(); }
inline void powerLost() { memset(&keep, 0xA5, sizeof keep); }
inline void fresh() { delete ram; ram = new Ram; powerLost(); boot(); }

inline uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// The drive's files through its own FAT, as a computer reads them.
struct File { std::string name, data; };
inline std::string chain(uint32_t c, uint32_t size) {
    std::string d; uint8_t s[512], t[512];
    uint32_t fatsz, spc, data;
    dr->read(0, s); spc = s[13], fatsz = u32(s + 36), data = 32 + 2 * fatsz;
    while (c >= 2 && c < 0x0FFFFFF8) {
        for (uint32_t i = 0; i < spc; i++) { dr->read(data + (c - 2) * spc + i, s); d.append((char *)s, 512); }
        dr->read(32 + c / 128, t); c = u32(t + c % 128 * 4);
    }
    if (size) d.resize(size);
    return d;
}
inline std::vector<File> files(uint32_t dir = 2) {
    std::vector<File> v; std::string d = chain(dir, 0), ln;
    for (size_t i = 0; i + 32 <= d.size(); i += 32) {
        const uint8_t *e = (const uint8_t *)&d[i];
        if (!e[0]) break;
        if (e[11] == 0x0F) {
            static const int at[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}; std::string p;
            for (int a : at) { if (!e[a] || e[a] == 0xFF) break; p += (char)e[a]; }
            ln = p + ln; continue;
        }
        if (e[11] & 0x08) continue;
        const uint32_t c = e[26] | e[27] << 8 | (e[20] | e[21] << 8) << 16;
        if (e[11] & 0x10) { if (e[0] != '.') { std::string n((const char *)e, 8); while (n.back() == ' ') n.pop_back(); for (auto &ch : n) ch = (char)tolower(ch); v.push_back({n, std::to_string(c)}); } }
        else v.push_back({ln, chain(c, u32(e + 28))});
        ln.clear();
    }
    return v;
}
inline uint32_t folder(const char *name) { for (auto &f : files()) if (f.name == name) return (uint32_t)std::stoul(f.data); return 0; }
inline std::vector<File> nmea() { return files(folder("nmea")); }
inline std::vector<File> gpx() { return files(folder("gpx")); }
// A file's dates in the root directory, as FAT holds them: date << 16 | time. `entry` its 32 bytes, "" when it is not there.
inline std::string entry(const std::string &name) {
    const size_t end = name.size(); const uint32_t dir = name.rfind(".nmea") == end - 5 ? folder("nmea") : name.rfind(".gpx") == end - 4 ? folder("gpx") : 2;
    const std::vector<File> v = files(dir); const std::string d = chain(dir, 0); size_t k = 0;
    for (size_t i = 0; i + 32 <= d.size() && k < v.size(); i += 32) if (d[i + 11] != 0x0F && !(d[i + 11] & 0x08) && d[i] != '.' && v[k++].name == name) return d.substr(i, 32);
    return "";
}
inline uint32_t fatTime(int month, int day, int h, int m, int s) { return (uint32_t)(46 << 9 | month << 5 | day) << 16 | (uint32_t)(h << 11 | m << 5 | s / 2); } // in 2026
inline bool dated(const std::string &e, uint32_t created, uint32_t written) {
    const uint8_t *p = (const uint8_t *)e.data();
    return e.size() == 32 && u32(p + 14) == created && u32(p + 22) == written && (uint32_t)(p[18] | p[19] << 8) == written >> 16;
}
inline std::vector<Fix> parse(const std::string &s) {
    NmeaIn in; std::vector<Fix> o; Fix f;
    for (char c : s) if (in.feed(c, f)) o.push_back(f);
    if (in.flush(f)) o.push_back(f);
    // TST-nmea_checksums_right: Every NMEA file the tests read back from the drive, its header line included, has no sentence with a wrong checksum. Verifies RUL-nmea_checksums.
    CHECK(in.badChecksum == 0);
    return o;
}

// `core <image>`: everything. `core <image> <k> <n>`: every n-th block from the k-th, so that n of them run beside each
// other; the image is made by the last.
inline int block_ = 0, mine_ = 0, parts_ = 1;
inline bool part() { static clock_t was = 0; const clock_t c = clock(); if (c - was > 5 * CLOCKS_PER_SEC && block_ % parts_ == mine_) printf("  block %d took %ld s\n", block_, (long)((c - was) / CLOCKS_PER_SEC)); was = c; srand((unsigned)++block_); return block_ % parts_ == mine_; }

// A charging curve's message (RUL-curve_51_points, RUL-curve_point_fields). The bent one: 100 s a percent to 50 %, 200 to 80 %, 500 to 100 %: 5000, 11000, 21000 s; 3.60 V
// and 10 mV more every 2 % up to 4.00 V at 80 %, flat from there.
struct Curve {
    std::vector<uint16_t> s; std::vector<uint8_t> v;
    Curve() { for (int i = 0; i <= 50; i++) s.push_back((uint16_t)(i <= 25 ? 200 * i : i <= 40 ? 5000 + 400 * (i - 25) : 11000 + 1000 * (i - 40))), v.push_back((uint8_t)(30 + std::min(i, 40))); }
    std::vector<uint8_t> message() const { std::vector<uint8_t> m = {MSG_CURVE, 0}; for (size_t i = 0; i < s.size(); i++) m.push_back((uint8_t)s[i]), m.push_back((uint8_t)(s[i] >> 8)), m.push_back(v[i]);
        const uint16_t c = crc16(m.data(), m.size()); m.push_back((uint8_t)c), m.push_back((uint8_t)(c >> 8)); return m; }
    bool into(ChargeCurve &c) const { const auto m = message(); return c.take(m.data(), m.size()); }
    Curve &unknown(int from, int to) { for (int i = from; i <= to; i++) v[i] = ChargeCurve::UNKNOWN; return *this; }
};
inline bool drainTable(uint16_t drain) { // 1 % every 10 mV: 3700 mV is 40 %
    uint8_t t[ChargeTable::HEAD + 101 + 2] = {MSG_TABLE, 0, (uint8_t)drain, (uint8_t)(drain >> 8), (uint8_t)ChargeTable::FIRST, (uint8_t)(ChargeTable::FIRST >> 8), 101};
    for (uint8_t i = 0; i <= 100; i++) t[ChargeTable::HEAD + i] = i;
    const uint16_t s = crc16(t, sizeof t - 2); t[sizeof t - 2] = (uint8_t)s, t[sizeof t - 1] = (uint8_t)(s >> 8); return chargeTable.take(t, sizeof t); }

// An image for the tools that read real drives: its path, or null.
inline const char *imagePath = nullptr;

void test_codec();
void test_tracklog();
void test_drive();
void test_receiver();
void test_epo();
void test_baro();
void test_clock();
void test_protocol();
void test_battery();
void test_batterylog();
void test_light();
