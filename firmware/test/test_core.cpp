// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: `make -C meshtracker-x1/firmware/test`. No device, no real track: every position is made up.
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

static int fails = 0, checks = 0;
// One byte into the binary parser; how many bytes it gives to the NMEA (0: held as part of an acknowledgement).
static size_t fd(BinIn &b, uint8_t c) { uint8_t t[BinIn::MAX_TEXT]; return b.feed(c, t); }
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

static bool same(const Fix &a, const Fix &b) {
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

static Ram *ram; static TrackLog *tl; static BatteryLog *bl; static Drive *dr;
static PageRescue keep; // the RAM a reset of the controller leaves as it was
static bool rescued;
// A restart of the controller: the page being built survives in `keep`; powerLost() first, and it does not.
static void boot() { delete dr, delete bl, delete tl; tl = new TrackLog(*ram, &keep), bl = new BatteryLog(*ram), dr = new Drive(*tl, *bl, "test"); tl->mount(), bl->mount(0x1234); rescued = tl->rescue(); }
static void powerLost() { memset(&keep, 0xA5, sizeof keep); }
static void fresh() { delete ram; ram = new Ram; powerLost(); boot(); }

static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// The drive's files through its own FAT, as a computer reads them.
struct File { std::string name, data; };
static std::string chain(uint32_t c, uint32_t size) {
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
static std::vector<File> files(uint32_t dir = 2) {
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
static uint32_t folder(const char *name) { for (auto &f : files()) if (f.name == name) return (uint32_t)std::stoul(f.data); return 0; }
static std::vector<File> nmea() { return files(folder("nmea")); }
static std::vector<File> gpx() { return files(folder("gpx")); }
// A file's dates in the root directory, as FAT holds them: date << 16 | time. `entry` its 32 bytes, "" when it is not there.
static std::string entry(const std::string &name) {
    const size_t end = name.size(); const uint32_t dir = name.rfind(".nmea") == end - 5 ? folder("nmea") : name.rfind(".gpx") == end - 4 ? folder("gpx") : 2;
    const std::vector<File> v = files(dir); const std::string d = chain(dir, 0); size_t k = 0;
    for (size_t i = 0; i + 32 <= d.size() && k < v.size(); i += 32) if (d[i + 11] != 0x0F && !(d[i + 11] & 0x08) && d[i] != '.' && v[k++].name == name) return d.substr(i, 32);
    return "";
}
static uint32_t fatTime(int month, int day, int h, int m, int s) { return (uint32_t)(46 << 9 | month << 5 | day) << 16 | (uint32_t)(h << 11 | m << 5 | s / 2); } // in 2026
static bool dated(const std::string &e, uint32_t created, uint32_t written) {
    const uint8_t *p = (const uint8_t *)e.data();
    return e.size() == 32 && u32(p + 14) == created && u32(p + 22) == written && (uint32_t)(p[18] | p[19] << 8) == written >> 16;
}
static std::vector<Fix> parse(const std::string &s) {
    NmeaIn in; std::vector<Fix> o; Fix f;
    for (char c : s) if (in.feed(c, f)) o.push_back(f);
    if (in.flush(f)) o.push_back(f);
    // TST-nmea_checksums_right: Every NMEA file the tests read back from the drive, its header line included, has no sentence with a wrong checksum. Verifies RUL-nmea_checksums.
    CHECK(in.badChecksum == 0);
    return o;
}

// `core <image>`: everything. `core <image> <k> <n>`: every n-th block from the k-th, so that n of them run beside each
// other; the image is made by the last.
static int block_ = 0, mine_ = 0, parts_ = 1;
static bool part() { static clock_t was = 0; const clock_t c = clock(); if (c - was > 5 * CLOCKS_PER_SEC && block_ % parts_ == mine_) printf("  block %d took %ld s\n", block_, (long)((c - was) / CLOCKS_PER_SEC)); was = c; srand((unsigned)++block_); return block_ % parts_ == mine_; }

int main(int argc, char **argv) {
    if (argc > 3) mine_ = atoi(argv[2]), parts_ = atoi(argv[3]);
    if (part()) { // the calendar
        int y, m, d;
        CHECK(daysFromDate(2000, 1, 1) == 0 && daysFromDate(2000, 12, 31) == 365 && daysFromDate(2026, 12, 17) == 9847);
        bool ok = true;
        for (int i = 0; i < 36525; i++) { dateFromDays((uint16_t)i, y, m, d); ok &= daysFromDate(y, m, d) == i; }
        CHECK(ok);
    }
    if (part()) { // the record: extremes, every field, and any damaged bit found
        uint8_t b[FULL_LEN]; Fix f, g;
        for (int i = 0; i < 4; i++) {
            f.day = 9000, f.sod = i ? 86399 : 0, f.lat = i & 1 ? 540000000 : -540000000, f.lon = i & 2 ? 1080000000 : -1080000000;
            f.alt = i & 1 ? 131071 : -99999, f.speed = 65535, f.course = 3599, f.hdop = 1023, f.sats = 63, f.quality = 7, f.err = ERR_UNKNOWN;
            f.pres = i & 1 ? 524287 : 1;
            encodeFull(f, b); g = Fix(); g.day = 9000;
            CHECK(decodeFull(b, g) && same(f, g));
        }
        for (size_t i = 0; i < FULL_LEN * 8; i++) { b[i / 8] ^= 1 << i % 8; g = Fix(); CHECK(!decodeFull(b, g)); b[i / 8] ^= 1 << i % 8; }
    }
    if (part()) { // the pages of a sector, one coder running through them: any fix back as it went in, jumps and extremes too; any damaged bit found
        bool ok = true; int pages = 0; uint8_t page[PAGE];
        Walk w(9000, 10, 100, -100); std::vector<Fix> in;
        for (int i = 0; i < 30000; i++) {
            Fix f = w.step();
            if (rand() % 500 == 0) f.lat = rand() % 1080000001 - 540000000, f.lon = (int32_t)(rand() - 1080000000LL); // a jump
            if (rand() % 900 == 0) f.sod += 1 + rand() % 5; // seconds missing
            if (rand() % 1100 == 0) f.quality = (uint8_t)(1 + rand() % 7), f.err = rand() % 2 ? ERR_UNKNOWN : 7, f.pres = rand() % 2 ? 0 : f.pres;
            if (rand() % 1300 == 0) f.hdop = 2000, f.sats = 99; // beyond their widths: capped as a whole fix is
            in.push_back(f); w.f = f;
        }
        size_t i = 0; PageWriter pw; PageReader pr; int whileBuilding = 0;
        while (i < in.size()) {
            const bool fresh = pages % 16 == 0; // a sector's first page starts afresh; the others go on from the one before
            pw.begin(page, PAGE, fresh); size_t first = i;
            while (i < in.size() && pw.add(in[i])) {
                i++;
                if (pages % 53 == 5) { // the page in RAM is a whole page after every fix, but for its CRC: what a restart writes
                    uint8_t copy[PAGE]; memcpy(copy, page, PAGE); PageWriter::sealPage(copy, PAGE);
                    PageReader r2 = pr; Fix x; ok &= r2.begin(copy, PAGE, fresh) && r2.count() == i - first; size_t n = 0; while (r2.next(x)) n++;
                    x.day = in[i - 1].day; uint8_t tt[FULL_LEN]; Fix c; encodeFull(in[i - 1], tt); c.day = in[i - 1].day; decodeFull(tt, c);
                    ok &= n == i - first && same(x, c) && !r2.broken(); whileBuilding++;
                }
            }
            ok &= i > first; pw.seal(); pages++;
            ok &= pr.begin(page, PAGE, fresh) && pr.count() == i - first; Fix g;
            for (size_t j = first; ok && j < i; j++) {
                ok &= pr.next(g); g.day = in[j].day;
                uint8_t t[FULL_LEN]; Fix c; encodeFull(in[j], t); c.day = in[j].day; decodeFull(t, c); // as capped
                ok &= same(g, c);
            }
            ok &= !pr.next(g) && !pr.broken();
            if (pages % 37 == 0) { PageReader bad; for (size_t b = 0; b < PAGE * 8; b++) { page[b / 8] ^= (uint8_t)(1 << b % 8); ok &= !bad.begin(page, PAGE); page[b / 8] ^= (uint8_t)(1 << b % 8); } }
            if (!ok) { printf("  page %d failed\n", pages); break; }
        }
        // TST-pages_read_back: Every fix of 30000 comes back from its page, and a page with any one bit turned is refused. Verifies RUL-page_crc_16, RUL-missing_second_whole_fix, RUL-coding_lossless.
        CHECK(ok); CHECK(whileBuilding > 300); printf("  pages: %.1f fixes each on a made-up drive\n", (double)in.size() / pages);
        memset(page, 0xFF, PAGE); CHECK(!pr.begin(page, PAGE)); // never written
        pw.begin(page, PAGE); CHECK(pw.add(in[0])); pw.seal(); page[PAGE - 2] = page[PAGE - 1] = 0xFF; CHECK(!pr.begin(page, PAGE)); // cut before its CRC
        { // a page that goes on, given to a reader that has not read the one before: nothing false comes out
            pw.begin(page, PAGE); for (int k = 0; k < 20; k++) pw.add(in[(size_t)k]);
            pw.seal(); pw.begin(page, PAGE, false); for (int k = 20; k < 40; k++) pw.add(in[(size_t)k]);
            // TST-page_alone_not_read: A page that goes on from the one before is refused by a reader that has not read that one, while TST-pages_read_back shows runs of 16 pages, only the first begun afresh, read back whole. Verifies RUL-coder_afresh_each_sector, RUL-page_read_in_order.
            pw.seal(); PageReader lone; CHECK(!lone.begin(page, PAGE, false));
        }
        { // noise with a right CRC: read without harm, whatever comes out
            for (int k = 0; k < 2000; k++) { for (auto &b : page) b = (uint8_t)rand(); page[0] = (uint8_t)(1 + rand() % 254); PageWriter::sealPage(page, PAGE);
                PageReader r3; Fix x; if (r3.begin(page, PAGE, k % 2)) while (r3.next(x)) {} }
        }
    }
    if (part()) { // the orbit files: offered, asked for, kept two slots deep; a push that fails leaves the set as it was
        CHECK(crc32((const uint8_t *)"123456789", 9) == 0xCBF43926u);
        struct NvmRam : Nvm { // the controller's flash: words only, programming clears bits, erase by page
            std::vector<uint8_t> m = std::vector<uint8_t>(0x100000, 0xFF); int erases = 0, misaligned = 0; long budget = -1;
            bool read(uint32_t a, void *o, size_t n) override { if (a + n > m.size()) return false; memcpy(o, &m[a], n); return true; }
            bool write(uint32_t a, const void *i, size_t n) override {
                if (a % 4 || n % 4) { misaligned++; return false; }
                for (size_t k = 0; k < n; k++) { if (budget == 0) return false; if (budget > 0) budget--; m[a + k] &= ((const uint8_t *)i)[k]; }
                return !memcmp(&m[a], i, n);
            }
            bool erase(uint32_t a) override { if (a % NVM_PAGE) return false; erases++; memset(&m[a], 0xFF, NVM_PAGE); return true; }
        };
        const uint32_t base = 0x84000;
        auto file = [](size_t len, int seed) { std::vector<uint8_t> f(len); for (size_t i = 0; i < len; i++) f[i] = (uint8_t)(i * 7 + seed * 13 + (i >> 9)); return f; };
        std::vector<uint8_t> files[3] = {file(48384, 1), file(46440, 2), file(29448, 3)};
        auto header = [&](const uint32_t hours[3], uint8_t which, std::vector<uint8_t> *fs) {
            std::vector<uint8_t> h = {0x01, EPO_PROTOCOL, 0x80, 0x95, 0x44, 0x69, 0xF4, 0x01, 1, 0x1F, 0x02, 0x2A, 0x00, 0}; // 2025-12-19, 500 ms
            for (uint8_t k = 0; k < 3; k++) if (which & (1 << k)) {
                h[13]++; h.push_back(k); uint32_t v[3] = {hours[k], (uint32_t)fs[k].size(), crc32(fs[k].data(), fs[k].size())};
                for (uint32_t x : v) for (int b = 0; b < 4; b++) h.push_back((uint8_t)(x >> 8 * b));
            }
            h.insert(h.end(), {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0}); // no morning start, noise allowed, no battery log held
            return h;
        };
        auto push = [&](EpoSlots &s, const std::vector<uint8_t> &hb, std::vector<uint8_t> *fs, uint8_t &want, FileResult r[3], bool &committed, int damage = -1, int skip = -1, size_t chunk = 240) {
            EpoHeader h; if (!parseHeader(hb.data(), hb.size(), h)) return false; uint8_t big;
            want = s.wanted(h, big); if (!s.begin(h, want)) return false;
            for (uint8_t k = 0; k < 3; k++) if (want & (1 << k)) for (size_t o = 0, i = 0; o < fs[k].size(); o += chunk, i++) {
                const size_t n = std::min(chunk, fs[k].size() - o); std::vector<uint8_t> c(fs[k].begin() + (long)o, fs[k].begin() + (long)(o + n));
                if ((int)(k * 1000 + i) == damage) c[3] ^= 0x40;
                if ((int)(k * 1000 + i) == skip) continue;
                s.data(k, (uint32_t)o, c.data(), c.size());
            }
            s.end(r, committed); return true;
        };
        auto holds = [&](EpoSlots &s, std::vector<uint8_t> *fs) {
            for (size_t k = 0; k < 3; k++) { std::vector<uint8_t> b(fs[k].size()); if (!s.read(k, 0, b.data(), b.size()) || b != fs[k] || s.held(k).crc != crc32(fs[k].data(), fs[k].size())) return false; }
            return true;
        };
        NvmRam nvm; EpoSlots s(nvm, base); s.mount(); CHECK(!s.any());
        uint32_t hours[3] = {100, 100, 100}; uint8_t want; FileResult r[3]; bool committed;
        int steps = 0; while (!s.prepareStep()) steps++; CHECK(steps == (int)(SLOT_SIZE / NVM_PAGE) - 1);
        CHECK(push(s, header(hours, 7, files), files, want, r, committed) && want == 7 && committed && holds(s, files) && nvm.misaligned == 0);
        for (auto x : r) CHECK(x == FileResult::Taken);
        CHECK(push(s, header(hours, 7, files), files, want, r, committed) && want == 0 && !committed); // up to date: nothing goes
        uint32_t older[3] = {100, 94, 100}; CHECK(push(s, header(older, 7, files), files, want, r, committed) && want == 0); // older: not wanted
        std::vector<uint8_t> next[3] = {file(48384, 9), files[1], files[2]}; uint32_t newer[3] = {106, 100, 100};
        // TST-one_file_pushed_others_copied: With one file pushed, the new slot holds it and the two others whole. Verifies RUL-xfer_not_wanted_copied.
        CHECK(push(s, header(newer, 7, next), next, want, r, committed) && want == 1 && committed && holds(s, next)); // one file: the others copied over
        { EpoSlots again(nvm, base); again.mount(); CHECK(holds(again, next)); } // across a restart
        std::vector<uint8_t> third[3] = {file(48384, 11), file(46440, 12), file(29448, 13)}; uint32_t h3[3] = {112, 112, 112};
        // TST-damaged_push_leaves_set: A push with a damaged chunk, its files written to the flash, leaves the set in use whole byte for byte; a check in this block shows the same for a power loss in the middle of a push. Verifies RUL-push_writes_unused_slot, RUL-slot_used_when_whole, CON-old_set_stays, CON-x1_uses_whole_files, CON-x1_keeps_files_it_had, RUL-xfer_into_free_slot, RUL-xfer_set_whole_or_not.
        CHECK(push(s, header(h3, 7, third), third, want, r, committed, 1005) && want == 7 && !committed && r[1] == FileResult::ChecksumWrong && r[0] == FileResult::Taken && holds(s, next));
        CHECK(push(s, header(h3, 7, third), third, want, r, committed, -1, 2007) && !committed && r[2] == FileResult::Incomplete && holds(s, next));
        CHECK(push(s, header(h3, 7, third), third, want, r, committed, -1, -1, 100) && committed && holds(s, third)); // any chunk size
        { // power lost in the middle of a push: the set before stays
            NvmRam n2 = nvm; n2.budget = 30000; EpoSlots p2(n2, base); p2.mount(); std::vector<uint8_t> f4[3] = {file(48384, 21), file(46440, 22), file(29448, 23)}; uint32_t h4[3] = {118, 118, 118};
            push(p2, header(h4, 7, f4), f4, want, r, committed); CHECK(!committed); n2.budget = -1; EpoSlots p3(n2, base); p3.mount(); CHECK(holds(p3, third));
        }
        { // a file finished before the end: its last odd bytes stored then, and finishing twice does no harm
            std::vector<uint8_t> odd[3] = {file(1001, 31), third[1], third[2]}; uint32_t h6[3] = {124, 112, 112}; EpoHeader h; auto hb = header(h6, 7, odd);
            CHECK(parseHeader(hb.data(), hb.size(), h)); uint8_t big; const uint8_t w6 = s.wanted(h, big); CHECK(w6 == 1 && s.begin(h, w6));
            CHECK(s.data(0, 0, odd[0].data(), odd[0].size()) && s.finish(0) && s.finish(0)); s.end(r, committed); CHECK(committed && holds(s, odd));
        }
        std::vector<uint8_t> huge[3] = {file(70000, 1), files[1], files[2]}; uint32_t h5[3] = {130, 130, 130};
        // TST-oversized_file_refused: A GPS + GLONASS file of 70000 bytes is not wanted and is marked too big; telling the phone and the error light are in push.cpp, and Galileo's and BDS's own limits are not asserted. Verifies RUL-orbit_file_too_large.
        { EpoHeader h; auto hb = header(h5, 1, huge); CHECK(parseHeader(hb.data(), hb.size(), h)); uint8_t big; CHECK(s.wanted(h, big) == 0 && big == 1); }
        { EpoHeader h; std::vector<uint8_t> bad = {0x01, 9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}; CHECK(parseHeader(bad.data(), bad.size(), h) && h.version == 9); }
        { EpoHeader h; auto hb = header(hours, 7, files); hb[13] = 4; CHECK(!parseHeader(hb.data(), hb.size(), h)); hb[13] = 3; hb.resize(30); CHECK(!parseHeader(hb.data(), hb.size(), h)); }
        { EpoHeader h; auto hb = header(hours, 0, files); CHECK(parseHeader(hb.data(), hb.size(), h) && h.hasPos && h.lat10 == 0x021F && h.lon10 == 0x2A && h.utc == 0x69449580u && h.ms == 500); }
        { EpoHeader h; auto hb = header(hours, 0, files); hb[5] = 0x40; CHECK(!parseHeader(hb.data(), hb.size(), h)); hb[5] = 0x69; hb[7] = 0x04; CHECK(!parseHeader(hb.data(), hb.size(), h)); } // 2004; 1268 ms
        CHECK(s.any() && s.forget() && !s.any()); { EpoSlots again(nvm, base); again.mount(); CHECK(!again.any()); }
        printf("  orbit slots: %d page erases for 6 pushes\n", nvm.erases);
    }
    if (part()) { // what a push gives the receiver: the time, the position, the orbits valid now; each answered before the next
        { uint32_t pin = 7; CHECK(pinFromRandom(0xFFF00000u | 999999, pin) && pin == 999999 && pinFromRandom(0, pin) && pin == 0);
          CHECK(!pinFromRandom(1000000, pin) && !pinFromRandom(0xFFFFF, pin) && pin == 0); }
        CHECK(gpsHour(1766102400) == (1766102400u + 18 - 315964800u) / 3600);
        struct NvmRam : Nvm {
            std::vector<uint8_t> m = std::vector<uint8_t>(0x100000, 0xFF);
            bool read(uint32_t a, void *o, size_t n) override { memcpy(o, &m[a], n); return true; }
            bool write(uint32_t a, const void *i, size_t n) override { for (size_t k = 0; k < n; k++) m[a + k] &= ((const uint8_t *)i)[k]; return true; }
            bool erase(uint32_t a) override { memset(&m[a], 0xFF, NVM_PAGE); return true; }
        } nvm;
        EpoSlots s(nvm, 0x84000); s.mount();
        const uint32_t now = 1766102400, h0 = gpsHour(now) - gpsHour(now) % 6; // a set every 6 h, as the files have
        auto rec = [](uint32_t hour, uint8_t sv) { std::vector<uint8_t> r(72, 0x11); r[0] = (uint8_t)hour, r[1] = (uint8_t)(hour >> 8), r[2] = (uint8_t)(hour >> 16), r[3] = sv; return r; };
        std::vector<uint8_t> f[3];
        for (int set = -1; set < 3; set++) { for (uint8_t sv = 1; sv <= 32; sv++) { auto r = rec(h0 + 6 * set, sv); f[0].insert(f[0].end(), r.begin(), r.end()); } for (uint8_t sv = 65; sv <= 88; sv++) { auto r = rec(h0 + 6 * set, sv); f[0].insert(f[0].end(), r.begin(), r.end()); } }
        for (int k = 1; k < 3; k++) { f[k] = std::vector<uint8_t>(72, 0x22); for (int set = 0; set < 3; set++) for (uint8_t sv = 1; sv <= (k == 1 ? 36 : 54); sv++) { auto r = rec(h0 + 6 * set, (uint8_t)(sv + (k == 1 ? 100 : 200))); f[k].insert(f[k].end(), r.begin(), r.end()); } }
        EpoHeader h; h.version = EPO_PROTOCOL; h.utc = now; h.ms = 500; h.hasPos = true; h.lat10 = -123; h.lon10 = 45;
        for (int k = 0; k < 3; k++) h.files[k] = {true, h0, (uint32_t)f[k].size(), crc32(f[k].data(), f[k].size())};
        uint8_t big; const uint8_t want = s.wanted(h, big); CHECK(want == 7 && s.begin(h, want));
        for (int k = 0; k < 3; k++) for (size_t o = 0; o < f[k].size(); o += 240) s.data((size_t)k, (uint32_t)o, f[k].data() + o, std::min<size_t>(240, f[k].size() - o));
        FileResult r[3]; bool committed; s.end(r, committed); CHECK(committed);
        HostAid aid; NmeaIn in; aid.start(h, s, 1000); std::vector<std::string> sent; uint32_t t = 1000;
        auto answer = [&](int id, int result) { char b[40], o[60]; snprintf(b, sizeof b, "$PAIR001,%d,%d", id, result); size_t n = nmeaCommand(b, o, sizeof o); Fix x; for (size_t i = 0; i < n; i++) in.feed(o[i], x); };
        CHECK(aid.poll(t, in, false) == nullptr); // not before the receiver is set up
        for (int guard = 0; guard < 2000 && aid.busy(); guard++) {
            t += 20; const char *c = aid.poll(t, in, true);
            if (!c) continue;
            sent.push_back(c); const int id = atoi(c + 5);
            if (sent.size() == 3) continue; // one left unanswered: sent again after 1.5 s
            if (id == 471 && sent.size() == 4) { answer(id, 1); CHECK(aid.poll(t + 10, in, true) == nullptr); } // "working on it": still waiting
            answer(id, id == 600 ? 3 : 0); // the position refused: told by number and result
        }
        CHECK(!aid.busy() && sent.size() > 3);
        // TST-receiver_given_time_and_place_2: The first command to the receiver after a header is its time, and nothing goes before the receiver is set up (that this is done while logging is in main.cpp, loop()). Verifies RUL-header_time_to_receiver.
        CHECK(sent[0] == "$PAIR590,2025,12,19,00,00,00");
        // TST-receiver_given_time_and_place: The second command to the receiver, right after the time, is the header's position. Verifies RUL-header_position_to_receiver.
        CHECK(sent[1] == "$PAIR600,-12.300000,4.500000,0.0,8000.0,8000.0,0,3000.0");
        int gps = 0, glo = 0, gal = 0, bds = 0, iono = 0;
        for (size_t i = 2; i < sent.size(); i++) { if (sent[i].compare(0, 9, "$PAIR471,")) continue;
            const int sys = sent[i][9] - '0'; std::string prn = sent[i].substr(11, sent[i].find(',', 11) - 11);
            if (prn == "FE" || prn == "FF") { iono++; continue; } (sys == 0 ? gps : sys == 1 ? glo : sys == 2 ? gal : bds)++; }
        CHECK(gps == 32 + 1 && glo == 24 && gal == 36 && bds == 54 && iono == 2); // GPS 1 sent twice: the unanswered one
        CHECK(aid.unanswered == 0 && aid.refused == 1 && aid.lastRefusedId == 600 && aid.lastRefusedResult == 3);
        CHECK(sent[2].find(",11111111,11111111") != std::string::npos);

        // Flash EPO: the set held, into the receiver's flash where it is a day newer; each message acknowledged
        // TST-which_systems_are_due: A file is due when the receiver holds no set of its system. Verifies RUL-system_written_when_none, RUL-system_written_when_day_older, CON-orbits_rewritten_once_a_day.
        CHECK(FlashEpo::due(100, 12, 0, 0) && FlashEpo::due(124, 12, 100, 12) && !FlashEpo::due(118, 12, 100, 12) && FlashEpo::due(118, 12, 100, 4)); // the last: a write cut short, the set held since then a newer one
        // TST-complete_sets_need_newer_files: Complete sets are not due with a file of the same hour nor with an earlier one. Verifies CON-orbits_rewritten_when_newer.
        CHECK(FlashEpo::due(100, 12, 100, 7) && !FlashEpo::due(100, 12, 100, 12) && !FlashEpo::due(0, 0, 0, 0) && !FlashEpo::due(94, 12, 100, 12));
        { // the binary acknowledgement, out of the NMEA around it; a broken one is not taken
            BinIn b; uint8_t m[20]; const uint8_t pay[4] = {0xB1, 0x04, 0, 0}; const size_t n = epoMessage(EPO_ACK, pay, 4, m);
            CHECK(n == 13 && m[0] == 0x04 && m[1] == 0x24 && m[2] == 0xE8 && m[3] == 0x03 && m[10] == 0x5A && m[11] == 0xAA && m[12] == 0x44); // Quectel's example
            size_t text = 0; for (const char *x = "$GNGGA,1*00\r\n"; *x; x++) text += fd(b, (uint8_t)*x);
            for (size_t i = 0; i < n; i++) CHECK(fd(b, m[i]) == 0);
            for (const char *x = "$GN\r\n"; *x; x++) text += fd(b, (uint8_t)*x);
            CHECK(text == 13 + 5 && b.acks == 1 && b.ackedId == 0x04B1 && b.bad == 0);
            const uint8_t real[] = {0x04, 0x24, 0xE8, 0x03, 0x05, 0x00, 0xB0, 0x04, 0x00, 0x00, 0x00, 0x5A, 0xAA, 0x44}; // as this receiver sends it
            for (uint8_t x : real) { fd(b, x); }
            CHECK(b.acks == 2 && b.ackedId == 0x04B0 && b.ackLen == 5 && b.ackLast == 0 && b.bad == 0);
            m[8] ^= 1; for (size_t i = 0; i < n; i++) { fd(b, m[i]); }
            CHECK(b.acks == 2 && b.bad == 1);
            { // the receiver's stray 0x04 right before an answer: the answer still taken
                BinIn c; CHECK(fd(c, 0x04) == 0); for (uint8_t x : real) { CHECK(fd(c, x) == 0); }
                CHECK(c.acks == 1 && c.ackedId == 0x04B0 && c.lone == 1);
                CHECK(fd(c, 0x04) == 0 && fd(c, 'x') == 1 && c.lone == 2); // a lone one: the next byte is the NMEA's
            }
            { // a stray 0x04 right before a sentence: 0x24 is '$', so its start is held back -- and given back whole
                BinIn c; NmeaIn in; Fix f; bool got = false; uint8_t tx[BinIn::MAX_TEXT]; char o[160];
                auto say = [&](const char *body, bool stray) { size_t k = nmeaCommand(body, o, sizeof o);
                    if (stray) c.feed(0x04, tx);
                    for (size_t i = 0; i < k; i++) { const size_t j = c.feed((uint8_t)o[i], tx); for (size_t q = 0; q < j; q++) got |= in.feed((char)tx[q], f); } };
                say("$GNGGA,235959.000,4512.345678,S,09023.456789,W,2,31,0.58,-12.34,M,47.3,M,,", true);
                say("$GNRMC,235959.000,A,4512.345678,S,09023.456789,W,12.345,359.96,171226,,,A", true);
                say("$GNGGA,000000.000,,,,,0,03,,,M,,M,,", true);
                // TST-stray_byte_before_sentence: With a stray 0x04 before each of three sentences the fix still comes out, with no checksum wrong. Verifies RUL-stray_byte_costs_no_fix.
                CHECK(got && in.gga == 2 && in.rmc == 1 && in.badChecksum == 0 && c.lone == 3 && f.sod == 86399);
            }
            { // a message that is no acknowledgement, or longer than one, is the NMEA's; one cut off by the receiver's power is forgotten at its start
                BinIn c; const uint8_t other[] = {0x04, 0x24, 0xB0, 0x04}; size_t given = 0; for (uint8_t x : other) { given += fd(c, x); }
                CHECK(given == 3 && c.lone == 1 && fd(c, 'A') == 1);
                BinIn g; const uint8_t big[] = {0x04, 0x24, 0xE8, 0x03, 0x2C, 0x01}; given = 0; for (uint8_t x : big) { given += fd(g, x); }
                CHECK(given == 5 && g.tooLong == 1 && fd(g, 'A') == 1);
                BinIn d; const uint8_t cut[] = {0x04, 0x24, 0xE8, 0x03, 0x05, 0x00, 0xB0}; for (uint8_t x : cut) { fd(d, x); }
                d.reset(); size_t passed = 0; for (int i = 0; i < 20; i++) passed += fd(d, 'A');
                CHECK(passed == 20);
                BinIn e; uint8_t lm[20]; uint8_t pl[8] = {0xB1, 0x04}; const size_t ln = epoMessage(EPO_ACK, pl, 8, lm); // the longest taken: no read past the bytes kept
                for (size_t i = 0; i < ln; i++) { fd(e, lm[i]); }
                CHECK(e.acks == 1 && e.ackedId == 0x04B1 && e.ackLen == 8 && e.ackLast == 0);
                BinIn z; for (int i = 0; i < 300000; i++) { fd(z, (uint8_t)(rand() % 7 ? rand() : rand() % 2 ? 0x04 : 0x24)); } // noise must not crash
            }
            const uint8_t st[1] = {'R'}; CHECK(epoMessage(EPO_START, st, 1, m) == 10 && m[6] == 0x52 && m[7] == 0xE7); // the note's start message, GLONASS
        }
        struct Opt { uint32_t startDelay = 0; // a start acknowledged so late
            int silences = 1; uint32_t silentMs = 0; // the dropAck-th message unanswered, and all in so many ms after it; counted anew from there, so many times
            int cutAt = 50; std::function<void()> push = nullptr; EpoSlots *slots = nullptr; }; // taken away at this message, for a push that does this
        auto run = [&](FlashEpo &fe, const uint16_t rxSets0[4], const uint32_t rxFirst0[4], int dropAck, std::vector<std::string> &texts,
                       std::vector<std::vector<uint8_t>> &bins, bool &interrupt, Opt opt = {}) {
            EpoSlots &from = opt.slots ? *opt.slots : s; const uint32_t startDelay = opt.startDelay; int counted = 0; uint32_t quietTo = 0;
            NmeaIn rin; BinIn bin; uint32_t t2 = 5000; int guard = 0, binCount = 0;
            uint16_t rxSets[4]; uint32_t rxFirst[4]; memcpy(rxSets, rxSets0, sizeof rxSets); memcpy(rxFirst, rxFirst0, sizeof rxFirst);
            uint32_t lo = 0, hi = 0; int recs = 0; // the receiver: a set, once ended, replaces what it held of its system
            std::vector<uint8_t> later; uint32_t laterAt = 0; // a start's acknowledgement held back startDelay ms
            auto line = [&](const char *body) { char o[120]; size_t n = nmeaCommand(body, o, sizeof o); Fix x; for (size_t i = 0; i < n; i++) rin.feed(o[i], x); };
            fe.arm(t2);
            for (; guard < 20000 && fe.busy(); guard++) {
                t2 += 20; FlashEpo::Out o;
                const bool free = t2 > 6000 && !(interrupt && binCount == opt.cutAt); // taken away once, mid-way
                if (interrupt && binCount == opt.cutAt && !free) { interrupt = false; if (opt.push) opt.push(); }
                if (!later.empty() && t2 >= laterAt) { for (uint8_t x : later) fd(bin, x); later.clear(); }
                if (!fe.poll(t2, free, rin, bin, from, o)) continue;
                if (o.text) {
                    const std::string q = o.text; texts.push_back(q); const int id = atoi(q.c_str() + 5); char b2[96];
                    snprintf(b2, sizeof b2, "$PAIR001,%d,1", id); line(b2); fe.poll(t2, true, rin, bin, from, o); // "working on it" first
                    snprintf(b2, sizeof b2, "$PAIR001,%d,0", id); line(b2); fe.poll(t2, true, rin, bin, from, o);
                    if (id == 867) line("$PAIR867,0");
                    if (id == 470) { const int sy = q[9] - '0'; const uint32_t fh = rxFirst[sy];
                        snprintf(b2, sizeof b2, "$PAIR470,%d,%u,%u,%u,%u,%u,0,0,0,0", sy, rxSets[sy], fh / 168, fh % 168 * 3600, fh / 168, fh % 168 * 3600); line(b2); }
                } else {
                    bins.emplace_back(o.bin, o.bin + o.n); binCount++;
                    if (t2 < quietTo) continue;
                    if (++counted == dropAck && opt.silences) { opt.silences--, counted = 0, quietTo = t2 + opt.silentMs; continue; } // never acknowledged
                    if (o.bin[2] == 0xB0) lo = ~0u, hi = 0, recs = 0;
                    if (o.bin[2] == 0xB1 && !((o.bin[6 + 3] == 0x22) && o.bin[6] == 0x22)) { const uint32_t hh = o.bin[6] | o.bin[7] << 8 | o.bin[8] << 16; lo = std::min(lo, hh), hi = std::max(hi, hh), recs++; }
                    if (o.bin[2] == 0xB2) { const int sy = o.bin[6] == 'G' ? 0 : o.bin[6] == 'R' ? 1 : o.bin[6] == 'E' ? 2 : 3;
                        rxSets[sy] = recs ? (uint16_t)((hi - lo) / 6 + 1) : 0; rxFirst[sy] = recs ? lo : 0; }
                    uint8_t a[14]; const uint8_t pay[5] = {o.bin[2], o.bin[3], 0, 0, 0}; const size_t n = epoMessage(EPO_ACK, pay, 5, a); // 5 bytes, as measured
                    if (startDelay && o.bin[2] == 0xB0) { later.assign(a, a + n); laterAt = t2 + startDelay; continue; }
                    for (size_t i = 0; i < n; i++) fd(bin, a[i]);
                }
            }
            return guard;
        };
        { // GPS a day older, GLONASS the same, Galileo none, BDS cut short: GPS, Galileo and BDS go in
            const uint16_t sets4[4] = {12, 4, 0, 2}; const uint32_t first4[4] = {h0 - 6 - 24, h0 - 6, 0, h0};
            FlashEpo fe; std::vector<std::string> texts; std::vector<std::vector<uint8_t>> bins; bool interrupt = false;
            run(fe, sets4, first4, -1, texts, bins, interrupt);
            // TST-orbits_written_where_due: The run over the set held ends as written for GPS, Galileo and BDS, the systems due; TST-every_message_acknowledged counts every record sent. Verifies RUL-set_into_receiver_flash.
            CHECK(fe.result == FlashEpo::Result::Written && fe.written == (1 | 4 | 8));
            // TST-run_commands_in_order: After the flow control the run asks `$PAIR470` for each system from 0 to 3 before any orbit is sent. Verifies RUL-orbit_run_asks_what_is_held, RUL-orbit_no_erase_first, RUL-orbit_run_asks_again.
            CHECK(texts.size() == 1 + 4 + 3 && texts[0] == "$PAIR867,0,0" && texts[1] == "$PAIR470,0" && texts[4] == "$PAIR470,3" && texts[5] == "$PAIR470,0" && texts[7] == "$PAIR470,3");
            const size_t g = 2 + 32 * 4, e = 2 + 1 + 36 * 3, c = 2 + 1 + 54 * 3;
            // TST-every_message_acknowledged: As many acknowledgements are taken as messages sent; a check in the next block shows that no further record follows an unacknowledged one. Verifies RUL-orbit_message_acknowledged.
            CHECK(bins.size() == g + e + c && fe.acked == g + e + c);
            CHECK(bins[0][6] == 'G' && bins[g - 1][6] == 'G' && bins[g][6] == 'E' && bins[g + e][6] == 'C' && bins.back()[2] == 0xB2);
            bool gpsOnly = true; for (size_t i = 1; i + 1 < g; i++) gpsOnly &= bins[i].size() == 81 && bins[i][2] == 0xB1 && bins[i][9] >= 1 && bins[i][9] <= 32;
            CHECK(gpsOnly && bins[g + 1][6] == 0x22 && bins[g + 1][9] == 0x22); // Galileo: its header first
            uint8_t x = 0; for (size_t i = 2; i < 6 + 72; i++) x ^= bins[1][i]; CHECK(bins[1][78] == x && bins[1][79] == 0xAA);
            CHECK(fe.slowest[0] <= 20 && fe.slowest[1] <= 20);
            CHECK(fe.sets[0] == 4 && fe.firstHour[0] == h0 - 6 && fe.sets[3] == 3 && fe.firstHour[3] == h0); // as the receiver reported at the end
        }
        { // nothing a day newer: nothing written; an acknowledgement missing: the set ended and begun again; three times: stopped, told where
            const uint16_t sets4[4] = {4, 4, 3, 3}; const uint32_t first4[4] = {h0 - 6 - 18, h0 - 6, h0, h0};
            FlashEpo fe; std::vector<std::string> texts; std::vector<std::vector<uint8_t>> bins; bool interrupt = false;
            run(fe, sets4, first4, -1, texts, bins, interrupt); CHECK(fe.result == FlashEpo::Result::NothingNewer && bins.empty() && texts.size() == 5);
            const uint16_t none[4] = {}; const uint32_t zero[4] = {};
            FlashEpo f2; texts.clear(); run(f2, none, zero, 7, texts, bins, interrupt);
            CHECK(f2.result == FlashEpo::Result::Written && f2.written == 15 && texts.size() == 2 * (1 + 4) + 4 && !*f2.why);
            CHECK(bins.size() > 8 && bins[7].size() == 10 && bins[8].size() > 6 && bins[7][2] == 0xB2 && bins[7][6] == 'G' && bins[8][2] == 0xB0 && bins[8][6] == 'G'); // the set ended all the same, never left open
            { Opt q; q.silences = 3; FlashEpo g; texts.clear(), bins.clear(); run(g, none, zero, 7, texts, bins, interrupt, q);
              CHECK(g.result == FlashEpo::Result::NoAnswer && g.acked == 19 && !strcmp(g.why, "G, after 18") && g.written == 0 && texts.size() == 3 * (1 + 4));
              CHECK(bins.back().size() == 10 && bins.back()[2] == 0xB2 && bins.back()[6] == 'G'); }
            for (int drop : {1, 7}) { // silent for 5 s, a start or a record first: its end unanswered too
                Opt q; q.silentMs = drop == 1 ? 20000 : 5000; FlashEpo g; texts.clear(), bins.clear(); run(g, none, zero, drop, texts, bins, interrupt, q); CHECK(g.result == FlashEpo::Result::Written && g.written == 15);
                q.silences = 3; FlashEpo g3; texts.clear(), bins.clear(); run(g3, none, zero, drop, texts, bins, interrupt, q); CHECK(g3.result == FlashEpo::Result::NoAnswer && g3.written == 0 && texts.size() == 3 * (1 + 4)); }
            FlashEpo f3; texts.clear(), bins.clear(); interrupt = true; run(f3, none, zero, -1, texts, bins, interrupt); // a push mid-way: begun again
            CHECK(f3.result == FlashEpo::Result::Written && f3.written == 15 && texts.size() == 2 * (1 + 4) + 4);
            CHECK(bins[50][2] == 0xB2 && bins[50][6] == 'G' && bins[51][2] == 0xB0 && bins[51][6] == 'G'); // the set cut short was ended, then sent whole
            // the sets `from` to `to` around now, 6 h each, as files; a push that stores them
            auto make = [&](int from, int to, uint8_t fill, std::vector<uint8_t> o[3]) { const int sats[3] = {0, 36, 54}; for (int k = 0; k < 3; k++) { o[k].clear(); if (k) o[k].assign(72, 0x22);
                for (int set = from; set <= to; set++) for (int sv = 1; sv <= (k ? sats[k] : 56); sv++) { auto r = rec(h0 + 6 * set, (uint8_t)(k ? sv + 100 * k : sv <= 32 ? sv : sv + 32)); std::fill(r.begin() + 4, r.end(), fill); o[k].insert(o[k].end(), r.begin(), r.end()); } } };
            auto store = [&](EpoSlots &sl, std::vector<uint8_t> o[3], uint32_t first) { EpoHeader q; q.version = EPO_PROTOCOL, q.utc = now; for (int k = 0; k < 3; k++) q.files[k] = {true, first, (uint32_t)o[k].size(), crc32(o[k].data(), o[k].size())};
                uint8_t bg; const uint8_t w = sl.wanted(q, bg); FileResult rr[3]; bool cc = false; if (w != 7 || !sl.begin(q, w)) return false;
                for (int k = 0; k < 3; k++) for (size_t a = 0; a < o[k].size(); a += 240) sl.data((size_t)k, (uint32_t)a, o[k].data() + a, std::min<size_t>(240, o[k].size() - a));
                sl.end(rr, cc); return cc; };
            { // a push stores a set 6 h newer after GPS is in and GLONASS begun: GPS stays as it was sent and is kept; GLONASS, cut short, goes in from the new set
                NvmRam n9 = nvm; EpoSlots s9(n9, 0x84000); s9.mount(); std::vector<uint8_t> a9[3], b9[3]; make(-1, 2, 0x11, a9), make(0, 3, 0x11, b9); CHECK(store(s9, a9, h0 + 1));
                Opt q; q.slots = &s9, q.cutAt = 140, q.push = [&] { CHECK(store(s9, b9, h0 + 6)); }; bool cut = true; FlashEpo g; texts.clear(), bins.clear(); run(g, none, zero, -1, texts, bins, cut, q);
                CHECK(!cut && g.result == FlashEpo::Result::Written && g.written == 15 && g.firstHour[0] == h0 - 6 && g.sets[0] == 4 && g.firstHour[1] == h0 && g.sets[1] == 4 && g.firstHour[2] == h0);
                int starts = 0; for (auto &m9 : bins) starts += m9.size() == 10 && m9[2] == 0xB0 && m9[6] == 'G'; CHECK(starts == 1);
            }
            { // a push stores a newer set while its orbits go out: that set's hour from the first system on, whole
                NvmRam n9 = nvm; EpoSlots s9(n9, 0x84000); s9.mount(); std::vector<uint8_t> a9[3], b9[3]; make(-1, 2, 0x11, a9), make(0, 3, 0x33, b9); CHECK(store(s9, a9, h0 + 1));
                HostAid give; NmeaIn hin; give.start(h, s9, 0); uint32_t t9 = 0; int before = 0, sys[4] = {}, iono9 = 0; bool pushed = false;
                for (int gd = 0; gd < 5000 && give.busy(); gd++) { t9 += 20; const char *c = give.poll(t9, hin, true); if (!c) continue;
                    const std::string q = c; char bb[40], oo[60]; snprintf(bb, sizeof bb, "$PAIR001,%d,0", atoi(c + 5)); const size_t n = nmeaCommand(bb, oo, sizeof oo); Fix x; for (size_t i = 0; i < n; i++) hin.feed(oo[i], x);
                    if (q.compare(0, 9, "$PAIR471,")) continue;
                    if (pushed) { if (q.find(",33333333") != std::string::npos) sys[q[9] - '0']++; else iono9++; } else if (++before == 70) pushed = store(s9, b9, h0 + 6); }
                // TST-newer_set_while_orbits_go_out: A set stored after 70 orbit messages is given whole, from GPS on, with its own records. Verifies RUL-xfer_newer_set_meanwhile.
                CHECK(pushed && sys[0] == 32 && sys[1] == 24 && sys[2] == 36 && sys[3] == 54 && iono9 == 2);
            }
            { // a start acknowledged only after 5 s (the receiver clearing the system's old orbits): waited for
                FlashEpo f6; Opt late; late.startDelay = 5000; std::vector<std::string> tx; std::vector<std::vector<uint8_t>> bx; bool no = false; const uint16_t none[4] = {}; const uint32_t zero[4] = {};
                run(f6, none, zero, -1, tx, bx, no, late); CHECK(f6.result == FlashEpo::Result::Written && f6.written == 15 && f6.slowest[0] >= 5000 && f6.slowest[1] <= 20); }
            { // a push's header while a run is under way does not start it over; a set held without GLONASS: that system never begun
                FlashEpo f7; NmeaIn rin; BinIn b7; FlashEpo::Out o; f7.arm(0); f7.poll(40000, true, rin, b7, s, o); CHECK(o.text && f7.busy());
                f7.arm(41000); CHECK(f7.result == FlashEpo::Result::Running);
                NvmRam nvm2; EpoSlots s3(nvm2, 0x84000); s3.mount();
                std::vector<uint8_t> g; for (int set = -1; set < 3; set++) for (uint8_t sv = 1; sv <= 32; sv++) { auto r = rec(h0 + 6 * set, sv); g.insert(g.end(), r.begin(), r.end()); }
                EpoHeader h3; h3.version = EPO_PROTOCOL; h3.utc = now; h3.files[0] = {true, h0, (uint32_t)g.size(), crc32(g.data(), g.size())};
                uint8_t big3; const uint8_t w3 = s3.wanted(h3, big3); CHECK(w3 == 1 && s3.begin(h3, w3));
                for (size_t o3 = 0; o3 < g.size(); o3 += 240) s3.data(0, (uint32_t)o3, g.data() + o3, std::min<size_t>(240, g.size() - o3));
                FileResult r3[3]; bool c3; s3.end(r3, c3); CHECK(c3);
                FlashEpo f8; NmeaIn rin8; BinIn b8; uint32_t t8 = 0; f8.arm(t8); std::vector<std::vector<uint8_t>> bx;
                auto line = [&](const char *body) { char oo[120]; size_t n = nmeaCommand(body, oo, sizeof oo); Fix x; for (size_t i = 0; i < n; i++) rin8.feed(oo[i], x); };
                uint16_t rs[4] = {}; uint32_t rf[4] = {};
                for (int gd = 0; gd < 20000 && f8.busy(); gd++) { t8 += 20; if (!f8.poll(t8, true, rin8, b8, s3, o)) continue;
                    if (o.text) { const std::string q = o.text; if (q == "$PAIR867,0,0") line("$PAIR867,0"); else { const int sy = q[9] - '0'; char bb[80];
                        snprintf(bb, sizeof bb, "$PAIR470,%d,%u,%u,%u,0,0,0,0,0,0", sy, rs[sy], rf[sy] / 168, rf[sy] % 168 * 3600); line(bb); } }
                    else { bx.emplace_back(o.bin, o.bin + o.n); if (o.bin[2] == 0xB2 && o.bin[6] == 'G') rs[0] = 4, rf[0] = h0 - 6;
                        uint8_t a[14]; const uint8_t pay[5] = {o.bin[2], o.bin[3], 0, 0, 0}; const size_t n = epoMessage(EPO_ACK, pay, 5, a); for (size_t i = 0; i < n; i++) fd(b8, a[i]); } }
                bool anyR = false; for (auto &m8 : bx) anyR |= m8.size() == 10 && m8[6] == 'R';
                // TST-system_without_records_not_begun: With a GPS-only file held, GLONASS is told as skipped and no start or end message for it is ever sent. Verifies RUL-system_without_records.
                CHECK(f8.result == FlashEpo::Result::Written && f8.written == 1 && f8.skipped == 2 && !anyR);
            }
            { // the flash dropping one write without a word: the set, read back, is not taken, and the one before stays
                struct Lossy : Nvm { std::vector<uint8_t> m = std::vector<uint8_t>(0x100000, 0xFF); int writes = 0, dropAt = 0;
                    bool read(uint32_t a, void *o2, size_t k) override { memcpy(o2, &m[a], k); return true; }
                    bool write(uint32_t a, const void *i, size_t k) override { if (++writes == dropAt) return true; for (size_t q = 0; q < k; q++) m[a + q] &= ((const uint8_t *)i)[q]; return true; }
                    bool erase(uint32_t a) override { memset(&m[a], 0xFF, NVM_PAGE); return true; } } lossy;
                auto pushAll = [&](EpoSlots &sl, const EpoHeader &hh, FileResult rr[3], bool &cc) { uint8_t bg; const uint8_t w = sl.wanted(hh, bg); if (!sl.begin(hh, w)) return false;
                    for (int k = 0; k < 3; k++) if (w & 1 << k) for (size_t o4 = 0; o4 < f[k].size(); o4 += 240) sl.data((size_t)k, (uint32_t)o4, f[k].data() + o4, std::min<size_t>(240, f[k].size() - o4));
                    sl.end(rr, cc); return true; };
                EpoSlots s4(lossy, 0x84000); s4.mount(); FileResult r4[3]; bool c4 = false;
                // TST-lost_flash_write_caught: A flash that drops one write without a word has the pushed set refused though every byte arrived right; a check in this block shows the same for a file copied over. Verifies RUL-orbit_files_read_back.
                lossy.dropAt = 40; CHECK(pushAll(s4, h, r4, c4) && !c4 && !s4.any());
                int inc = 0; for (auto x : r4) inc += x == FileResult::Incomplete;
                CHECK(inc == 1 && r4[0] == FileResult::Incomplete);
                lossy.dropAt = 0; CHECK(pushAll(s4, h, r4, c4) && c4 && s4.any()); // the same push again, the flash whole: taken
                // a newer GPS file alone: Galileo and BDS are copied over; a copy dropped is caught as well, and the old set stays
                EpoHeader hn = h; hn.files[0].firstHour += 6; hn.files[1].present = hn.files[2].present = false;
                lossy.writes = 0, lossy.dropAt = 10; CHECK(pushAll(s4, hn, r4, c4) && !c4 && s4.held(0).firstHour == h.files[0].firstHour);
            }
            { // the switch-off mid-set: its end message offered once
                FlashEpo f4; FlashEpo::Out o; CHECK(!f4.closing(o)); }
            { // the set held forgotten mid-way: what was sent is ended, never counted as written
                struct Gone : Nvm { Nvm &n; int reads = 0; Gone(Nvm &m) : n(m) {}
                    bool read(uint32_t a, void *o2, size_t k) override { return ++reads < 400 && n.read(a, o2, k); }
                    bool write(uint32_t a, const void *i, size_t k) override { return n.write(a, i, k); } bool erase(uint32_t a) override { return n.erase(a); } } gone(nvm);
                EpoSlots s2(gone, 0x84000); s2.mount(); CHECK(s2.any());
                FlashEpo f5; NmeaIn rin; BinIn b2; FlashEpo::Out o; uint32_t t5 = 0; f5.arm(t5); std::vector<uint8_t> last;
                auto line = [&](const char *body) { char oo[120]; size_t n = nmeaCommand(body, oo, sizeof oo); Fix x; for (size_t i = 0; i < n; i++) rin.feed(oo[i], x); };
                for (int g = 0; g < 5000 && f5.busy(); g++) { t5 += 20; if (!f5.poll(t5, true, rin, b2, s2, o)) continue;
                    if (o.text) { const std::string q = o.text; if (q == "$PAIR867,0,0") line("$PAIR867,0"); else { char bb[60]; snprintf(bb, sizeof bb, "$PAIR470,%c,0,0,0,0,0,0,0,0,0", q[9]); line(bb); } }
                    else { last.assign(o.bin, o.bin + o.n); uint8_t a[13]; const uint8_t pay[4] = {o.bin[2], o.bin[3], 0, 0}; const size_t n = epoMessage(EPO_ACK, pay, 4, a); for (size_t i = 0; i < n; i++) fd(b2, a[i]); } }
                CHECK(f5.result == FlashEpo::Result::Unreadable && f5.written == 1 && !strncmp(f5.why, "R, record ", 10) && last.size() == 10 && last[2] == 0xB2); // GPS whole, GLONASS ended where the reads failed
            }
        }
    }
    if (part()) { // the X1's clock from the receiver's own (RUL-clock_from_receiver_before_fix, RUL-receiver_1980_not_believed, RUL-given_time_not_taken_back): the first RMC from 2026 on, before any fix, once a start
        NmeaIn in; Fix f; uint16_t day = 0; uint32_t sod = 0; OwnClock c;
        auto hear = [&](const char *body) { char s[120]; nmeaCommand(body, s, sizeof s); bool got = false; for (char *p = s; *p; p++) got |= in.feed(*p, f); return got; };
        const uint16_t D = daysFromDate(2026, 12, 23);
        hear("$GNRMC,042640.000,V,,,,,,,231226,,,N,V"); CHECK(in.clockDay == D && !c.take(in, false, day, sod)); // not before a start
        c.started(in); CHECK(!c.take(in, false, day, sod)); // what an earlier start said is forgotten
        // TST-own_clock_1980_refused: An RMC dated January 1980 gives the clock no time. Verifies RUL-receiver_1980_not_believed.
        hear("$GNRMC,000001.000,V,,,,,,,050180,,,N,V"); CHECK(!c.take(in, false, day, sod)); // its clock lost
        hear("$GNRMC,,V,,,,,,,,,,N,V"); CHECK(!c.take(in, false, day, sod));
        hear("$GNRMC,042641.000,V,,,,,,,311125,,,N,V"); CHECK(!c.take(in, false, day, sod)); // before 2026
        // TST-own_clock_before_any_fix: The first void RMC with a date from 2026 on gives the clock its day and second while there is no fix yet. Verifies RUL-clock_from_receiver_before_fix.
        CHECK(!hear("$GNRMC,042642.000,V,,,,,,,231226,,,N,V") && !in.hasFix()); CHECK(c.take(in, false, day, sod) && day == D && sod == 16002);
        hear("$GNRMC,042643.000,V,,,,,,,231226,,,N,V"); CHECK(!c.take(in, false, day, sod)); // once
        // TST-own_clock_closed_once_given: After the receiver was given a time in this start, its RMC with a good date is not taken for the clock. Verifies RUL-given_time_not_taken_back.
        c.started(in); c.given(); hear("$GNRMC,042644.000,V,,,,,,,231226,,,N,V"); CHECK(!c.take(in, false, day, sod)); // its time was ours
        c.started(in); hear("$GNRMC,042645.000,V,,,,,,,231226,,,N,V"); CHECK(!c.take(in, true, day, sod) && !c.take(in, false, day, sod)); // a fix came first
        CHECK(!in.flush(f)); // no void RMC makes a fix
    }
    if (part()) { // a start without the receiver's backup memory, told by its own clock (RUL-lost_memory_told_by_rmc)
        NmeaIn in; Fix f; OwnClock c; ColdStart k; uint16_t day = 0; uint32_t sod = 0;
        auto hear = [&](const char *body) { char s[120]; nmeaCommand(body, s, sizeof s); for (char *p = s; *p; p++) in.feed(*p, f); };
        auto start = [&] { c.started(in), k.started(in); };
        const char *lost = "$GNRMC,235942.000,V,,,,,,,050180,,,N,V", *kept = "$GNRMC,042640.000,V,,,,,,,231226,,,N,V", *blank = "$GNRMC,,V,,,,,,,,,,N,V";
        hear(lost), hear(lost), hear(lost); CHECK(!k.lost(in)); // no start yet
        start(); CHECK(!k.lost(in)); // no sentence yet: nothing is known
        hear("$GNGGA,235942.000,,,,,0,00,99.99,,M,,M,,"); hear(lost); CHECK(!k.lost(in)); hear(lost); CHECK(!k.lost(in));
        // TST-cold_start_told_by_three_rmc: The third RMC of a start with no date from 2026 on tells the backup memory lost, once, and the two before it do not. Verifies RUL-lost_memory_told_by_rmc.
        hear(lost); CHECK(k.lost(in) && !k.lost(in)); // three, none of them from 2026 on: once
        hear(lost); CHECK(!k.lost(in) && !c.take(in, false, day, sod));
        start(); hear(kept); CHECK(!k.lost(in) && c.take(in, false, day, sod)); // its clock kept
        hear(lost), hear(lost), hear(lost), hear(lost); CHECK(!k.lost(in)); // decided once a start
        start(); hear(blank); hear(kept); CHECK(!k.lost(in)); hear(kept); hear(kept); CHECK(!k.lost(in)); // the first still blank
        start(); hear(lost); k.given(); hear(lost), hear(lost), hear(lost); CHECK(!k.lost(in)); // given a time meanwhile
        start(); hear(kept); hear(kept); hear(kept); CHECK(!k.lost(in)); c.started(in); CHECK(!k.lost(in)); // the clock asked for again: still not cold
    }
    if (part()) { // the receiver woken for its time alone (RUL-time_ask_stay_awake, RUL-time_ask_once_a_start, RUL-time_ask_gives_up), and a morning start that came while the clock was empty (RUL-missed_start_made_up)
        using A = TimeAsk::Act;
        NmeaIn in; Fix f;
        auto hear = [&](const char *body) { char s[120]; nmeaCommand(body, s, sizeof s); for (char *p = s; *p; p++) in.feed(*p, f); };
        const char *lost = "$GNRMC,235942.000,V,,,,,,,050180,,,N,V", *kept = "$GNRMC,042640.000,V,,,,,,,231226,,,N,V";
        hear(kept); // of an earlier start: counts for nothing
        const char *blank = "$GNRMC,,V,,,,,,,,,,N,V", *stays = "$PAIR001,382,0";
        TimeAsk t; CHECK(t.poll(50, false, false, in) == A::None && !t.busy() && !t.done()); // not wanted: no morning start, or the clock has its time
        // TST-time_ask_tells_stay_awake: Once the receiver is started for its time, the next act is Stay, which stands for $PAIR382,1. Verifies RUL-time_ask_stay_awake.
        CHECK(t.poll(100, true, false, in) == A::Start && t.busy() && t.poll(120, false, false, in) == A::Stay && t.poll(140, false, false, in) == A::None);
        CHECK(t.poll(320, false, false, in) == A::Stay && t.poll(2100, false, false, in) == A::Wake && t.poll(2120, false, false, in) == A::Stay); // it does not answer: pulsed again
        hear(blank); CHECK(t.poll(2200, false, false, in) == A::None && t.poll(2320, false, false, in) == A::Stay); // a sentence with no time is no reason to stop
        hear(stays); CHECK(t.poll(2600, false, false, in) == A::None && t.poll(5000, false, false, in) == A::None); // it stays awake: left alone
        // TST-time_ask_sleep_then_supply_off: Once the time has come the next act is Sleep, which stands for $PAIR650,0, and the supply goes off 1000 ms later and not before. Verifies RUL-time_ask_back_to_backup.
        hear(kept); CHECK(t.poll(5300, false, true, in) == A::Sleep && t.busy() && t.tookMs == 5200 && t.poll(6299, false, true, in) == A::None);
        // TST-time_ask_once_a_start: After one ask has ended, a new wish for the time starts none. Verifies RUL-time_ask_once_a_start.
        CHECK(t.poll(6300, false, true, in) == A::Off && !t.busy() && t.done() && t.poll(9000, true, false, in) == A::None); // once a start
        TimeAsk m; CHECK(m.poll(0xFFFFFF00u, true, false, in) == A::Start); // its clock lost too, over the clock's end: given up after 10 s
        uint32_t at = 0;
        for (uint32_t i = 20; i < 20000 && !at; i += 20) { if (i == 500) hear(stays); if (i % 1000 == 0) hear(lost); if (m.poll(0xFFFFFF00u + i, true, false, in) == A::Sleep) at = i; }
        // TST-time_ask_gives_up_after_10_s: A receiver that says only 1980 is told to sleep exactly 10 s after the start of the ask, with no time taken. Verifies RUL-time_ask_gives_up.
        CHECK(at == 10000 && TimeAsk::GIVE_UP_MS == 10000 && m.tookMs == 0);
        TimeAsk e; CHECK(e.poll(0, true, false, in) == A::Start); e.end(); CHECK(!e.busy() && e.poll(5000, true, false, in) == A::None); // switched on meanwhile
        MorningSchedule s; s.on = true; s.minute = 420; s.offset = 60; s.lastDay = daysFromDate(2026, 12, 24);
        const uint32_t seven = UNIX_2000 + daysFromDate(2026, 12, 24) * 86400u + 6 * 3600; // 07:00 at UTC+1
        CHECK(!morningMissed(s, seven - 1, 20) && morningMissed(s, seven, 0) && morningMissed(s, seven + 10, 12) && morningMissed(s, seven + 70, 75));
        CHECK(!morningMissed(s, seven + 60, 20)); // the controller started after it: it had its alarm, or was switched off since
        CHECK(!morningMissed(s, seven + 86400 + 5, 20)); s.on = false; CHECK(!morningMissed(s, seven + 5, 20)); // after the last day; off
    }
    if (part()) { // protocol version 4's header after the files: the morning start with the next clock change, the leave, the battery log held; no other version
        std::vector<uint8_t> v = {0x01, 4, 0x80, 0x95, 0x44, 0x69, 0xF4, 0x01, 0, 0, 0, 0, 0, 0, // 2025-12-19, no place, no files
                                  1, 0xC2, 0x01, 0x3C, 0x00, 0xB7, 0x25, 0x90, 0xB9, 0x5E, 0x6A, 0x88, 0xFF, 0xF3, 0xCD, 0xAB, 4, 3, 2, 1}; // on, 07:30, +60 min, day 9655; a change, to -120 min
        // TST-header_morning_start: The phone's header, read byte by byte, gives the morning start with its time, offset and last day (that the X1 then keeps it is RUL-morning_start_in_flash, on the device). Verifies RUL-morning_start_from_phone, RUL-morning_start_content.
        EpoHeader h; CHECK(parseHeader(v.data(), v.size(), h) && h.version == 4 && h.morning.on && h.morning.minute == 450 && h.morning.offset == 60 && h.morning.lastDay == 9655);
        CHECK(v.size() == 14 + 20 && h.morning.changeAt == 0x6A5EB990u && h.morning.offsetAfter == -120);
        // TST-leave_bits_read: The header's leave is read with its nag-off bit, a check in this block shows it apart from the noise bit, and TST-nag_off_no_sound that it turns the nag off. Verifies RUL-leave_tells_nag_unticked.
        CHECK(h.leave == (LEAVE_NOISE | LEAVE_NAG_OFF) && h.logId == 0xABCD && h.logNext == 0x01020304);
        for (size_t n = 14; n < v.size(); n++) CHECK(!parseHeader(v.data(), n, h)); // cut short anywhere
        v[27] = 1; CHECK(parseHeader(v.data(), v.size(), h) && h.leave == LEAVE_NOISE); v[27] = 2; CHECK(parseHeader(v.data(), v.size(), h) && h.leave == LEAVE_NAG_OFF);
        for (int off : {-1080, 1080, -1081, 1081}) { v[25] = (uint8_t)off, v[26] = (uint8_t)((uint16_t)off >> 8); CHECK(parseHeader(v.data(), v.size(), h) == (abs(off) == 1080)); } // the offset after: +-18 h
        // TST-header_morning_off: A header with the morning start off gives a schedule that is off with every field zero, though the bytes after the flag still hold values (that it replaces the kept one is saveMorning's, on the device). Verifies RUL-header_off_clears_morning.
        v[14] = 0; CHECK(parseHeader(v.data(), v.size(), h) && !h.morning.on && h.morning.minute == 0 && h.morning.lastDay == 0 && !h.morning.changeAt && !h.morning.offsetAfter); // off: all cleared, the change unread
        v[14] = 1; v[25] = v[26] = 0; CHECK(parseHeader(v.data(), v.size(), h)); v[15] = 0xA0; v[16] = 0x05; CHECK(!parseHeader(v.data(), v.size(), h)); // minute 1440
        // TST-no_other_version_read: Of a header of version 1, 2, 3 or 5 the X1 reads the version alone and nothing after it, for the caller to refuse (the refusal sent is seen on the X1 only). Verifies RUL-msg_version_4_only.
        for (uint8_t x : {1, 2, 3, 5}) { v[1] = x; CHECK(parseHeader(v.data(), v.size(), h) && h.version == x && !h.logId); } // the caller refuses it
    }
    if (part()) { // the `81` answer
        const uint8_t bat[BATTERY_BYTES] = {0xE4, 0x0E, 57, 0x0D, 0xAA, 0x00}; // 3812 mV, 57 %, plugged, no estimate, the table measured, 1.70 %/h
        ChargeTell c; c.cause = CAUSE_ASK; c.before = 52; c.flags = TELL_CURVE_OWN | TELL_ALOUD; c.minutes = 89; c.rate = 0x01B9;
        c.cycles = 0x01020304; c.lastEnd = 81; c.lastPast80 = 0x0105; c.sinceUnplug = 65535; c.atSwitchOn = 64;
        uint8_t o[WANT_BYTES + 1]; memset(o, 0xEE, sizeof o);
        const uint8_t want[] = {0x81, 5, 1, 0xE4, 0x0E, 57, 0x0D, 0xAA, 0x00,
                                5, 52, 0x0A, 89, 0, 0xB9, 0x01, 0x04, 0x03, 0x02, 0x01, 81, 0x05, 0x01, 0xFF, 0xFF, 64, 0xEF, 0xBE, 0x34, 0x12, 4, 3, 2, 1, 0xFE, 0xCA, 2, 0, 17};
        const uint8_t fw[FIRMWARE_BYTES] = {2, 0, 17};
        // TST-want_answer_bytes: The answer to a header holds, byte for byte, the files wanted, the battery, the charge, the CRC-16 of the table and of the curve and the firmware's version (that a push sends it is in push.cpp, handle()). Verifies RUL-x1_sends_state, RUL-x1_answers_files_wanted, RUL-msg_81_answer, RUL-msg_81_files_wanted, RUL-msg_81_battery, RUL-msg_81_charge, RUL-msg_81_charge_before_plug, RUL-msg_81_charge_cycles, RUL-msg_81_last_charge_end, RUL-msg_81_charge_at_switch_on, RUL-msg_81_table_crc, RUL-msg_81_log_position, RUL-msg_81_curve_crc, RUL-msg_81_firmware_version.
        wantAnswer(5, 1, bat, c, 0xBEEF, 0x1234, 0x01020304, 0xCAFE, fw, o); CHECK(sizeof want == 39 && WANT_BYTES == 39 && CHARGE_TELL_BYTES == 17 && !memcmp(o, want, 39) && o[39] == 0xEE);
        // TST-refusal_bytes: The refusal is 84, the protocol's version 4, then the firmware's three bytes, and nothing more. Verifies RUL-msg_84_versions_told.
        uint8_t no[REFUSED_BYTES + 1]; memset(no, 0xEE, sizeof no); refusal(fw, no); const uint8_t k84[] = {0x84, 4, 2, 0, 17, 0xEE}; CHECK(sizeof k84 == sizeof no && !memcmp(no, k84, sizeof no));
        auto version = [](const char *s, uint8_t a, uint8_t b, uint8_t c) { uint8_t v[FIRMWARE_BYTES] = {9, 9, 9}; firmwareVersion(s, v); return v[0] == a && v[1] == b && v[2] == c; };
        CHECK(version("2.0.0", 2, 0, 0) && version("10.255.3", 10, 255, 3));
        for (const char *s : {"", "2", "2.0", "2.0.", "2.0.0.1", "2.0.0-rc1", "2.256.0", "2.0000.0", ".0.0", "v2.0.0"}) CHECK(version(s, 0, 0, 0));
        // TST-table_and_curve_receipts_2: The receipt for a table taken is 86, 0 and the CRC-16 in use (the 1 of a refusal is asserted with the curve's, from the same function: TST-table_and_curve_receipts). Verifies RUL-msg_86_table_receipt.
        uint8_t k[TAKEN_BYTES]; takenReceipt(MSG_TABLE_RECEIPT, true, 0xBEEF, k); const uint8_t k86[] = {0x86, 0, 0xEF, 0xBE}; CHECK(sizeof k == 4 && !memcmp(k, k86, 4)); // the receipts
        // TST-table_and_curve_receipts: The receipt for a curve refused is 87, 1 and the CRC-16 in use, in the table receipt's layout. Verifies RUL-msg_87_curve_receipt.
        takenReceipt(MSG_CURVE_RECEIPT, false, 0xCAFE, k); const uint8_t k87[] = {0x87, 1, 0xFE, 0xCA}; CHECK(!memcmp(k, k87, 4));
        CHECK(CAUSE_SWITCH_OFF == 6 && CAUSE_FULL == 7 && BATT_LOGGER == 16 && BATT_FULL == 32);
        ChargeTell none; uint8_t t[CHARGE_TELL_BYTES]; writeChargeTell(none, t); // nothing known: the "none" values
        CHECK(t[0] == CAUSE_BUTTON && t[1] == 255 && t[2] == 0 && t[11] == 255 && t[14] == 0xFF && t[15] == 0xFF && t[16] == 255);
    }
    if (part()) { // the switch-on's reading (RUL-off_when_window_ends), and the deep sleep waiting for a window
        // TST-deep_sleep_waits: Off and unplugged, the deepest sleep is not due while a window is open and is due once it is not (the 60 s with no phone are push.cpp's, seen only on the device). Verifies RUL-off_when_window_ends, RUL-off_controller_asleep.
        CHECK(!sleepDue({false, false, false, false, false, true}) && sleepDue({false, false, false, false, false, false}));
        CHECK(!sleepDue({true, false, false, false, false, false}) && !sleepDue({false, true, false, false, false, false})); // logging; on the cable
        // TST-time_ask_before_sleep: With the receiver's time still to be asked for, the X1 does not go to its deepest sleep. Verifies RUL-time_ask_before_sleep.
        CHECK(!sleepDue({false, false, false, false, false, false, true}));
        { TimeAsk a; NmeaIn n; CHECK(a.idle()); a.poll(0, true, false, n); CHECK(!a.idle()); TimeAsk b; b.end(); CHECK(!b.idle()); }
        CHECK(!sleepDue({false, false, true, false, false, false}) && !sleepDue({false, false, false, true, false, false}) && !sleepDue({false, false, false, false, true, false}));
    }
    if (part()) { // the RTC's registers, its alarm, and the morning start's next time
        uint8_t r[7]; uint32_t u = 0;
        const uint32_t t = 1797772800; // 2026-12-20 13:20:00 UTC, a Sunday
        rtcTimeRegs(t, r);
        // TST-rtc_registers_hold_utc: The time registers made for 2026-12-20 13:20:00 UTC hold just that UTC date and time, with no offset. Verifies RUL-holds_utc.
        CHECK(r[0] == 0x00 && r[1] == 0x20 && r[2] == 0x13 && r[3] == 0x01 && r[4] == 0x20 && r[5] == 0x12 && r[6] == 0x26);
        CHECK(rtcUnixFrom(r, u) && u == t);
        rtcTimeRegs(UNIX_2000, r); CHECK(r[3] == 0x40 && rtcUnixFrom(r, u) && u == UNIX_2000); // a Saturday
        for (uint32_t x = UNIX_2000; x < 4102444800u; x += 86400u * 37 + 3601) { rtcTimeRegs(x, r); if (!rtcUnixFrom(r, u) || u != x) { CHECK(false); break; } }
        const uint8_t junk[7] = {0x5A, 0x00, 0x00, 0x01, 0x01, 0x01, 0x00}; CHECK(!rtcUnixFrom(junk, u)); // 5A seconds
        const uint8_t feb30[7] = {0, 0, 0, 1, 0x30, 0x02, 0x26}; CHECK(!rtcUnixFrom(feb30, u));
        uint8_t all[16]; rtcInitRegs(t, all);
        CHECK(all[8] == 0x80 && all[9] == 0x80 && all[10] == 0x80 && all[RTC_EXT] == 0x02 && all[RTC_FLAGS] == 0 && all[RTC_CONTROL] == 0x40);
        uint8_t a[3]; rtcAlarmRegs(1797835800, a); CHECK(a[0] == 0x50 && a[1] == 0x06 && a[2] == 0x21); // Mon 21 Dec 06:50 UTC
        MorningSchedule s; s.on = true; s.minute = 450; s.offset = 60; // 07:30 at UTC+1
        s.lastDay = (uint16_t)((t - UNIX_2000) / 86400 + 5); // Fri 25 Dec
        CHECK(nextMorningStart(s, t) == 1797834600); // Sunday 14:20 local: tomorrow 07:30 local = 06:30 UTC
        CHECK(nextMorningStart(s, 1797834600) == 1797834600 + 86400); // at the start itself: the next day's
        CHECK(nextMorningStart(s, 1797834599) == 1797834600);
        // TST-next_start_last_day: After the last day's start there is no next start, while one second before it that start is still given (that the alarm is then switched off is morningArm's, on the device). Verifies RUL-no_alarm_after_last_day.
        CHECK(nextMorningStart(s, 1797834600 + 4 * 86400) == 0); // after Friday's: none
        CHECK(nextMorningStart(s, 1797834600 + 4 * 86400 - 1) == 1797834600 + 4 * 86400); // Friday's itself
        MorningSchedule e = s; e.offset = -300; e.minute = 23 * 60 + 30; // 23:30 at UTC-5: past midnight UTC
        CHECK(nextMorningStart(e, t) == 1797827400); // Sunday 08:20 local: today 23:30 local = Mon 04:30 UTC
        MorningSchedule o = s; o.on = false; CHECK(nextMorningStart(o, t) == 0);
        uint8_t b[SCHEDULE_BYTES]; writeSchedule(e, b); MorningSchedule back;
        CHECK(readSchedule(b, sizeof b, back) && back.on && back.minute == e.minute && back.offset == -300 && back.lastDay == e.lastDay);
        b[3] ^= 1; CHECK(!readSchedule(b, sizeof b, back) && !back.on); // damaged: nothing
        e.changeAt = 1792890000; e.offsetAfter = -360; writeSchedule(e, b);
        // TST-morning_start_kept_bytes: The schedule is written as 15 bytes and read back whole, and the checks after it refuse it when cut short or with a bit of any byte changed. Verifies RUL-morning_start_15_bytes.
        CHECK(sizeof b == 15 && readSchedule(b, sizeof b, back) && back.changeAt == 1792890000 && back.offsetAfter == -360 && back.minute == e.minute && back.lastDay == e.lastDay);
        for (size_t n = 0; n < sizeof b; n++) CHECK(!readSchedule(b, n, back)); // cut short, at 9 bytes too
        for (size_t i = 0; i < sizeof b; i++) { b[i] ^= 0x10; CHECK(!readSchedule(b, sizeof b, back)); b[i] ^= 0x10; }
        uint8_t old[9]; memcpy(old, b, 8); old[8] = crc8(old, 8); // the layout without the change
        CHECK(readSchedule(old, sizeof old, back) && back.on && back.minute == e.minute && back.offset == -300 && back.lastDay == e.lastDay && !back.changeAt && !back.offsetAfter);
        old[4] ^= 1; CHECK(!readSchedule(old, sizeof old, back));
    }
    if (part()) { // the morning start across the phone's clock change
        const auto at = [](int y, int m, int d, int h, int mi) { return UNIX_2000 + daysFromDate(y, m, d) * 86400u + (uint32_t)(h * 3600 + mi * 60); }; // UTC
        MorningSchedule a; a.on = true; a.minute = 450; a.offset = 120; a.lastDay = daysFromDate(2026, 10, 30); a.changeAt = at(2026, 10, 25, 1, 0); a.offsetAfter = 60; // autumn, 07:30
        // TST-start_across_clock_change: A 07:30 start asked for on the evening before the autumn change comes at 07:30 by the offset after it, and the spring change is checked likewise. Verifies RUL-start_keeps_local_time, CON-app_morning_same_local_time.
        CHECK(nextMorningStart(a, at(2026, 10, 24, 18, 0)) == at(2026, 10, 25, 6, 30) && nextMorningStart(a, at(2026, 10, 25, 2, 0)) == at(2026, 10, 25, 6, 30)); // the evening before, and after the change
        CHECK(nextMorningStart(a, a.changeAt - 1) == at(2026, 10, 25, 6, 30) && nextMorningStart(a, a.changeAt) == at(2026, 10, 25, 6, 30));
        CHECK(nextMorningStart(a, at(2026, 10, 24, 4, 0)) == at(2026, 10, 24, 5, 30)); // before the change: the offset before,
        CHECK(nextMorningStart(a, at(2026, 10, 24, 5, 30)) == at(2026, 10, 25, 6, 30) && nextMorningStart(a, at(2026, 10, 25, 6, 30)) == at(2026, 10, 26, 6, 30)); // and the one after it, the offset after
        MorningSchedule n = a; n.changeAt = 0; CHECK(nextMorningStart(n, at(2026, 10, 24, 18, 0)) == at(2026, 10, 25, 5, 30)); // none known: the offset after is not looked at
        MorningSchedule l = a; l.lastDay = daysFromDate(2026, 10, 25); CHECK(nextMorningStart(l, at(2026, 10, 24, 18, 0)) == at(2026, 10, 25, 6, 30) && nextMorningStart(l, at(2026, 10, 25, 6, 30)) == 0); // the last day, the change's
        l.lastDay--; CHECK(nextMorningStart(l, at(2026, 10, 24, 18, 0)) == 0);
        MorningSchedule p = a; p.offset = 60; p.offsetAfter = 120; p.changeAt = at(2027, 3, 28, 1, 0); p.lastDay = daysFromDate(2027, 3, 30); // spring
        CHECK(nextMorningStart(p, at(2027, 3, 27, 18, 0)) == at(2027, 3, 28, 5, 30) && nextMorningStart(p, at(2027, 3, 28, 1, 0)) == at(2027, 3, 28, 5, 30) && nextMorningStart(p, at(2027, 3, 27, 6, 0)) == at(2027, 3, 27, 6, 30));
        // midnight's side: the local date by the offset at the start, for the last day too
        MorningSchedule z = p; z.minute = 30; z.lastDay = daysFromDate(2027, 3, 29); CHECK(nextMorningStart(z, at(2027, 3, 28, 12, 0)) == at(2027, 3, 28, 22, 30) && nextMorningStart(z, at(2027, 3, 28, 22, 30)) == 0);
        // 02:30 on the night itself: repeated, once, the first time; skipped, with the offset before: 03:30 on the clock
        a.minute = p.minute = 150;
        // TST-repeated_start_once: A 02:30 start on the night the hour repeats comes at the first 02:30, and the next one after it is the following day's. Verifies RUL-repeated_start_comes_once.
        CHECK(nextMorningStart(a, at(2026, 10, 24, 18, 0)) == at(2026, 10, 25, 0, 30) && nextMorningStart(a, at(2026, 10, 25, 0, 30)) == at(2026, 10, 26, 1, 30));
        // TST-skipped_start_later: A 02:30 start on the night the hour is skipped comes at 03:30 on the clock, and the next day's at 02:30 again. Verifies RUL-skipped_start_comes_later.
        CHECK(nextMorningStart(p, at(2027, 3, 27, 18, 0)) == at(2027, 3, 28, 1, 30) && nextMorningStart(p, at(2027, 3, 28, 1, 30)) == at(2027, 3, 29, 0, 30));
        p.minute = 120; CHECK(nextMorningStart(p, at(2027, 3, 27, 18, 0)) == at(2027, 3, 28, 1, 0)); p.minute = 180; CHECK(nextMorningStart(p, at(2027, 3, 27, 18, 0)) == at(2027, 3, 28, 1, 0)); // the gap's edges
        // every start time, asked again at each start as the alarm is armed: one a local day, across either change
        for (MorningSchedule s : {a, p}) for (s.minute = 0; s.minute < 1440; s.minute++) { uint32_t t = s.changeAt - 3 * 86400, was = 0; int starts = 0; bool right = true;
            while (starts < 400 && (t = nextMorningStart(s, t))) { if (was) right &= t - was >= 82800 && t - was <= 90000; was = t, starts++; } // bounded: a fault that repeats a start fails here, it does not hang
            const int days = s.lastDay - (int)((s.changeAt - 3 * 86400 + s.offset * 60 - UNIX_2000) / 86400); CHECK(right && starts == days + (s.minute * 60u > (s.changeAt + s.offset * 60u - UNIX_2000) % 86400)); }
    }
    if (part()) { // the drive shows the pairing PIN as an empty file
        fresh(); dr->setPin(42); dr->snapshot(); bool seen = false;
        for (auto &f : files()) if (f.name == "X1_PIN_000042.txt") seen = f.data.empty();
        // TST-pin_file: With the PIN 42 the root has an empty file named X1_PIN_000042 with the ending txt. Verifies RUL-pin_file.
        CHECK(seen);
        // and the Bluetooth address, beside it and without it; the tracks and the battery log stay readable
        dr->setAddress(0x04A5B6C7u, 0xFFFF1203u); dr->snapshot(); int mac = 0, pin = 0, batt = 0;
        for (auto &f : files()) mac += f.name == "X1_MAC_D2-03-04-A5-B6-C7.txt" && f.data.empty(), pin += f.name == "X1_PIN_000042.txt" && f.data.empty(), batt += f.name == "X1_battery.csv" && !f.data.empty();
        // TST-two_folders_always: With no track logged the root still has five entries, the battery log, the PIN's file, the address's file and the two folders, both empty. Verifies RUL-drive_two_folders, RUL-address_file, CON-root_files_begin_x1.
        CHECK(mac == 1 && pin == 1 && batt == 1 && files().size() == 5 && nmea().empty() && gpx().empty()); // the two folders are there, empty
        fresh(); dr->setAddress(0, 0); dr->snapshot(); CHECK(files().size() == 4);
        dr->setPin(42); dr->setAddress(0x04A5B6C7u, 0xFFFF1203u); dr->snapshot();
        // TST-drive_shows_the_page_in_ram: 100 fixes appended and no file closed are all on the drive once it is shown (that a plug-in shows it is in main.cpp). Verifies RUL-page_written_at_plug_in.
        Walk w(9847, 0, 5, 5); for (int i = 0; i < 100; i++) tl->append(w.step(), 3, 1); dr->snapshot(); CHECK(nmea().size() == 1 && parse(nmea()[0].data).size() == 100);
    }
    if (part()) { // what the receiver says -> a fix
        const char *s = "$GNRMC,235959.000,A,4512.345678,N,09023.456789,W,12.345,359.96,171226,,,A*";
        NmeaIn in; Fix f; bool got = false; char b[160];
        auto send = [&](const char *body) { size_t n = nmeaCommand(body, b, sizeof b); for (size_t i = 0; i < n; i++) got |= in.feed(b[i], f); };
        std::string r(s, strlen(s) - 1);
        send("$GNGGA,235959.000,4512.345678,S,09023.456789,W,2,31,0.58,-12.34,M,47.3,M,,"); send(r.c_str()); send("$GNGST,235959.000,6.3,1.26,0.9,88.4,1.0,1.1,2.2");
        CHECK(!got); send("$GNGGA,000000.000,,,,,0,03,,,M,,M,,"); CHECK(got);
        // TST-sentence_position_kept: A position with six decimals of a minute is kept rounded to the fifth. Verifies RUL-position_resolution.
        CHECK(f.day == 9847 && f.sod == 86399 && f.lat == -(45 * 6000000 + 1234568) && f.lon == -(90 * 6000000 + 2345679));
        // TST-sentence_fields_kept: A height of -12.34 m is kept as -12.3 m. Verifies RUL-height_resolution, RUL-speed_resolution, RUL-course_resolution.
        CHECK(f.alt == -123 && f.speed == 1235 && f.course == 0 && f.hdop == 58 && f.sats == 31 && f.quality == 2 && f.err == 13 && in.geoid() == 473);
        CHECK(!in.hasFix() && !in.flush(f));
        got = false; send("$GNGGA,000001.000,4512.3,N,09023.4,E,1,05,1.5,10.0,M,47.3,M,,"); send("$GNRMC,000001.000,V,4512.3,N,09023.4,E,0,0,171226,,,N"); CHECK(!in.flush(f)); // void RMC
        send("$GNGGA,000002.000,4512.3,N,09023.4,E,1,05,1.5,10.0,M,47.3,M,,"); send("$GNRMC,000002.000,A,4512.3,N,09023.4,E,0,0,060180,,,A"); CHECK(!in.flush(f)); // no date yet
        for (const char *x = "$GNGGA,000003.000,4512.3,N*00\r\n$$$,,,*\n*\n$GNRMC*4B\r\n"; *x; x++) in.feed(*x, f);
        for (int i = 0; i < 200000; i++) in.feed((char)(rand() % 96 + (rand() % 8 ? 32 : 0)), f); // noise must not crash
        CHECK(nmeaCommand("$PAIR062,0,1", b, sizeof b) == 17 && !strcmp(b, "$PAIR062,0,1*3F\r\n"));
    }
    if (part()) { // the barometer: its 11 constants, 24-bit results, and the formula's shape
        const uint8_t b[21] = {0xFF, 0xF8, 0x00, 0x80, 0x00, 0x07, 0xFF, 0xFF, 0x80, 0x00, 0x7F, 0xFF, 0x00, 0x01, 0xFF, 0xFF, 0x80, 0x00, 0x7F, 0xF8, 0x01};
        BaroCal c; c.parse(b);
        CHECK(c.c0 == -1 && c.c1 == -2048 && c.c00 == -524288 && c.c10 == 0x7FFFF && c.c01 == -32768 && c.c11 == 32767 && c.c20 == 1 && c.c21 == -1);
        CHECK(c.c30 == -32768 && c.c31 == 0x7FF && c.c40 == -2047);
        const uint8_t r1[3] = {0x80, 0, 0}, r2[3] = {0x7F, 0xFF, 0xFF}, r3[3] = {0xFF, 0xFF, 0xFF}; CHECK(baroRaw(r1) == -8388608 && baroRaw(r2) == 8388607 && baroRaw(r3) == -1);
        BaroCal k = {}; k.c0 = 50, k.c1 = -260, k.c00 = 80000, k.c10 = -60000, k.c01 = -2000, k.c20 = -7000;
        CHECK(fabs(k.celsius(0) - 25) < 1e-9 && fabs(k.celsius(524288) - (25 - 260)) < 1e-6);
        CHECK(fabs(k.pascal(0, 0) - 80000) < 1e-9 && fabs(k.pascal(253952, 0) - (80000 - 60000 - 7000)) < 1e-6 && fabs(k.pascal(0, 524288) - 78000) < 1e-6);
        // TST-pressure_in_quarter_pascals: A pressure of 101325.1 Pa is kept as 405300 quarters of a pascal, and those of 101325.3, 101325.5 and 101325.7 Pa, between two whole pascals, as 405301, 405302 and 405303. Verifies RUL-pressure_resolution.
        CHECK(presUnits(101325.3) == 405301 && presUnits(101325.5) == 405302 && presUnits(101325.7) == 405303);
        CHECK(presUnits(101325.1) == 405300 && presUnits(1000) == 0 && tempUnits(-5.24) == -52 && tempUnits(400) == 1023);
        if (FILE *o = fopen((std::string(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") + "/x1-logger-test/coef.txt").c_str(), "w")) { // for test_baro.py
            for (int i = 0; i < 300; i++) { uint8_t q[21]; for (auto &x : q) x = (uint8_t)rand(); BaroCal z; z.parse(q);
                for (auto x : q) { fprintf(o, "%02x", x); } fprintf(o, " %d %d %d %d %d %d %d %d %d %d %d\n", z.c0, z.c1, z.c00, z.c10, z.c01, z.c11, z.c20, z.c21, z.c30, z.c31, z.c40); }
            fclose(o);
        }
    }
    if (part()) { // the receiver: asleep after a reset, deaf until pulsed, dozing off unless told not to -- as seen on the device
        struct Sim {
            NmeaIn in; Receiver rx; bool awake = false, locked = false, gst = false, deaf = false; uint32_t t = 0, awakeAt = 0; int sent = 0, acked = 0, flow = 0, kept = 0, offs = 0; bool mute867 = false, stuck = false; // flow: in force; kept: from its next start on
            void say(const char *b) { char o[160]; Fix f; size_t n = nmeaCommand(b, o, sizeof o); for (size_t i = 0; i < n; i++) in.feed(o[i], f); }
            void start(bool pulseLast) { locked = gst = false; flow = stuck ? 1 : kept; awake = pulseLast; awakeAt = t; rx.started(t, in); }
            void run(uint32_t ms) {
                for (uint32_t e = t + ms; t < e; t += 20) {
                    if (awake && !locked && t - awakeAt > 1000) awake = false;
                    if (awake && !deaf && t % 1000 == 0) { say("$GNGGA,,,,,,0,00,,,M,,M,,"); if (gst) say("$GNGST,,,,,,,,"); }
                    switch (rx.poll(t, in)) {
                    case Receiver::Act::Wake: awake = true, awakeAt = t; break;
                    case Receiver::Act::Restart: start(true); break;
                    case Receiver::Act::Send: {
                        sent++; const int id = atoi(rx.command + 5); char b[40]; if (!awake || deaf) break;
                        if (id == 867 && mute867) break;
                        if (id == 866) kept = 0, offs++;
                        if (id == 382) locked = true;
                        if (!strcmp(rx.command, "$PAIR062,8,1")) gst = true;
                        snprintf(b, sizeof b, "$PAIR001,%03d,0", id); say(b); acked++; if (id == 867) { snprintf(b, sizeof b, "$PAIR867,%d", flow); say(b); } break; }
                    default: break;
                    }
                }
            }
        };
        Sim a; a.start(true); a.run(5000); CHECK(a.rx.ready() && a.rx.refused() == 0 && a.rx.gstAnswer() == 0 && a.acked == 15 && a.in.gst > 2 && a.offs == 0 && a.rx.restarts == 0); // $PAIR382, the flow control asked and 13 settings, EPOC's two among them
        Sim b; b.start(false); b.run(6000); CHECK(b.rx.ready() && b.in.gst > 1 && b.rx.restarts == 0); // the pulse lost
        a.locked = a.awake = a.gst = false; a.run(12000); CHECK(a.rx.ready() && a.gst && a.rx.restarts == 0); // it reset by itself
        Sim c; c.deaf = true; c.start(true); c.run(65000); CHECK(!c.rx.ready() && c.rx.restarts == 2); c.deaf = false; c.run(5000); CHECK(c.rx.ready());
        // TST-flow_control_off_then_restart: A simulated receiver with its flow control on is sent `$PAIR866` once and ends with it off; the simulation looks at the command's number only, not at its `0,0,0. Verifies RUL-flow_control_switched_off, RUL-flow_control_restart.
        Sim d; d.flow = d.kept = 1; d.start(true); d.run(8000); CHECK(d.rx.ready() && d.gst && d.offs == 1 && d.flow == 0 && d.rx.restarts == 1); // as it leaves the factory: switched off, the receiver started again, once
        d.start(true); d.run(5000); CHECK(d.rx.ready() && d.offs == 1 && d.rx.restarts == 1); // from then on only asked
        // TST-flow_control_tried_once: A receiver that keeps its flow control on whatever it is told gets one switching off and one restart, then its settings. Verifies RUL-flow_control_once_a_start.
        Sim e; e.stuck = true; e.start(true); e.run(20000); CHECK(e.rx.ready() && e.gst && e.offs == 1 && e.rx.restarts == 1); // it stays on whatever is said: tried once, then left
        Sim g; g.mute867 = true; g.start(true); g.run(8000); CHECK(g.rx.ready() && g.offs == 0 && g.rx.restarts == 0); // no answer: the settings all the same
        const uint32_t n = c.in.gst; c.run(3600000); CHECK(c.in.gst - n == 3600 && c.rx.restarts == 2); // then left alone
    }
    if (part()) { // fixed width, whatever the values
        char b[MAX_BLOCK]; size_t w[4]; for (uint8_t c = 0; c < 4; c++) w[c] = fixBlock(nullptr, c, 0, b);
        const size_t w0 = w[0], w1 = w[1]; CHECK(w[3] < MAX_BLOCK);
        for (int i = 0; i < 20000; i++) {
            Fix f; f.day = (uint16_t)(rand() % 36000), f.sod = (uint32_t)(rand() % 86400), f.lat = rand() % 1080000001 - 540000000, f.lon = (int32_t)(rand() - 1080000000LL);
            if (f.lon > 1080000000) f.lon = 1080000000;
            f.alt = rand() % 231070 - 99999, f.speed = (uint16_t)rand(), f.course = (uint16_t)(rand() % 3600), f.hdop = (uint16_t)(rand() % 1024), f.sats = (uint8_t)(rand() % 64), f.quality = (uint8_t)(1 + rand() % 7), f.err = (uint16_t)(rand() % 1024);
            f.pres = rand() % 3 ? (uint32_t)(100000 + rand() % 340000) : 0;
            // TST-nmea_block_width_fixed: 20000 fixes of any values give blocks of the same width for each set of sentences carried, and TST-gpx_points_and_cuts shows the same for the GPX points. Verifies RUL-line_width_fixed.
            for (uint8_t c = 0; c < 4; c++) CHECK(fixBlock(&f, c, (int16_t)(rand() % 19999 - 9999), b) == w[c]);
        }
        printf("  a fix on the drive: %zu bytes, %zu with its accuracy, %zu with that and the barometer\n", w0, w1, w[3]);
    }
    if (part()) { // two switch-ons and a midnight -> the drive gives back every fix, and the names
        fresh(); std::vector<Fix> in; Walk w(9847, 86000, 270000000, 540000000);
        for (int i = 0; i < 3000; i++) { const Fix f = w.step(); in.push_back(f); CHECK(tl->append(f, CARRIES_ERR | CARRIES_X1, 473)); }
        boot(); w.err = false; w.baro = false; w.f.err = ERR_UNKNOWN; w.f.sod += 500;
        for (int i = 0; i < 700; i++) { const Fix f = w.step(); in.push_back(f); CHECK(tl->append(f, 0, 473)); if (i == 300) w.f.sod += 77; }
        dr->snapshot(); auto v = nmea(); std::vector<Fix> out;
        // TST-files_by_start_and_midnight: Fixes over a midnight and then after a restart give three files, and another check shows that a restart without a fix adds none. Verifies RUL-new_file_at_switch_on, RUL-new_file_at_midnight, RUL-file_named_by_first_fix.
        CHECK(v.size() == 3 && v[0].name == "X1_2026-12-17_235321.nmea" && v[1].name == "X1_2026-12-18_000000.nmea");
        for (auto &f : v) { CHECK(f.data.compare(0, 9, "$PX1LG,3,") == 0); for (auto &x : parse(f.data)) out.push_back(x); }
        // TST-fixes_kept_moving_or_still: A made-up drive whose speed often falls to 0, so that the place does not change, comes back from the drive fix for fix (standing still is part of the made-up walk, not a case of its own). Verifies RUL-fix_kept_moving_or_still, RUL-nmea_pressure_line, RUL-height_each_fix_own.
        bool eq = in.size() == out.size(); for (size_t i = 0; eq && i < in.size(); i++) eq = same(in[i], out[i]); CHECK(eq);
        CHECK(v[0].data.find("GST") != std::string::npos && v[2].data.find("GST") == std::string::npos);
        CHECK(v[0].data.find("$PX1BA,") != std::string::npos && v[2].data.find("$PX1BA") == std::string::npos && v[0].data.compare(0, 9, "$PX1LG,3,") == 0);
        CHECK(ram->crossed == 0);
        // any order of reading gives the same bytes, and logging on changes nothing that is shown
        std::vector<uint8_t> a(512), b(512); bool ok = true;
        std::vector<std::string> ref; const uint32_t from = 2300, many = 3200; // the second FAT's end, the root, both folders, then the tracks, each NMEA with its GPX
        const auto folders = [&] { std::string s; dr->read(0, b.data()); const uint32_t root = 32 + 2 * u32(&b[36]); for (uint32_t l = root; l < root + 3 * 32; l++) { dr->read(l, b.data()); s.append((char *)b.data(), 512); } return s; }; // the root, NMEA and GPX: a cluster of 32 sectors each
        const std::string shown = folders();
        for (uint32_t l = from; l < from + many; l++) { dr->read(l, a.data()); ref.emplace_back((char *)a.data(), 512); }
        for (int i = 0; i < 4000; i++) { if (i % 4 == 0) tl->append(w.step(), false, 473); uint32_t l = (uint32_t)rand() % many; dr->read(from + l, b.data()); ok &= !memcmp(b.data(), ref[l].data(), 512); }
        // TST-drive_unchanged_while_logging: Every sector of the root and the two folders, and sectors of the tracks, read the same bytes after 1000 more fixes, which do change the folders once the drive is shown again; TST-battery_file_frozen_at_plug_in shows the same for the battery log; that a plug-in, a new PIN and a load take a new picture is the device's part. Verifies RUL-drive_files_at_plug_in.
        CHECK(ok);
        CHECK(folders() == shown);
        CHECK(dr->snapshot() && folders() != shown);
    }
    if (part()) { // the GPX folder: the same tracks, every point as wide as the next, the track cut where the fix was lost
        fresh(); Walk w(9847, 36000, -270000000, -540000000); std::vector<Fix> in; const int gaps[] = {60, 61, 500};
        for (int k = 0; k < 4; k++) { for (int i = 0; i < 900; i++) { const Fix f = w.step(); in.push_back(f); tl->append(f, 3, 473); } if (k < 3) w.f.sod += (uint32_t)gaps[k] - 1; }
        // TST-gaps_stay_in_one_file: Fixes with gaps of 60, 61 and 500 s between them are all in one NMEA file and one GPX file. Verifies RUL-lost_fix_same_file, RUL-drive_same_tracks_in_both.
        dr->snapshot(); auto n = nmea(), g = gpx(); CHECK(n.size() == 1 && g.size() == 1 && g[0].name == "X1_2026-12-17_100001.gpx" && n[0].name == "X1_2026-12-17_100001.nmea");
        CHECK(entry(g[0].name).size() == 32 && entry(g[0].name).substr(14, 12) == entry(n[0].name).substr(14, 6) + entry(g[0].name).substr(20, 2) + entry(n[0].name).substr(22, 4)); // dated alike
        const std::string &d = g[0].data; const size_t head = d.find("<trkseg>\n") + 9, foot = strlen(GPX_FOOT);
        // TST-gpx_head_name_and_foot: The GPX file's head has the track's name, the file's own without its ending, and between head and foot there are the points alone. Verifies RUL-gpx_one_trk.
        CHECK(d.compare(0, 19, "<?xml version=\"1.0\"") == 0 && d.find("<name>X1_2026-12-17_100001</name>") < head && d.size() == head + in.size() * GPX_POINT + foot && d.substr(d.size() - foot) == GPX_FOOT);
        size_t cuts = 0; bool ok = true;
        for (size_t i = 0; ok && i < in.size(); i++) {
            const std::string p = d.substr(head + i * GPX_POINT, GPX_POINT); const bool cut = p.compare(0, 17, "</trkseg><trkseg>") == 0; cuts += cut;
            double la = 0, lo = 0, el = 0, hd = 0; int Y = 0, M = 0, D = 0, h = 0, m = 0, s = 0, sat = 0;
            ok = sscanf(p.c_str() + (cut ? 17 : 0), "<trkpt lat=\"%lf\" lon=\"%lf\"><ele>%lf</ele><time>%d-%d-%dT%d:%d:%dZ</time><sat>%d</sat><hdop>%lf</hdop></trkpt>", &la, &lo, &el, &Y, &M, &D, &h, &m, &s, &sat, &hd) == 11;
            ok &= lround(la * 6e6) == in[i].lat && lround(lo * 6e6) == in[i].lon && lround(el * 10) == in[i].alt && Y == 2026 && M == 12 && D == 17 && h * 3600 + m * 60 + s == (int)in[i].sod && sat == in[i].sats && lround(hd * 100) == in[i].hdop;
            ok &= cut == (i == 1800 || i == 2700) && p.back() == '\n' && p[GPX_POINT - 2] == ' ';
        }
        // TST-gpx_points_and_cuts: Every point of the GPX file is a trkpt whose ele, time, sat and hdop are those of the fix logged. Verifies RUL-gpx_trkpt_fields, RUL-gpx_trkseg_after_gap.
        CHECK(ok && cuts == 2); // 60 s without a fix is no cut, 61 is
        // the widest point there is, and those of a stretch that cannot be read
        Fix f; f.day = 9847, f.sod = 86399, f.lat = -539999999, f.lon = -1079999999, f.alt = -99999, f.hdop = 1023, f.sats = 63; char o[GPX_POINT + 1]; memset(o, 0x55, sizeof o);
        // TST-gpx_point_exact_text: The widest point's text is asserted whole, its degrees with 8 decimals, and TST-gpx_points_and_cuts shows that every position reads back exactly. Verifies RUL-gpx_degrees_8_decimals, CON-gpx_leaves_to_nmea, RUL-gpx_trkseg_after_unreadable, RUL-logs_in_utc.
        gpxPoint(&f, nullptr, false, o); CHECK(o[GPX_POINT] == 0x55 && o[GPX_POINT - 1] == '\n' && std::string(o, GPX_POINT).find("</trkseg><trkseg><trkpt lat=\"-89.99999983\" lon=\"-179.99999983\"><ele>-9999.9</ele><time>2026-12-17T23:59:59Z</time><sat>63</sat><hdop>10.23</hdop></trkpt> ") == 0);
        gpxPoint(&f, nullptr, true, o); CHECK(o[0] == '<' && o[1] == 't'); // a file's first point cuts nothing
        // TST-gpx_unreadable_point_blank: A point with no fix is blanks alone up to its line end. Verifies RUL-gpx_unreadable_point_blank.
        gpxPoint(nullptr, &f, false, o); CHECK(std::string(o, GPX_POINT) == std::string(GPX_POINT - 1, ' ') + "\n");
        f.lat = -3, f.alt = 0; gpxPoint(&f, &f, false, o); CHECK(!strncmp(o, "<trkpt lat=\"-0.00000050\"", 24) && strstr(o, "<ele>0.0</ele>"));
    }
    if (part()) { // a full flash: the oldest files go whole, what is shown is complete, across reboots too
        fresh(); Walk w(9847, 0, 270000000, 540000000); uint32_t n = 0; size_t before = 0; bool ok = true; static TrackFile tf[MAX_FILES];
        std::vector<uint32_t> perDay(40);
        const int days = 24, secs = 86400; // more than the flash holds of this walk, so that the oldest files do go
        uint32_t firstFull = 0;
        for (int d = 0; d < days; d++) for (int i = 0; i < secs; i++) { const Fix &f = w.step(); ok &= tl->append(f, 3, 473); n++; perDay[f.day - 9847]++; if (!firstFull && ram->erases > (int)TRACK_SECTORS) firstFull = n; }
        CHECK(ok); CHECK(tl->flush()); size_t k = tl->list(tf, MAX_FILES); uint32_t kept = 0;
        // TST-full_flash_whole_files: After 24 days of logging, more than the flash holds, with the oldest days gone, every file still listed has all the fixes of its day and the days follow each other without a hole. Verifies RUL-full_flash_drops_oldest, RUL-drive_shows_complete_files.
        for (size_t i = 0; i < k; i++) { kept += tf[i].fixes; CHECK(tf[i].fixes == perDay[tf[i].day - 9847]); CHECK(i == 0 || tf[i].day == tf[i - 1].day + 1); }
        printf("  a full flash holds %u fixes: %.1f days without a break, %.1f days at 10 h\n", firstFull, firstFull / 86400.0, firstFull / 36000.0);
        printf("  after %d days: %zu files, %.1f days of fixes\n", days, k, kept / 86400.0);
        CHECK(firstFull > 0 && k < (size_t)days); // the flash did fill, and whole days went
        CHECK(kept > 6 * 86400u); before = k; boot(); CHECK(tl->list(tf, MAX_FILES) == before);
        // a file that goes while the drive is being read: void lines, never another file's
        dr->snapshot(); std::string d0 = nmea()[0].data; const uint32_t gone = tf[0].id; do { for (int i = 0; i < 600; i++) tl->append(w.step(), 3, 473); tl->list(tf, MAX_FILES); } while (tf[0].id == gone);
        auto p = parse(nmea()[0].data); for (auto &f : p) ok &= f.day == tf[0].day - 1; CHECK(ok && p.size() < perDay[tf[0].day - 1 - 9847]); CHECK(d0.size() == nmea()[0].data.size());
    }
    for (int sixth = 0; sixth < 6; sixth++) if (part()) { // 3000 cuts in all, every sixth its own
        // power lost at any byte: what was in RAM and the page being written go, nothing false comes out, logging goes on
        bool ok = true; size_t worst = 0;
        for (int t = 0; t < 500; t++) {
            fresh(); Walk w(9847, 100, 5, 5); std::vector<Fix> in; const long cut = rand() % 40000; ram->budget = cut;
            while (true) { const Fix f = w.step(); in.push_back(f); if (!tl->append(f, 3, 1)) break; }
            ram->budget = -1; powerLost(); boot(); ok &= !rescued;
            std::vector<Fix> tail; for (int i = 0; i < 30; i++) { const Fix f = w.step(); tail.push_back(f); ok &= tl->append(f, 3, 1); }
            dr->snapshot(); std::vector<Fix> out; for (auto &f : nmea()) for (auto &x : parse(f.data)) out.push_back(x);
            ok &= out.size() >= tail.size(); const size_t kept = ok ? out.size() - tail.size() : 0;
            ok &= kept <= in.size(); for (size_t i = 0; ok && i < kept; i++) ok = same(in[i], out[i]);
            for (size_t i = 0; ok && i < tail.size(); i++) ok = same(tail[i], out[kept + i]);
            if (ok && in.size() - kept > worst) worst = in.size() - kept;
            ok &= in.size() - kept <= 2u * PAGE_MAX_FIXES;
            if (!ok) { printf("  cut %ld in %zu out %zu\n", cut, in.size(), out.size()); break; }
        }
        CHECK(ok); printf("  power lost while logging costs at most %zu fixes\n", worst);
    }
    if (part()) { // a reset of the controller: the page in RAM is written at the restart, every fix kept
        bool ok = true;
        for (int t = 0; t < 200; t++) {
            fresh(); Walk w(9847, 100, 5, 5); std::vector<Fix> in; const int n = 1 + rand() % 3000;
            for (int i = 0; i < n; i++) { in.push_back(w.step()); ok &= tl->append(in.back(), 3, 1); }
            boot(); ok &= rescued;
            dr->snapshot(); std::vector<Fix> out; for (auto &f : nmea()) for (auto &x : parse(f.data)) out.push_back(x);
            ok &= out.size() == in.size(); for (size_t i = 0; ok && i < in.size(); i++) ok = same(in[i], out[i]);
            boot(); ok &= !rescued; // only once
        }
        // TST-restart_writes_the_page: In 200 runs a restart with the RAM kept writes the page at the start, every fix is on the drive, and a second restart writes nothing (that the RAM outlives a real reset only an X1 shows). Verifies RUL-restart_keeps_page.
        CHECK(ok);
    }
    if (part()) { // rot: a damaged byte costs at most the rest of its sector, and no false fix comes out
        fresh(); Walk w(9847, 0, 5, 5); std::vector<Fix> in; for (int i = 0; i < 5000; i++) { in.push_back(w.step()); tl->append(in.back(), 3, 1); }
        uint32_t worst = 0; bool ok = true;
        for (int t = 0; t < 300; t++) {
            const uint32_t a = TRACK_FIRST_SECTOR * SECTOR + SECTOR + (uint32_t)rand() % (10 * SECTOR); const uint8_t old = ram->m[a]; const bool hdr = a % SECTOR < 32;
            ram->m[a] ^= (uint8_t)(1 << rand() % 8); boot(); dr->snapshot(); auto v = nmea(); CHECK(v.size() == 1);
            auto out = parse(v[0].data); size_t j = 0; for (auto &x : out) { while (j < in.size() && !same(in[j], x)) j++; ok &= j < in.size(); }
            const uint32_t lost = (uint32_t)(in.size() - out.size()); if (!hdr && lost > worst) worst = lost; CHECK(lost <= 16u * PAGE_MAX_FIXES); ram->m[a] = old;
        }
        CHECK(ok); printf("  a damaged byte costs at most %u fixes\n", worst);
    }
    if (part()) { // a flash that does not take writes is reported, and logging resumes when it does
        fresh(); Walk w(9847, 0, 5, 5); CHECK(tl->append(w.step(), 3, 1)); CHECK(tl->flush()); ram->dead = true; CHECK(tl->append(w.step(), 3, 1)); CHECK(tl->append(w.step(), 3, 1));
        CHECK(!tl->flush()); ram->dead = false; CHECK(tl->append(w.step(), 3, 1)); dr->snapshot(); size_t n = 0; for (auto &f : nmea()) n += parse(f.data).size(); CHECK(n == 2);
        // TST-full_page_goes_to_the_flash: With a flash that takes nothing, appending fixes fails within 400 of them, when the page fills and is to be written. Verifies RUL-page_written_when_full.
        bool told = false; ram->dead = true; for (int i = 0; i < 400 && !told; i++) told = !tl->append(w.step(), 3, 1); CHECK(told); // when a page fills
    }
    if (part()) { // still: how many days a full flash holds, lying still at a window
        fresh(); Walk w(9847, 0, 270000000, 540000000); uint32_t n = 0; bool ok = true;
        while (ram->erases <= (int)TRACK_SECTORS) { Fix f = w.f; f.sod++; if (f.sod == 86400) f.sod = 0, f.day++;
            f.lat += Walk::r(3), f.lon += Walk::r(3), f.alt += Walk::r(2), f.speed = (uint16_t)(rand() % 30), f.course = (uint16_t)(rand() % 3600);
            if (rand() % 30 == 0) f.sats = (uint8_t)(30 + rand() % 12), f.hdop = (uint16_t)(50 + rand() % 20);
            if (rand() % 3 == 0) f.err = (uint16_t)(20 + rand() % 6);
            f.pres = presUnits(95000 + Walk::r(3) / 4.0);
            w.f = f; ok &= tl->append(f, 3, 473); n++; }
        CHECK(ok); printf("  lying still, a full flash holds %.1f days without a break, %.1f at 10 h\n", n / 86400.0, n / 36000.0);
        dr->snapshot(); CHECK(dr->clustersUsed() <= Drive::clusters()); // every file shown, none left out
        printf("  ... its drive: %u of %u clusters, %zu files\n", dr->clustersUsed(), Drive::clusters(), dr->trackCount());
    }
    if (part()) { // a flash full of something else
        fresh(); for (auto &b : ram->m) b = (uint8_t)rand(); boot(); dr->snapshot(); CHECK(nmea().empty());
        Walk w(9847, 0, 5, 5); for (int i = 0; i < 1000; i++) CHECK(tl->append(w.step(), 3, 1)); dr->snapshot(); CHECK(nmea().size() == 1 && parse(nmea()[0].data).size() == 1000);
    }
    if (part()) { // a clock set right: a new file; a repeated second: ignored
        fresh(); Walk w(9847, 5000, 5, 5); tl->append(w.step(), 3, 1); tl->append(w.f, 3, 1); w.f.sod = 100; tl->append(w.step(), 3, 1); w.f.day = 9000; tl->append(w.step(), 3, 1);
        // TST-clock_set_right_new_file: A fix whose time is over an hour before the last one opens a new file while a repeated second opens none (the exact limit of 5 s is not tested). Verifies RUL-new_file_clock_set_back.
        dr->snapshot(); CHECK(nmea().size() == 3);
    }
    if (part()) { // more files than the drive shows: the newest
        fresh(); Walk w(9847, 0, 5, 5); for (int i = 0; i < 1100; i++) { tl->append(w.step(), 3, 1); tl->close(); w.f.sod += 10; }
        // TST-drive_newest_files_only: Of 1100 track files the drive shows 1000, and the last of them is the newest. Verifies RUL-drive_newest_1000.
        dr->snapshot(); auto v = nmea(); CHECK(v.size() == 1000 && v.back().name == "X1_2026-12-17_032130.nmea"); for (auto &f : v) CHECK(parse(f.data).size() == 1);
    }
    if (part()) { // the table: a new X1's, the steps; the app's taken, damaged ones not
        // TST-charge_above_table_is_full: 4400 mV, above the last step at 4320 mV, reads 100 %. Verifies RUL-charge_above_table.
        chargeTable.reset(); CHECK(percentOf(4400) == 100 && percentOf(4320) == 100 && percentOf(4310) == 99 && percentOf(3300) == 0 && percentOf(3000) == 0);
        const int measured[][2] = {{3680, 7}, {3740, 21}, {3800, 38}, {3850, 51}, {3900, 59}, {4000, 69}, {4110, 80}, {4250, 94}};
        for (auto &q : measured) CHECK(percentOf(q[0]) == q[1]);
        bool up = true; for (int m = 3000; m < 4400; m++) up &= percentOf(m + 1) >= percentOf(m); CHECK(up);
        CHECK(stepOf(0) == 1 && stepOf(19) == 1 && stepOf(20) == 2 && stepOf(59) == 3 && stepOf(60) == 4 && stepOf(79) == 4 && stepOf(80) == 5 && stepOf(100) == 5);
        // TST-new_x1_table_in_use: Without the app's table the one in use is the new X1's, with its percents asserted in this block, another check in this block shows that a damaged one changes nothing, and test_logging in test_charge_curve.py compares it with the measured file; only the reading of the stored file at the start, loadTable() in main.cpp, is not covered. Verifies RUL-table_of_a_new_x1.
        CHECK(!chargeTable.own() && chargeTable.crc() == 0 && chargeTable.drain() == DRAIN_DEFAULT && chargeTable.top() == 4320);
        auto message = [](std::vector<uint8_t> p, uint16_t drain, uint8_t flags, uint16_t first = 3300) {
            std::vector<uint8_t> m = {MSG_TABLE, flags, (uint8_t)drain, (uint8_t)(drain >> 8), (uint8_t)first, (uint8_t)(first >> 8), (uint8_t)p.size()};
            m.insert(m.end(), p.begin(), p.end()); const uint16_t c = crc16(m.data(), m.size()); m.push_back((uint8_t)c), m.push_back((uint8_t)(c >> 8)); return m; };
        std::vector<uint8_t> line; for (int i = 0; i <= 100; i++) line.push_back((uint8_t)i); // 1 % every 10 mV
        // TST-app_table_taken_2: A message of this layout is taken by the X1 with its two flags, each told from the other, its drain, its steps and its percents, and any bit damaged refuses it. Verifies RUL-msg_04_table.
        { ChargeTable q; auto m2 = message(line, 212, 2); CHECK(q.take(m2.data(), m2.size()) && q.measured() && !q.fullRun() && !ChargeTable().measured()); }
        { ChargeTable q; auto m1 = message(line, 212, 1); CHECK(q.take(m1.data(), m1.size()) && q.fullRun() && !q.measured()); }
        // TST-app_table_taken: A table message carrying a drain of 212 is taken and the table then gives 212 as its drain. Verifies RUL-drain_from_the_app.
        const auto good = message(line, 212, 1); ChargeTable t; CHECK(good.size() == 110 && t.take(good.data(), good.size()) && t.own() && t.fullRun() && t.drain() == 212 && t.top() == 4300 && t.crc());
        // TST-table_step_every_10_mv: A table of 1 % every 10 mV reads 0 % at 3300 mV, 50 % at 3800, 99 % at 4299 and 100 % at its last step, and a check in this block shows that one starting elsewhere, or not running from 0 to 100 %, is refused. Verifies RUL-table_percent_every_10_mv.
        CHECK(t.percent(3300) == 0 && t.percent(3800) == 50 && t.percent(3809) == 50 && t.percent(4300) == 100 && t.percent(4299) == 99);
        const uint16_t was = t.crc(); int through = 0;
        for (size_t i = 0; i < good.size(); i++) for (int b = 0; b < 8; b++) { auto bad = good; bad[i] ^= (uint8_t)(1 << b); through += t.take(bad.data(), bad.size()); }
        for (size_t n = 0; n < good.size(); n++) through += t.take(good.data(), n);
        CHECK(!through && t.crc() == was);
        auto no = [&](std::vector<uint8_t> p, uint16_t d = 200, uint16_t first = 3300) { auto m = message(p, d, 0, first); return !t.take(m.data(), m.size()); };
        auto dip = line; dip[50] = 48; auto low = line; low[0] = 1; auto cut = line; cut.pop_back(); auto over = line; over.back() = 101;
        CHECK(no(dip) && no(low) && no(cut) && no(over) && no(line, 0) && no(line, 200, 3310) && no({}) && no({100}) && t.crc() == was);
        auto steep = message(line, 2000, 1); CHECK(t.take(steep.data(), steep.size())); // no limit on the drain
        ChargeTable none, a, b, c, d; auto ma = message(line, 200, 1), mb = message(line, 201, 0), mc = message(line, 202, 0), md = message(line, 201, 1);
        a.take(ma.data(), ma.size()), b.take(mb.data(), mb.size()), c.take(mc.data(), mc.size()), d.take(md.data(), md.size());
        // TST-table_kept_once_a_day_2: The first table from the app is to be kept at once, on whatever day and though it differs from the new X1's by a drain of 0.5 % alone, and in the next check a later one only on another day and for 1 % or more. Verifies RUL-table_written_once_a_day.
        std::vector<uint8_t> fresh103; for (int mv = 3300; mv <= none.top(); mv += 10) fresh103.push_back(none.percent(mv)); // the new X1's own percents
        ChargeTable close; auto mclose = message(fresh103, DRAIN_DEFAULT + 1, 0); CHECK(close.take(mclose.data(), mclose.size()) && close.top() == none.top());
        CHECK(ChargeTable::worthKeeping(none, 5, b, 5) && ChargeTable::worthKeeping(none, 5, close, 6) && ChargeTable::worthKeeping(none, 5, close, 5));
        CHECK(ChargeTable::worthKeeping(none, 0, b, 5) && !ChargeTable::worthKeeping(a, 5, a, 9) && !ChargeTable::worthKeeping(a, 5, none, 9));
        // TST-table_kept_once_a_day: A table changed by 1 % is not worth writing on the day of the last writing and is on the next (TST-table_kept_once_a_day_2: the first from the app at once; TST-full_run_table_kept_at_once: one from a full run on the same day). Verifies RUL-table_written_once_a_day.
        CHECK(!ChargeTable::worthKeeping(a, 5, b, 6) && ChargeTable::worthKeeping(a, 5, c, 6) && !ChargeTable::worthKeeping(a, 5, c, 5)); // 0.5 %; 1 %; the same day
        // TST-full_run_table_kept_at_once: A table from a full run is worth writing on the same day as the last one and for a change under 1 %. Verifies RUL-table_full_run_at_once.
        CHECK(ChargeTable::worthKeeping(a, 5, d, 5)); // from a full run: at once
        chargeTable.reset();
    }
    // TST-nag_and_its_asks: The nag past 80 % and its asks to the phone, a second at a time. Verifies RUL-nag_two_beeps, RUL-nag_five_beeps, RUL-nag_marks_only_upward, RUL-ask_at_80, RUL-ask_every_10_min, RUL-no_phone_is_leave.
    if (part()) { // the nag past 80 % (RUL-nag_two_beeps, RUL-nag_five_beeps, RUL-nag_marks_only_upward) and its asks to the phone (RUL-ask_at_80, RUL-ask_every_10_min, RUL-no_phone_is_leave), a second at a time
        struct Sim { // an ask's window lasts `win` s; `leave` is the phone's answer in it, -1 no phone
            ChargeNag n; bool window = false; uint32_t windowEnd = 0, win = 60; int leave = -1; std::string log; // "A4@t" an ask, "2@t", "5@t" the beeps
            void run(uint32_t from, uint32_t to, const std::function<uint8_t(uint32_t)> &pct, bool logger = false, bool full = false) {
                for (uint32_t t = from; t < to; t++) {
                    if (window && t >= windowEnd) { window = false; if (leave < 0) n.unanswered(); }
                    const ChargeNag::Step st = n.update(t, pct(t), logger, full, window);
                    if (st.ask) { log += "A" + std::to_string(st.ask) + "@" + std::to_string(t) + " "; window = true, windowEnd = t + win; if (leave >= 0) n.answered((uint8_t)leave); }
                    if (st.beeps) log += std::to_string(st.beeps) + "@" + std::to_string(t) + " ";
                }
            }
        };
        const auto rising = [](uint32_t t) { return (uint8_t)std::min<uint32_t>(100, 70 + t / 60); }; // 80 % at 600 s, 85 % at 900 s
        { // no phone: quiet through the 80 % window, then two beeps a minute, past 85 % five every 10 s
            Sim s; s.run(0, 1000, rising); std::string want = "A4@600 2@660 2@720 2@780 2@840 "; for (int t = 900; t < 1000; t += 10) want += "5@" + std::to_string(t) + " ";
            // TST-nag_past_80: With the logger off the nag begins past 80 % and goes on aloud and red, TST-nag_marks_only_upward shows that a reading back under 80 % does not end it, and TST-off_unplugged_dark that unplugged the light is dark. Verifies RUL-nag_until_unplugging, RUL-nag_two_beeps, RUL-nag_five_beeps, RUL-asks_before_a_noise, RUL-ask_at_80, RUL-nag_starts_after_window.
            CHECK(s.log == want); CHECK(s.n.past() && s.n.aloud() && s.n.red(false) && s.n.noise() && !s.n.nagOff());
            s.log.clear(); s.run(1000, 1300, rising); CHECK(s.log.find("5@1190 A5@1200 5@1260 5@1270 ") != std::string::npos); // asked again at 10 min; held while its window is open
            CHECK(s.n.secondsPast() == 1299 - 600);
        }
        { // Do Not Disturb: the light alone; the phone away at a later ask is leave to nag
            // TST-no_beep_without_leave: When the phone's answer allows no noise the nag asks and shows its light, and never beeps. Verifies RUL-nag_beeps_with_leave, RUL-ask_every_10_min, RUL-answer_is_the_leave.
            Sim s; s.leave = 0; s.run(0, 1300, rising); CHECK(s.log == "A4@600 A5@1200 " && s.n.past() && s.n.red(false) && !s.n.aloud() && !s.n.noise());
            s.leave = -1; s.log.clear(); s.run(1300, 1900, rising); CHECK(s.log == "A5@1800 5@1860 5@1870 5@1880 5@1890 "); CHECK(s.n.aloud());
            // TST-leave_in_force_until_answer: The beeps in force go on until the next ask and its answer, and stay held while that ask's window is open. Verifies RUL-in_force_until_answer.
            s.leave = LEAVE_NOISE; s.log.clear(); s.run(1900, 2500, rising); CHECK(s.log.find("A5@2400 5@2460 ") != std::string::npos && s.log.find("5@1900 ") == 0); // what is in force goes on until the answer
        }
        { // the nag off: no sound, the light red; full, green steady and silent to the unplugging, a nag on no longer undoing it
            // TST-nag_off_no_sound: With the leave saying the nag is off, the X1 passes 80 and 85 % and asks the phone without one beep. Verifies RUL-app_nag_off_silences.
            Sim s; s.leave = LEAVE_NOISE | LEAVE_NAG_OFF; s.run(0, 1300, rising); CHECK(s.log == "A4@600 A5@1200 " && s.n.nagOff() && s.n.nagOffSeen() && !s.n.aloud());
            // TST-nag_light_red_but_full_nag_off: Past 80 % with the nag off the light is still the red one, and only full with the nag off it is not; TST-no_beep_without_leave shows it red in Do Not Disturb and TST-nag_light_red_fast that it flashes fast. Verifies RUL-nag_light_always, RUL-full_green_with_nag_off, CON-app_nag_off_light_stays.
            CHECK(s.n.red(false) && !s.n.red(true)); // full with the nag off: green steady
            s.log.clear(); s.run(1300, 1321, rising, false, true); CHECK(s.log.empty() && s.n.nagOff() && !s.n.red(true) && !s.n.aloud());
            // TST-nag_off_holds_once_full: After full an answer with the nag on leaves the nag off and silent, and a check under TST-nag_off_kept_to_unplugging shows that before full it turns it on again. Verifies RUL-nag_off_holds_once_full.
            s.n.answered(LEAVE_NOISE); CHECK(s.n.nagOff() && !s.n.aloud()); // the app re-ticked at full: the nag off holds
        }
        { // the nag on before full: a nag off given while full is taken (silence at full), and holds
            // TST-full_nag_on_stays_red: Full with the nag on the light is still the red one, and a check under TST-nag_light_red_fast shows that it goes before full's green. Verifies CON-nag_full_stays_red.
            Sim s; s.leave = LEAVE_NOISE; s.run(0, 1300, rising); s.log.clear(); s.run(1300, 1311, rising, false, true); CHECK(s.n.aloud() && s.n.red(true));
            s.n.answered(LEAVE_NOISE | LEAVE_NAG_OFF); CHECK(s.n.nagOff() && !s.n.aloud() && !s.n.red(true));
        }
        { // plugged in past 80 %: nothing in the first minute, then the 80 % window
            // TST-nag_not_in_first_minute: Plugged in at 90 % nothing happens until second 60, when the ask comes. Verifies RUL-nag_marks_not_first_minute.
            Sim s; s.run(0, 62, [](uint32_t) { return (uint8_t)90; }); CHECK(s.log == "A4@60 ");
            // TST-no_beep_before_80: Fifty minutes on the cable at 79 % give no beep and no ask. Verifies CON-no_beep_before_80.
            Sim b; b.run(0, 3000, [](uint32_t) { return (uint8_t)79; }); CHECK(b.log.empty() && !b.n.past() && !b.n.red(true)); // no beep, no ask before 80 %
        }
        { // logging on the cable: no ask, no sound, but the mark passed; switched off, asked at once
            Sim s; s.run(0, 1000, rising, true); CHECK(s.log.empty() && s.n.past() && !s.n.aloud() && s.n.secondsPast() == 399);
            s.run(1000, 1100, rising); CHECK(s.log == "A4@1000 5@1060 5@1070 5@1080 5@1090 ");
        }
        { // only upward: a reading back under 80 % does not end it
            // TST-nag_marks_only_upward: A charge going back and forth between 79 and 80 % passes the mark once and the two beeps a minute go on; at a second that reads 79 % the mark is still passed, the light red and the time past it counted from its first second. Verifies RUL-nag_marks_only_upward.
            Sim s; s.run(0, 760, [](uint32_t t) { return (uint8_t)(t < 600 ? 75 : t % 2 ? 79 : 80); }); CHECK(s.log == "A4@600 2@660 2@720 ");
            CHECK(s.n.past() && s.n.red(false) && s.n.secondsPast() == 759 - 600); // its last second, 759, read 79 %
        }
        { // the window cannot open: the nag starts at once
            Sim s; s.win = 0; s.run(0, 662, rising); CHECK(s.log == "A4@600 2@601 2@661 ");
        }
        ChargeNag n; n.answered(LEAVE_NAG_OFF); n.plugged(); CHECK(n.noise() && !n.nagOff() && !n.nagOffSeen() && !n.past()); // a new charge: leave to nag
    }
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
    const auto drainTable = [](uint16_t drain) { // 1 % every 10 mV: 3700 mV is 40 %
        uint8_t t[ChargeTable::HEAD + 101 + 2] = {MSG_TABLE, 0, (uint8_t)drain, (uint8_t)(drain >> 8), (uint8_t)ChargeTable::FIRST, (uint8_t)(ChargeTable::FIRST >> 8), 101};
        for (uint8_t i = 0; i <= 100; i++) t[ChargeTable::HEAD + i] = i;
        const uint16_t s = crc16(t, sizeof t - 2); t[sizeof t - 2] = (uint8_t)s, t[sizeof t - 1] = (uint8_t)(s >> 8); return chargeTable.take(t, sizeof t); };
    if (part()) { // the charging curve: the X1's own, a new one's; the app's taken, damaged ones not; the lookups
        const ChargeTable inUse = chargeTable; const auto near = [](double a, double b) { return fabs(a - b) < 1e-6; }; double from, to; bool exact;
        // TST-new_x1_curve_in_use: With none from the app the curve in use is the X1's own, CRC 0, 11270 s from empty to full (its values against the measured file: TST-curve_same_in_all_three). Verifies RUL-curve_of_a_new_x1.
        ChargeCurve c; CHECK(!c.own() && c.crc() == 0 && c.full() == 11270 && near(c.seconds(50), 3797) && near(c.seconds(51), 3878) && near(c.percent(6418), 80));
        CHECK(c.bounds(4200, from, to, exact) && exact && c.percent(from) > 20 && c.percent(from) < 24 && c.percent(to) > 50 && c.percent(to) < 54 && !c.bounds(4350, from, to, exact)); // flat in the middle, and from 4.35 V the clock alone
        CHECK(c.bounds(3800, from, to, exact) && !exact && near(from, 0) && near(to, 145)); // before its first voltage
        CHECK(drainTable(184) && c.full() == 11270); // whatever the drain
        // TST-curve_message_of_51_points: A curve's message is 157 bytes, 51 points of 3 bytes, and is taken (checks under TST-curve_from_empty_to_full: a point every 2 %). Verifies RUL-curve_51_points.
        const auto good = Curve().message(); CHECK(good.size() == 157 && ChargeCurve::BYTES == 157 && c.take(good.data(), good.size()) && c.own() && c.crc() == (good[155] | good[156] << 8) && c.crc() && c.full() == 21000);
        // TST-curve_from_empty_to_full: The curve in use runs from 0 s at 0 % to its last second at 100 % and is held within them (that its end is the charger's "done" is a definition). Verifies RUL-curve_empty_to_done.
        CHECK(near(c.seconds(0), 0) && near(c.seconds(1), 100) && near(c.seconds(51), 5200) && near(c.seconds(80), 11000) && near(c.seconds(99), 20500) && near(c.seconds(100), 21000) && near(c.seconds(-1), 0) && near(c.seconds(101), 21000));
        CHECK(near(c.percent(0), 0) && near(c.percent(50), 0.5) && near(c.percent(5100), 50.5) && near(c.percent(20750), 99.5) && near(c.percent(21000), 100) && near(c.percent(-5), 0) && near(c.percent(1e9), 100));
        bool back = true; for (int i = 0; i <= 1000; i++) back &= near(c.percent(c.seconds(i / 10.0)), i / 10.0); CHECK(back);
        CHECK(c.stepSeconds(0) == 200 && c.stepSeconds(4999) == 200 && c.stepSeconds(5000) == 400 && c.stepSeconds(21000) == 1000);
        const uint16_t was = c.crc(); int through = 0;
        for (size_t i = 0; i < good.size(); i++) for (int b = 0; b < 8; b++) { auto bad = good; bad[i] ^= (uint8_t)(1 << b); through += c.take(bad.data(), bad.size()); }
        for (size_t n = 0; n < good.size(); n++) through += c.take(good.data(), n);
        auto longer = good; longer.push_back(0); through += c.take(longer.data(), longer.size());
        Curve q; q.s[0] = 1; through += q.into(c); q = Curve(); q.s[20] = q.s[19]; through += q.into(c); q = Curve(); q.s[50] = 100; through += q.into(c); // not from 0, not rising, falling
        q = Curve(); q.v[20] = 48; through += q.into(c); q = Curve(); q.unknown(19, 19).v[20] = 47; through += q.into(c); // the voltage falling, over an unknown one too
        // TST-damaged_curve_refused: A curve with any bit damaged, cut short or too long, its seconds not from 0 or not rising, or its voltage falling is refused and the one in use stays (a check in this block: one with no voltage known is a good curve). Verifies RUL-curve_checked_for_damage.
        CHECK(!through && c.crc() == was && c.full() == 21000 && near(c.seconds(1), 100));
        ChargeCurve d; q = Curve(); CHECK(q.unknown(0, 50).into(d) && !d.bounds(3800, from, to, exact)); // no voltage known: a good curve
        // TST-curve_voltage_in_10_mv_steps: The voltages of the points are read as 10 mV steps from 3300 mV (TST-curve_message_of_51_points and TST-curve_from_empty_to_full: the seconds as 16 bits; a check under TST-damaged_curve_refused: 255 as not known). Verifies RUL-curve_point_fields.
        CHECK(c.bounds(3800, from, to, exact) && exact && near(from, 3400) && near(to, 4600)); // 40 %, 6 % to each side
        CHECK(c.bounds(3969, from, to, exact) && exact && !c.bounds(3970, from, to, exact) && !c.bounds(4100, from, to, exact)); // 30 mV below its last
        CHECK(c.bounds(3610, from, to, exact) && exact && near(from, 0) && near(to, 800));
        q = Curve(); for (int i = 20; i <= 24; i++) q.v[i] = 50; CHECK(q.into(d) && d.bounds(3830, from, to, exact) && near(from, 4000) && d.bounds(3770, from, to, exact) && near(to, 4800)); // flat: its first place, its last
        q = Curve(); CHECK(q.unknown(11, 29).into(d) && d.bounds(3750, from, to, exact) && !exact && near(from, 2000) && near(to, 7000)); // between points that are not neighbours
        q = Curve(); CHECK(q.unknown(0, 19).into(d) && d.bounds(3700, from, to, exact) && !exact && near(from, 0) && near(to, 4000)); // before the first known
        // TST-first_curve_kept_at_once: With none kept, the app's first curve is worth writing, on the day of the last writing too. Verifies RUL-curve_first_written_at_once.
        ChargeCurve none, other; q = Curve(); q.s[50]++; CHECK(q.into(other) && ChargeCurve::worthKeeping(none, 0, c, 5) && ChargeCurve::worthKeeping(none, 5, c, 5) && !ChargeCurve::worthKeeping(c, 5, none, 9) && !ChargeCurve::worthKeeping(c, 5, c, 9));
        // TST-curve_kept_once_a_day: A curve that differs by one second in one point is worth writing on the next day (a check under TST-first_curve_kept_at_once: the same curve is not). Verifies RUL-curve_written_when_differs, RUL-curve_written_once_a_day.
        CHECK(!ChargeCurve::worthKeeping(c, 5, other, 5) && ChargeCurve::worthKeeping(c, 5, other, 6)); // the same day; the next
        c.reset(); CHECK(!c.own() && c.crc() == 0); chargeTable = inUse;
    }
    // TST-charge_on_the_cable: The charge on the cable, its place on the charging curve from the charge before the plug. Verifies RUL-charge_on_the_cable, RUL-before_plug_first_that_applies, RUL-charge_result_replugged, RUL-gain_added_to_cycles, RUL-curve_entered_before_plug, RUL-curve_walked_by_clock, RUL-curve_bounded_by_voltage.
    if (part()) { // the charge on the cable: the place on the charging curve, from the charge before the plug (RUL-charge_on_the_cable, RUL-before_plug_first_that_applies, RUL-charge_result_replugged, RUL-gain_added_to_cycles, RUL-curve_entered_before_plug, RUL-curve_walked_by_clock, RUL-curve_bounded_by_voltage)
        const ChargeTable inUse = chargeTable; CHECK(drainTable(184));
        const auto line = [] { Curve q; for (int i = 0; i <= 50; i++) q.s[i] = (uint16_t)(332 * i); CHECK(q.unknown(0, 50).into(chargeCurve)); }; line(); // straight, 166 s a percent, no voltages
        const OffCable none, log{3600, false}, since{3600, true};
        { // where it enters
            ChargeCount c; CHECK(c.percent() == 255 && !c.resting());
            // TST-charge_before_plug_sources: The count enters at a reading on battery under 10 min old, else at the log's, else at the first on the cable, and at the count's last value when plugged in again before any reading (the checks in this block). Verifies RUL-before_plug_first_that_applies, RUL-before_plug_last_reading.
            c.plugged(true, 599, 3700, log, 3950); CHECK(c.percent() == 40 && !c.estimate()); // a reading on battery under 10 min old
            c = ChargeCount(); c.plugged(true, 600, 3700, log, 3950); CHECK(c.percent() == 30 && !c.estimate()); // older: the log's
            // TST-woken_by_cable_takes_log: With no reading since the start the charge before the plug is the log's reading off the cable, no estimate, and another check, of offCable(), shows that the log gives its newest one. Verifies RUL-before_plug_from_log.
            c = ChargeCount(); c.plugged(false, 0, 0, log, 3950); CHECK(c.percent() == 30 && !c.estimate()); // woken by the cable
            // TST-log_reading_with_cable_since: The log's reading with the cable in since is taken as an estimate, and another check, of offCable(), shows that the log tells of the cable after a start in the middle of a charge. Verifies RUL-before_plug_log_estimate.
            c = ChargeCount(); c.plugged(false, 0, 0, since, 3950); CHECK(c.percent() == 30 && c.estimate()); // started in the middle of a charge
            // TST-first_reading_on_cable: With no reading in the log 3950 mV on the cable is 65 % by the table, nothing taken off. Verifies RUL-before_plug_from_cable, RUL-before_plug_cable_estimate.
            c = ChargeCount(); c.plugged(false, 0, 0, none, 3950); CHECK(c.percent() == 65 && c.estimate()); // none: the first on the cable
            // TST-done_is_100_percent: Once told that the charge is full, the charge told is 100 % and no estimate (a check under TST-charge_told_never_falls: from 99 %, and through a later top-up); how full is recognised is in main.cpp, chargeFull(). Verifies RUL-charge_told_100_when_done.
            c.at(1660, true, false, false, 3950); CHECK(c.percent() == 75 && c.estimate()); c.at(1661, false, false, true, 4260); CHECK(c.percent() == 100 && !c.estimate()); // full is known
            c = ChargeCount(); c.plugged(true, 0, 3700, none, 3950); c.at(1660, true, false, false, 3950); c.unplugged(27, 0, false);
            // TST-replugged_before_any_reading: Plugged in again with no reading off the cable since, the charge before the plug is the count's last 50 % and not the 40 % of the older reading nor the 30 % of the log. Verifies RUL-before_plug_replugged.
            c.replugged(); c.plugged(false, 30, 3700, log, 4000); CHECK(c.percent() == 50 && !c.estimate() && c.before().percent() == 50); // no reading since: the count's last, not the one from before it
            c.at(332, true, false, false, 3950); CHECK(c.percent() == 52);
            c = ChargeCount(); c.plugged(false, 0, 0, none, 3950); c.unplugged(0, 0, false); c.replugged(); c.plugged(false, 0, 0, log, 4000); CHECK(c.percent() == 65 && c.estimate()); // an estimate stays one
        }
        { // by the second, never down, 99 until full
            // TST-charge_on_the_cable_2: From 40 % before the plug the charge goes to 41 % after the curve's 166 s, with the cable's voltage unchanged; that this count is the charge told on the cable is percent() in main.cpp. Verifies RUL-charge_on_the_cable, RUL-curve_entered_before_plug, RUL-curve_walked_by_clock.
            ChargeCount c; c.plugged(true, 0, 3700, none, 3950); c.at(165, true, false, false, 3950); CHECK(c.percent() == 40); c.at(166, true, false, false, 3950); CHECK(c.percent() == 41 && c.busy() == 166);
            // TST-idle_charger_place_stands: With the charger idle for many seconds the charge and the busy seconds stand, and go on from there when it is busy again (a check under TST-place_bounded_by_voltage: the place itself). Verifies RUL-curve_idle_place_stands.
            c.at(1000, false, false, false, 3950); CHECK(c.percent() == 41 && c.busy() == 166); c.at(1166, true, false, false, 3950); CHECK(c.percent() == 42 && c.busy() == 332); // the charger idle: it stands
            c.at(900, true, false, false, 3950); CHECK(c.percent() == 42 && c.busy() == 332); // seconds that go back
            // TST-charge_told_stops_at_99: Walked past the curve's end without the charger done, the charge told stays at 99 % (a check under TST-charge_told_never_falls: already 100 % before the plug, it stays 100 %). Verifies RUL-charge_told_stops_at_99.
            c = ChargeCount(); c.plugged(true, 0, 3700, none, 3950); bool same = true; for (uint32_t t = 0; t <= 12000; t++) c.at(t, true, false, false, 3950), same &= c.percent() == std::min<uint32_t>(99, 40 + t / 166); CHECK(same && c.percent() == 99); // a second at a time as in one step
            CHECK(Curve().into(chargeCurve)); c = ChargeCount(); c.plugged(true, 0, 3700, none, 3950); bool up = true; uint8_t was = 0;
            // TST-charge_told_never_falls: Over 60000 s of changing voltage, charger and logger the charge told never goes down (a check under TST-place_bounded_by_voltage: not when the voltage brings the place back either). Verifies RUL-charge_told_never_falls.
            for (uint32_t t = 0; t < 60000; t++) { c.at(t, t % 7 > 0, t % 5000 > 4000, false, 3600 + rand() % 500); up &= c.percent() >= was && c.percent() <= 99; was = c.percent(); } CHECK(up && was >= 65); // 67 to 71, by 1500 seeds
            c.at(90000, true, false, false, 4100); CHECK(c.percent() == 99); line();
            c.at(90001, false, false, true, 4260); CHECK(c.percent() == 100); c.at(90100, true, false, false, 4200); CHECK(c.percent() == 100); // the charger topping up
            c = ChargeCount(); c.plugged(true, 0, 4300, none, 4300); c.at(600, true, false, false, 4300); CHECK(c.percent() == 100); // full before the plug
        }
        { // along the bent curve, no voltage told by it; the logger on, less the drain
            CHECK(Curve().unknown(0, 50).into(chargeCurve)); const auto after = [&](uint32_t t, bool logger) { ChargeCount c; c.plugged(true, 0, 3700, none, 3950); for (uint32_t i = 1; i <= t; i++) c.at(i, true, logger, false, 3700); return (int)c.percent(); };
            const int want[][2] = {{99, 40}, {100, 41}, {999, 49}, {1000, 50}, {1199, 50}, {1200, 51}, {1400, 52}, {6999, 79}, {7000, 80}, {7499, 80}, {7500, 81}, {16499, 98}, {16500, 99}, {17000, 99}};
            for (auto &w : want) CHECK(after((uint32_t)w[0], false) == w[1]);
            // TST-curve_walked_less_the_drain: With the logger on the percents come later by the drain, at the seconds worked out from the curve's gain less the drain. Verifies RUL-curve_walk_logger_on.
            CHECK(after(1053, true) == 49 && after(1054, true) == 50 && after(1499, true) == 51 && after(1500, true) == 52); // 1.84 % an hour off 36 %, then off 18
            ChargeCount c; c.plugged(true, 0, 3700, none, 3950); c.at(1054, true, true, false, 3950); c.at(1054 + 200, true, false, false, 3950); CHECK(c.percent() == 51); // off again: what was given stays
            // TST-place_goes_back_under_high_drain: With the logger on and a drain above the curve's gain, the place goes back from 90 % to where the two are equal, at 80 %. Verifies RUL-curve_place_goes_back.
            drainTable(1500); c = ChargeCount(); c.plugged(true, 0, 4200, none, 4200); c.at(5000, true, true, false, 4200); CHECK(c.percent() == 90 && c.place() < chargeCurve.seconds(81) && c.place() > chargeCurve.seconds(79)); drainTable(184); // 15 % an hour: more than the last part gives, less than the one before: the place settles at 80 %, the charge told stands
        }
        { // bounded by the voltage: 3800 mV is 34 to 46 % of the curve
            CHECK(Curve().into(chargeCurve)); const auto at = [&](int rest, uint32_t t, bool busy, bool logger, int mv) { ChargeCount c; c.plugged(true, 0, rest, none, 3950); c.at(t, busy, logger, false, mv); return c.percent() * 100000 + (int)lround(c.place()); };
            // TST-place_bounded_by_voltage: A place ahead of the voltage is brought back to the voltage plus 30 mV (other checks in this block: one behind it is brought up; not before 120 s; not with the charger idle or the logger on; not in the last 30 mV; not where no voltage is known). Verifies RUL-curve_bounded_by_voltage.
            CHECK(at(3700, 1400, true, false, 3800) == 4604600); // ran ahead to 52 %
            CHECK(at(3700, 120, true, false, 3900) == 5405800); // lags, at 41 %
            CHECK(at(3700, 119, true, false, 3900) == 4104119); // not in the first 120 s
            CHECK(at(3700, 120, false, false, 3900) == 4004000 && at(3700, 120, true, true, 3900) / 100000 == 41); // the charger idle; the logger on
            CHECK(at(3700, 120, true, false, 3969) == 6708560 && at(3700, 120, true, false, 3970) == 4104120 && at(3700, 120, true, false, 4100) == 4104120); // the last 30 mV
            CHECK(at(3700, 400, true, false, 3810) == 4404400); // within: the seconds alone
            ChargeCount c; c.plugged(true, 0, 3700, none, 3950); c.at(1400, true, false, false, 3800); c.at(1401, true, false, false, 3700); CHECK(c.percent() == 46 && lround(c.place()) == 2600 && !c.estimate()); // the place falls, the charge told does not
            c.at(1501, true, false, false, 3720); CHECK(lround(c.place()) == 2700); // walked on from there
            CHECK(Curve().unknown(0, 50).into(chargeCurve) && at(3700, 1400, true, false, 3800) == 5205400); // no voltage known
            // TST-place_held_between_known_points: With the points between not known, a place within the two known ones is left as it is and one beyond them is brought to the known point (checks under TST-curve_voltage_in_10_mv_steps: the bounds themselves, before the first known point too). Verifies RUL-curve_held_between_known.
            CHECK(Curve().unknown(11, 29).into(chargeCurve) && at(3700, 130, true, false, 3750) == 4104130 && at(4000, 130, true, false, 3750) == 7007000); // known on both sides: held between them
        }
        { // a charge before the plug that was an estimate: the voltage's place in its stead
            CHECK(Curve().into(chargeCurve)); ChargeCount c; c.plugged(false, 0, 0, since, 3800); c.at(119, true, false, false, 3800); CHECK(c.percent() == 31 && c.estimate() && c.before().estimate);
            // TST-estimate_replaced_by_voltage: At 120 s an estimated charge before the plug becomes the place the voltage gives and is no estimate any longer. Verifies RUL-curve_replaces_estimate.
            c.at(120, true, false, false, 3800); CHECK(c.percent() == 34 && c.before().percent() == 34 && !c.before().estimate && !c.estimate() && lround(c.place()) == 3400);
            c.at(320, true, false, false, 3800); CHECK(c.percent() == 36 && c.before().percent() == 34);
            // TST-guess_too_high_falls_once: A guessed 65 % falls to the voltage's 46 % at 120 s (a check in this block: a still lower voltage a second later does not lower it again). Verifies RUL-charge_told_falls_once.
            c = ChargeCount(); c.plugged(false, 0, 0, none, 3950); CHECK(!c.at(119, true, false, false, 3800) && c.percent() == 65 && c.estimate()); CHECK(c.at(120, true, false, false, 3800) && c.before().percent() == 46 && !c.before().estimate && c.percent() == 46 && !c.estimate()); // a guess told too high falls, once, to the voltage's place
            CHECK(!c.at(121, true, false, false, 3700) && c.percent() == 46); // and never again: the place may go back, the charge told stands
            // TST-nag_marks_begin_again: After the fall the nag is no longer past 80 %, its light is out, and passing 80 % again asks the phone anew (TST-guess_too_high_falls_once: the count reports the fall; that the one leads to the other is in main.cpp, everySecond()). Verifies RUL-nag_marks_begin_again.
            { ChargeNag n; n.plugged(); n.update(60, 85, false, false, false); CHECK(n.past() && n.red(false)); n.answered(LEAVE_NAG_OFF); n.lowered(); CHECK(!n.past() && !n.red(false) && n.nagOff()); CHECK(n.update(200, 81, false, false, false).ask == CAUSE_AT_80); } // the nag's marks begin again, the leave kept
            c = ChargeCount(); c.plugged(false, 0, 0, since, 3800); c.at(120, true, true, false, 3800); CHECK(c.before().estimate); c.at(121, true, false, false, 3980); CHECK(c.before().estimate); // the logger on; the last 30 mV
            // TST-estimate_kept_between_unknown_points: With the voltage between two known points that are not neighbours the charge before the plug stays an estimate and the charge told stays (a check under TST-curve_voltage_in_10_mv_steps: before the first known point the bounds are marked not exact likewise). Verifies RUL-curve_unknown_keeps_estimate.
            CHECK(Curve().unknown(11, 29).into(chargeCurve)); c = ChargeCount(); c.plugged(false, 0, 0, since, 3750); c.at(130, true, false, false, 3750); CHECK(c.before().estimate && c.percent() == 31); // no place told, only its bounds
        }
        { // a table or a curve that comes during the charge: used for the whole of it, the charge told not down
            line(); chargeTable = inUse; ChargeCount c; c.plugged(true, 0, 3700, none, 3950); const uint8_t old = c.percent(); CHECK(old != 40 && c.before().percent() == old);
            // TST-table_during_the_charge: Another table taken during the charge changes the charge before the plug, read as 3700 mV, to 40 % by the new table, in the count and in the result. Verifies RUL-before_plug_kept_as_voltage, RUL-curve_place_as_seconds.
            CHECK(drainTable(184) && c.before().percent() == 40); c.at(166, true, false, false, 3950); CHECK(c.percent() == std::max<int>(old, 41)); c.unplugged(3, 0, false); CHECK(c.rested(3710).before == 40 && c.result().after == 41);
            c = ChargeCount(); c.plugged(true, 0, 3700, none, 3950); c.at(1000, true, false, false, 3950); CHECK(c.percent() == 46 && Curve().unknown(0, 50).into(chargeCurve)); c.at(1200, true, false, false, 3950); CHECK(c.percent() == 51);
            line(); c.at(1201, true, false, false, 3950); CHECK(c.percent() == 51 && lround(c.place()) == 40 * 166 + 1201);
        }
        { // the nag's marks crossed by the count: from 70 %, 80 at 1660 s, 85 at 2490 s; from 82 % not in the first minute
            const auto first = [](int mv, uint8_t beeps) { ChargeCount c; ChargeNag n; c.plugged(true, 0, mv, OffCable(), mv + 280); n.plugged();
                for (uint32_t t = 0; t < 4000; t++) { c.at(t, true, false, false, mv + 280); const ChargeNag::Step st = n.update(t, c.percent(), false, false, false); if (beeps ? st.beeps == beeps : st.ask > 0) return (long)t; } return -1L; };
            // TST-nag_marks_by_the_count: With the charge counted along the curve from 70 % the ask comes at the second the count reaches 80 % and the five beeps when it reaches 85 %. Verifies RUL-nag_marks_counted_charge.
            CHECK(first(4000, 0) == 1660 && first(4000, 2) == 1661 && first(4000, 5) >= 2490 && first(4000, 5) <= 2500 && first(4120, 0) == 60);
        }
        const auto charge = [](ChargeCount &c, uint32_t s) { c.at(s, true, false, false, 3950); c.unplugged(s / 60, 0, false); };
        { // plugged in again within the minute: counted by the count, an estimate; then from the count
            Cycles y; ChargeCount c; c.plugged(true, 0, 3700, none, 3950); charge(c, 4980); CHECK(c.result().after == 70 && !c.result().afterEstimate && c.resting());
            // TST-replugged_within_the_minute: Plugged in again before the reading a minute after, the result is the 70 % counted, marked an estimate, and its gain is added. Verifies RUL-charge_result_replugged.
            CHECK(y.add(c.replugged()) && !c.resting() && y.cycles() == 30 && y.last().after == 70 && y.last().afterEstimate && !y.last().beforeEstimate);
            c.plugged(false, 5020, 3700, none, 4000); charge(c, 4000); CHECK(c.percent() == 94); y.add(c.rested(4100)); CHECK(!c.resting() && !c.result().afterEstimate && y.cycles() == 40);
        }
        { // the file: due at the reading a minute after, for a charge that counts, and only then
            Cycles y; ChargeCount c; c.plugged(true, 0, 3700, none, 3950); charge(c, 830); CHECK(c.result().after == 45);
            CHECK(!y.add(c.rested(3749)) && y.cycles() == 0 && !y.last().counted && y.last().after == 44); // 5 % by the count, 4 by the reading
            c.plugged(true, 0, 3700, none, 3950); charge(c, 830); CHECK(y.add(c.rested(3750)) && y.cycles() == 5 && y.last().counted && y.last().minutes == 13);
        }
        chargeTable = inUse; chargeCurve.reset();
    }
    // TST-cycles_and_their_file: The cycles and their file, and the serial line that sets them. Verifies RUL-gain_added_to_cycles, RUL-cycles_in_hundredths, RUL-cycles_one_small_file, RUL-serial_sets_cycles, RUL-serial_cycles_digits, RUL-serial_cycles_keep_last_charge.
    if (part()) { // the cycles and their file (RUL-gain_added_to_cycles, RUL-cycles_in_hundredths, RUL-cycles_one_small_file)
        Cycles c; CHECK(c.cycles() == 0 && !c.hasLast());
        ChargeRecord r; r.before = 50, r.after = 54, r.minutes = 12;
        CHECK(!c.add(r) && c.cycles() == 0 && c.hasLast() && !c.last().counted && c.last().after == 54); // 4 %: not counted, nothing written
        // TST-gain_of_five_percent_counts: A gain of 5 % is added to the cycles, one of 4 % is neither added nor to be written, nor is a loss (two other checks in this block). Verifies RUL-gain_added_to_cycles.
        r.after = 55; CHECK(c.add(r) && c.cycles() == 5 && c.last().counted); // 5 %: counted
        // TST-cycles_in_hundredths: A gain of 51 % after one of 5 % makes 56 hundredths of a cycle. Verifies RUL-cycles_in_hundredths.
        r.before = 30, r.after = 81; CHECK(c.add(r) && c.cycles() == 56);
        r.before = 60, r.after = 50; CHECK(!c.add(r) && c.cycles() == 56); // a loss, logging on the cable
        r.before = 255, r.after = 90; CHECK(!c.add(r));
        { // the serial line that sets them (RUL-serial_sets_cycles, RUL-serial_cycles_digits, RUL-serial_cycles_keep_last_charge): the last charge stays
            // TST-cycles_command_digits: `C131`, `C0` and `C999999` are read as their hundredths, and a check in this block shows no digits, seven digits and anything else refused. Verifies RUL-serial_cycles_digits.
            uint32_t v = 7; CHECK(Cycles::command("C131", v) && v == 131 && Cycles::command("C0", v) && v == 0 && Cycles::command("C999999", v) && v == 999999);
            v = 7; for (const char *bad : {"C", "c131", "C1.31", "C131 ", " C131", "C-1", "C1000000", "C13x", "131", ""}) CHECK(!Cycles::command(bad, v) && v == 7);
            // TST-cycles_and_their_file_2: Setting 131 hundredths makes the cycles 131, and TST-cycles_command_digits shows the line `C131` read as that number. Verifies RUL-serial_sets_cycles, RUL-serial_cycles_keep_last_charge.
            Cycles s = c; s.set(131); CHECK(s.cycles() == 131 && s.hasLast() && s.last().after == c.last().after);
            uint8_t w[13]; s.write(w); Cycles back; CHECK(back.read(w, sizeof w) && back.cycles() == 131);
        }
        // the file byte by byte: 41.60 cycles; 52 -> 81 %, 89 min, 5 past 80 %, before the plug an estimate, counted
        uint8_t f[13] = {'Z', 0x40, 0x10, 0, 0, 52, 81, 89, 0, 5, 0, 1 | 8}; f[12] = crc8(f, 12); Cycles k;
        // TST-cycles_file_layout: The cycles and the last charge are read from one block of 13 bytes and written back the same, byte by byte (its name in the flash is CYCLES_FILE in main.cpp, seen only on the device). Verifies RUL-cycles_one_small_file.
        CHECK(CYCLES_BYTES == 13 && k.read(f, sizeof f) && k.cycles() == 4160 && k.last().before == 52 && k.last().after == 81 && k.last().minutes == 89 && k.last().past80 == 5 && k.last().beforeEstimate && !k.last().afterEstimate && !k.last().nagOff && k.last().counted);
        uint8_t g[13]; memset(g, 0xEE, sizeof g); k.write(g); CHECK(!memcmp(f, g, sizeof f));
        const auto nothing = [&](const uint8_t *b, size_t n) { return !k.read(b, n) && k.cycles() == 0 && !k.hasLast(); };
        int through = 0; for (int i = 0; i < 13 * 8; i++) { memcpy(g, f, 13), g[i / 8] ^= (uint8_t)(1 << i % 8); through += !nothing(g, 13); } for (size_t n = 0; n < 13; n++) through += !nothing(f, n); CHECK(!through);
        // a file of another layout, 30 bytes: nothing known, whole or its first 13 as the X1 reads it
        uint8_t o[30] = {'Y', 0x40, 0x10, 0, 0, 2, 180, 0, 200, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 52, 81, 89, 0, 5, 0, 1 | 8}; o[29] = crc8(o, 29); CHECK(nothing(o, 30) && nothing(o, 13));
        o[12] = crc8(o, 12); CHECK(nothing(o, 13));
    }
    if (part()) { // a line of the battery log: every field back, any damaged bit found, a blank place none
        LogLine l, m; uint8_t b[LINE_BYTES]; bool ok = true; int through = 0;
        for (int i = 0; i < 20000; i++) {
            l = LogLine(); l.kind = (LineKind)(1 + rand() % 3), l.a = (uint32_t)rand() & LOG_SECONDS_MAX;
            if (l.kind == LineKind::Reading) l.r = {(uint16_t)(rand() % 8192), (int16_t)(rand() % 9 ? rand() % 1023 - 400 : NO_TEMP), rand() % 2 > 0, rand() % 2 > 0, rand() % 2 > 0, rand() % 2 > 0, rand() % 2 > 0};
            else if (rand() % 4) l.utc = LOG_EPOCH + (uint32_t)rand() % LOG_NO_UTC;
            writeLine(l, b); ok &= readLine(b, m) && m.kind == l.kind && m.a == l.a && m.utc == l.utc && m.r.mv == l.r.mv && m.r.temp == l.r.temp && m.r.logger == l.r.logger &&
                                   m.r.plugged == l.r.plugged && m.r.charging == l.r.charging && m.r.rest == l.r.rest && m.r.loaded == l.r.loaded;
            b[rand() % 8] ^= (uint8_t)(1 << rand() % 8); through += readLine(b, m);
        }
        CHECK(ok && !through); memset(b, 0xFF, sizeof b); CHECK(!readLine(b, m)); writeLine(LogLine(), b); CHECK(readLine(b, m) && m.kind == LineKind::None);
        l = LogLine(); l.kind = LineKind::Reading, l.r.mv = 3812, l.r.temp = -57, l.r.logger = true, l.a = 3661; writeLine(l, b);
        printf("  a line for the app's tests, 3661 s, 3812 mV, -5.7 C, logging: "); for (uint8_t x : b) printf("%02X", x); printf("\n");
        // TST-log_line_known_bytes: A reading of known values gives the known bytes with type, A and B in their places, and a check in this block shows that any one damaged bit is found by the CRC-8. Verifies RUL-log_line_8_bytes, RUL-log_line_reading.
        const uint8_t known[8] = {0x30, 0x03, 0x93, 0x5D, 0xC8, 0xAB, 0xC0, b[7]}; CHECK(!memcmp(b, known, 8));
    }
    if (part()) { // which readings make a line: 10 mV on, 20 mV back, 0.2 degrees, a change of state, the hour
        LinePicker p; Reading r; r.mv = 4000, r.temp = 200, r.logger = true; uint32_t t = 0;
        auto step = [&](int mv, int temp = 200) { t += 10; r.mv = (uint16_t)mv, r.temp = (int16_t)temp; const bool d = p.due(t, r); if (d) p.taken(t, r); return d; };
        // TST-voltage_steps_and_reversals: Falling from 4000 mV no line is due at 3991 and one is at 3990, then at 3980. Verifies RUL-log_line_voltage_step, RUL-log_line_reversal.
        CHECK(step(4000) && !step(3991) && step(3990) && !step(4000) && !step(4009) && step(3980) && step(4000) && !step(3981) && step(4010) && !step(3991) && step(3990));
        CHECK(!step(3990, 201) && step(3990, 202) && !step(3990, 201) && step(3990, 200));
        CHECK(step(3985, 203) && !step(3981) == false); // a temperature's line at 3985 does not move the voltage's step: 3980 is still 10 below 3990
        // TST-line_every_hour: With nothing else changed no line is due 3599 s after the last and one is due at 3600 s. Verifies RUL-log_line_every_hour.
        r.logger = false; CHECK(p.due(t + 1, r)); p.taken(t + 1, r); CHECK(!p.due(t + 3600, r) && p.due(t + 3601, r));
        r.rest = true; CHECK(p.due(t + 2, r));
        Settled s; CHECK(s.add(4000) == 4000 && s.add(4010) == 4005); for (int i = 0; i < 6; i++) s.add(3900); CHECK(s.add(3900) == 3900); s.restart(); CHECK(s.add(3700) == 3700);
        // a day of logging, falling 19 mV an hour with 4 mV of noise, read every 10 s: two voltage lines an hour, no flicker
        p.restart(); Settled q; int lines = 0; for (uint32_t s2 = 0; s2 < 86400; s2 += 10) { Reading x; x.logger = true, x.temp = 250; x.mv = (uint16_t)q.add((int)(4200 - 19.0 * s2 / 3600) + rand() % 9 - 4); if (p.due(s2, x)) p.taken(s2, x), lines++; }
        CHECK(lines >= 45 && lines <= 60); printf("  a day's voltage: %d lines\n", lines);
    }
    if (part()) { // the log: boots, anchors, positions, a restart, the drive's file, the oldest lines going
        fresh(); CHECK(bl->id() == 0x1234 && bl->oldest() == 0 && bl->next() == 0);
        const uint32_t T = 1798000000; Reading r; r.mv = 4100, r.temp = 215, r.logger = true;
        auto csv = [&] { dr->snapshot(); for (auto &f : files()) if (f.name == "X1_battery.csv") return f.data; return std::string(); };
        CHECK(csv() == BatteryLog::heading());
        CHECK(bl->sample(30, r, 0) && bl->next() == 2 && bl->boot() == 1 && bl->sample(40, r, 0) && bl->next() == 2); // the boot's line first; then nothing due
        CHECK(bl->anchor(90, T + 90)); r.mv = 4089, r.temp = -3; CHECK(bl->sample(100, r, T + 100) && bl->next() == 4);
        boot(); CHECK(bl->id() == 0x1234 && bl->next() == 4 && bl->boot() == 1); r = Reading(); r.mv = 3700, r.plugged = r.charging = true; bl->sample(5, r, T + 500); CHECK(bl->boot() == 2 && bl->next() == 6);
        // TST-battery_file_whole_log: The root's X1_battery.csv has a row for each of the log's six lines after its heading, and TST-battery_file_row_width shows the same for a full log. Verifies RUL-battery_file.
        const std::string c = csv(); const size_t H = strlen(BatteryLog::heading()); CHECK(c.size() == H + 6 * BatteryLog::ROW);
        auto row = [&](size_t i) { return c.substr(H + i * BatteryLog::ROW, BatteryLog::ROW); };
        // TST-battery_file_rows: The first row is the first boot's own line, and a check under TST-log_line_seconds_since_start finds the second boot's line at the fifth. Verifies RUL-battery_file_oldest_first, RUL-battery_file_utc.
        CHECK(row(0) == "0000001,0000000,2026-12-23T04:26:40Z,B,    ,     ,   , , , , , \r\n");
        // TST-log_line_seconds_since_start: A reading kept 30 s after the start is shown with second 30 (a check under TST-boot_dated_by_last_anchor: the seconds begin again at 0 behind a new boot line after 48 days; TST-new_boot_after_a_load: the same after a load). Verifies RUL-log_line_seconds.
        CHECK(row(1).compare(0, 63, "0000001,0000030,2026-12-23T04:27:10Z,R,4100,+21.5," + std::to_string(1000 + percentOf(4100)).substr(1) + ",1,0,0,0,0") == 0);
        CHECK(row(2).find("2026-12-23T04:28:10Z,A,") == 16 && row(3).find(",R,4089,-00.3,") != std::string::npos && row(5).find(",R,3700,     ,") != std::string::npos && row(5).find(",0,1,1,0,0\r\n") != std::string::npos);
        CHECK(row(4).find("0000002,0000000,2026-12-23T04:34:55Z,B") == 0); // 500 s at its fifth second
        // a boot dated by its last anchor, the lines before it too: the receiver's own clock first, 40 s off, then a fix's
        fresh(); r = Reading(), r.mv = 4100, r.logger = true; bl->sample(1, r, 0); bl->anchor(2, T + 42); bl->anchor(60, T + 60); r.mv = 4080; bl->sample(3600, r, 0);
        boot(); r.mv = 4000; bl->sample(7, r, 0); // the next boot, with none
        { const std::string c2 = csv(); const char *want[] = {"04:26:40Z,B", "04:26:41Z,R", "04:26:42Z,A", "04:27:40Z,A", "05:26:40Z,R"};
          // TST-boot_dated_by_last_anchor: With two anchors 40 s apart in one boot, every line of it, those before the anchors included, is dated by the last one (the app's reader: dates() in BatteryLogTest.kt). Verifies RUL-log_dated_by_last_anchor.
          CHECK(c2.size() == H + 7 * BatteryLog::ROW); for (size_t i = 0; i < 5; i++) CHECK(c2.compare(H + i * BatteryLog::ROW + 16, 22, std::string("2026-12-23T") + want[i]) == 0);
          CHECK(c2.compare(H + 6 * BatteryLog::ROW + 16, 22, std::string(20, ' ') + ",R") == 0); }
        // 48 days without a restart: a new boot's line, its seconds from 0 again, its UTC still right; the counter over its end likewise
        fresh(); r = Reading(), r.mv = 3900, r.plugged = true; bl->sample(10, r, T); bl->sample(LOG_SECONDS_MAX, r, 0); CHECK(bl->boot() == 1); bl->sample(LOG_SECONDS_MAX + 60, r, T); CHECK(bl->boot() == 2);
        uint8_t b[LINE_BYTES]; LogLine l; CHECK(bl->raw(bl->next() - 1, b) && readLine(b, l) && l.a == 0 && bl->raw(bl->next() - 2, b) && readLine(b, l) && l.kind == LineKind::Boot && l.utc == T); bl->sample(3, r, 0); CHECK(bl->boot() == 3);
        // on past its end: the oldest 508 go, positions only grow, across restarts; nothing outside its sectors
        fresh(); bool ok = true; uint32_t was = 0; for (uint32_t i = 0; i < 30000; i++) { r.mv = (uint16_t)(3400 + i % 800); ok &= bl->keep(i, r, 0); if (i % 7777 == 0) boot(); ok &= bl->next() > was; was = bl->next(); }
        // TST-battery_log_goes_round: After 30000 lines the log holds more than 15 and at most 16 sectors of lines, and a check in this block shows that nothing is written outside its sectors. Verifies RUL-battery_log_sectors, RUL-battery_log_oldest_4_kb_go, RUL-log_line_position.
        CHECK(ok && bl->oldest() % BatteryLog::PER == 0 && bl->next() - bl->oldest() > 15 * BatteryLog::PER && bl->next() - bl->oldest() <= 16 * BatteryLog::PER && !bl->raw(bl->oldest() - 1, b) && bl->raw(bl->oldest(), b) && !bl->raw(bl->next(), b));
        const uint32_t o = bl->oldest(), n = bl->next(), bt = bl->boot(); boot(); CHECK(bl->oldest() == o && bl->next() == n && bl->boot() == bt && ram->crossed == 0);
        bool blank = true; for (size_t i = LOG_SECTORS * SECTOR; i < ram->m.size(); i++) blank &= ram->m[i] == 0xFF; CHECK(blank);
        // TST-battery_file_row_width: Every row of a full log ends its line at the same width, and TST-battery_file_rows shows a boot's row with blanks for what it lacks. Verifies RUL-battery_file_same_width.
        const std::string big = csv(); CHECK(big.size() == H + (n - o) * BatteryLog::ROW); size_t rows = 0; for (size_t i = H; i < big.size(); i += BatteryLog::ROW) rows += big[i + 37] != 'X' && big[i + BatteryLog::ROW - 1] == '\n'; CHECK(rows == n - o);
        fresh(); for (auto &x : ram->m) x = (uint8_t)rand(); boot(); CHECK(bl->next() == 0 && bl->keep(5, r, 0) && bl->next() == 2); boot(); CHECK(bl->next() == 2); // a flash full of something else
    }
    if (part()) { // power lost at any byte of the log: what was whole stays, nothing false comes back, it goes on
        bool ok = true; for (int k = 0; k < 400; k++) {
            fresh(); Reading r; r.logger = true; const uint32_t n0 = BatteryLog::PER - 6; for (uint32_t i = 0; i < n0; i++) r.mv = (uint16_t)(3300 + i), bl->keep(i, r, 0);
            ram->budget = rand() % 140; for (uint32_t i = 0; i < 12; i++) r.mv = (uint16_t)(3300 + n0 + i), bl->keep(n0 + i, r, 0);
            ram->budget = -1; boot(); uint8_t b[LINE_BYTES]; LogLine l; uint32_t last = 0;
            for (uint32_t p = bl->oldest(); p < bl->next(); p++) if (bl->raw(p, b) && readLine(b, l) && l.kind == LineKind::Reading) ok &= l.r.mv == 3300 + l.a, last = l.a;
            ok &= last >= n0 - 1; const uint32_t at = bl->next(); r.mv = 4000; ok &= bl->keep(99, r, 0) && bl->next() >= at + 2 && bl->raw(bl->next() - 1, b) && readLine(b, l) && l.r.mv == 4000;
        }
        CHECK(ok);
    }
    if (part()) { // the log to the phone: every line once, whatever is damaged, lost or cut; a receipt for what is stored
        fresh(); Reading r; r.logger = true; for (uint32_t i = 0; i < 1500; i++) r.mv = (uint16_t)(3400 + i % 700), bl->keep(i, r, 0);
        ram->m[SECTOR * 1 + 32 + 8 * 100 + 3] = 0; ram->m[SECTOR * 1 + 32 + 8 * 100 + 4] = 0; // a place gone bad
        struct Phone { uint16_t id = 0; uint32_t next = 0; std::vector<std::string> lines; int none = 0, wrong = 0; bool told = false, last = false; uint8_t since = 0;
            // its answer to a message: empty, or a receipt
            std::vector<uint8_t> take(const uint8_t *m, size_t n) {
                bool ok = n >= 10 && m[0] == MSG_LOG && (uint16_t)(m[n - 2] | m[n - 1] << 8) == crc16(m, n - 2) && n == 10 + (m[7] & 0x7Fu) * 8;
                const uint16_t i = ok ? (uint16_t)(m[1] | m[2] << 8) : 0; const uint32_t at = ok ? u32(m + 3) : 0;
                ok = ok && i == id && at == next; std::vector<std::string> in; LogLine l;
                for (int k = 0; ok && k < (m[7] & 0x7F); k++) { ok = readLine(m + 8 + 8 * k, l); in.emplace_back((const char *)m + 8 + 8 * k, 8); none += l.kind == LineKind::None; }
                if (!ok) { wrong++; if (told) return {}; told = true; since = 0; return receipt(); } // told once, until it goes on
                told = false; for (auto &x : in) lines.push_back(x); next += (uint32_t)in.size(); last = m[7] & 0x80;
                if (++since == LogSender::BATCH || last) { since = 0; return receipt(); } return {}; }
            std::vector<uint8_t> receipt() { std::vector<uint8_t> v = {MSG_LOG_RECEIPT, (uint8_t)id, (uint8_t)(id >> 8), (uint8_t)next, (uint8_t)(next >> 8), (uint8_t)(next >> 16), (uint8_t)(next >> 24)}; const uint16_t c = crc16(v.data(), 7); v.push_back((uint8_t)c), v.push_back((uint8_t)(c >> 8)); return v; } };
        // a push: messages answered in turn; `spoil` in a thousand damaged, `cutAt`: the link gone after so many, `badAt`: this one damaged
        auto push = [&](Phone &ph, size_t room, int spoil, int cutAt = -1, int badAt = -1) { LogSender s; uint32_t now = 1000; int n = 0; std::vector<std::vector<uint8_t>> air; const uint32_t from = LogSender::startOf(*bl, ph.id, ph.next); if (ph.id != bl->id() || ph.next != from) ph.id = bl->id(), ph.next = from, ph.lines.clear(); s.begin(*bl, from, room, now); ph.told = false, ph.since = 0;
            while (s.state() == LogSender::State::Sending && now < 200000) { uint8_t m[LogSender::BYTES_MAX]; size_t k; now += 5;
                while ((k = s.message(m, now))) { CHECK(k <= room); s.sent(now); air.emplace_back(m, m + k); }
                if (air.empty()) continue;
                auto x = air.front(); air.erase(air.begin()); if (n++ == cutAt) return LogSender::State::Idle;
                if (rand() % 1000 < spoil) x[rand() % x.size()] ^= (uint8_t)(1 << rand() % 8);
                if (n - 1 == badAt) x[8] ^= 1;
                auto a = ph.take(x.data(), x.size()); if (!a.empty()) { if (rand() % 1000 < spoil) { auto z = a; z[3] ^= 1; s.receipt(z.data(), z.size(), now); } s.receipt(a.data(), a.size(), now); } }
            return s.state(); };
        auto same = [&](const Phone &ph) { uint8_t b[8]; LogLine l; bool ok = ph.next == bl->next() && ph.lines.size() == bl->next() - bl->oldest(); for (uint32_t i = 0; ok && i < ph.lines.size(); i++) if (bl->raw(bl->oldest() + i, b) && readLine(b, l)) ok = !memcmp(b, ph.lines[i].data(), 8); return ok; };
        // TST-log_told_every_line_once: A phone with nothing gets every line of the log once and as stored, a bad place as an empty line (the fields of a line, voltage, temperature, state and time, are asserted in the block of TST-log_line_known_bytes). Verifies RUL-x1_sends_battery_log, RUL-app_log_x1_deletes_nothing.
        { Phone ph; CHECK(push(ph, 244, 0) == LogSender::State::Done && same(ph) && ph.none == 1 && ph.wrong == 0 && ph.id == 0x1234);
          CHECK(push(ph, 244, 0) == LogSender::State::Done && same(ph)); // nothing new: one empty message, confirmed
          r.mv = 3333; bl->keep(5000, r, 0); CHECK(push(ph, 244, 0) == LogSender::State::Done && same(ph)); } // and only the new line
        { Phone ph; CHECK(push(ph, 20, 0) == LogSender::State::Done && same(ph)); CHECK(push(ph, 17, 0) == LogSender::State::Failed); } // a small MTU; one too small
        // TST-log_through_damage_and_cuts: With messages and receipts damaged and links cut, the X1 goes on from what was confirmed until the phone has every line once; with any one message damaged, within the same push. Verifies RUL-app_log_goes_on_confirmed, RUL-app_log_done_when_confirmed, RUL-app_log_x1_remembers_none.
        int done = 0; for (int k = 0; k < 60; k++) { Phone ph; int tries = 0; while (push(ph, 244, 60, k % 2 ? rand() % 50 : -1) != LogSender::State::Done && ++tries < 100) {} done += same(ph); } CHECK(done == 60); // damage and cuts: in the end every line, once
        { const int all = (int)((bl->next() - bl->oldest() + LogSender::LINES - 1) / LogSender::LINES); int once = 0; for (int k = 0; k < all; k++) { Phone ph; once += push(ph, 244, 0, -1, k) == LogSender::State::Done && same(ph) && ph.wrong >= 1 && ph.wrong <= LogSender::BATCH; } CHECK(all > 3 * LogSender::BATCH && once == all); } // each message in turn, the last too: one push sends it again
        // TST-log_no_receipt_stops: After 8 messages without a receipt the X1 fails the sending at 2 s and not a millisecond before; the three receipts without progress are asserted by the check right after it. Verifies RUL-app_log_x1_stops.
        { LogSender s; uint8_t m[LogSender::BYTES_MAX]; s.begin(*bl, 0, 244, 0); int n = 0; while (s.message(m, 10)) s.sent(10), n++; CHECK(n == LogSender::BATCH && !s.message(m, 2009) && s.state() == LogSender::State::Sending && !s.message(m, 2010) && s.state() == LogSender::State::Failed); } // no receipt
        { LogSender s; uint8_t m[LogSender::BYTES_MAX]; Phone ph; ph.id = 0x1234; s.begin(*bl, 0, 244, 0); for (int i = 0; i < 3; i++) { CHECK(s.message(m, 1)); s.sent(1); auto a = ph.receipt(); s.receipt(a.data(), a.size(), 2); } CHECK(s.state() == LogSender::State::Failed); } // no progress
        // TST-log_sent_from_what_the_phone_holds: With the log's own id and a position held the sending starts at that position, with another id or a position past the end at the oldest line. Verifies CON-log_what_the_app_lacks, RUL-app_log_another_id.
        { CHECK(LogSender::startOf(*bl, 0x1234, bl->next() + 1) == bl->oldest() && LogSender::startOf(*bl, 0x1235, 700) == bl->oldest() && LogSender::startOf(*bl, 0x1234, 700) == 700); }
        { Phone ph; fresh(); CHECK(push(ph, 244, 0) == LogSender::State::Done && ph.lines.empty()); } // an empty log
        // TST-log_wrapped_from_oldest: With the line the phone lacks already overwritten, the X1 starts from its oldest. Verifies RUL-app_log_from_oldest.
        { Phone ph; fresh(); for (uint32_t i = 0; i < 9000; i++) bl->keep(i, r, 0); ph.id = 0x1234, ph.next = 3; CHECK(bl->oldest() > 3); CHECK(LogSender::startOf(*bl, ph.id, ph.next) == bl->oldest()); } // wrapped past it
    }
    if (part()) { // a log loaded over USB: all right, or nothing touched
        std::vector<uint8_t> raw; auto put = [&](LineKind k, uint32_t a, uint32_t utc, int mv, bool loaded = true) { LogLine l; l.kind = k, l.a = a, l.utc = utc; if (k == LineKind::Reading) l.r.mv = (uint16_t)mv, l.r.logger = true, l.r.loaded = loaded; uint8_t b[8]; writeLine(l, b); raw.insert(raw.end(), b, b + 8); };
        auto text = [&](uint32_t crc) { char t[40]; std::string s; snprintf(t, sizeof t, "%zu %08X\n", raw.size() / 8, crc); s = t; for (size_t i = 0; i < raw.size(); i++) { snprintf(t, sizeof t, "%02X", raw[i]); s += t; if (i % 8 == 7) s += "\r\n"; } return s; };
        std::vector<uint8_t> buf; std::string why;
        auto load = [&](const std::string &s) { LogLoader d; d.begin(); buf.clear(); for (char ch : s) switch (d.feed(ch, 1)) { case LogLoader::Step::More: break; case LogLoader::Step::Ready: buf.resize(d.lines() * 8); d.room(buf.data()); break; case LogLoader::Step::Whole: return 1; case LogLoader::Step::Refused: why = d.why(); return 0; } return 2; };
        auto now = [&] { return text(crc32(raw.data(), raw.size())); };
        put(LineKind::Boot, 1, 0, 0); for (int i = 0; i < 700; i++) put(LineKind::Reading, (uint32_t)(i * 60), 0, 4300 - i); put(LineKind::Anchor, 42000, 1798000000, 0); put(LineKind::Boot, 2, 1798100000, 0); put(LineKind::Reading, 7, 0, 3600);
        // TST-log_load_taken: A log sent as lines of 16 hex digits is taken byte for byte, and a check under TST-new_boot_after_a_load shows none taken with a character changed. Verifies RUL-load_lines_as_hex.
        const std::string good = now(); CHECK(load(good) == 1 && buf == raw);
        fresh(); Reading r; r.mv = 3900; for (uint32_t i = 0; i < 13000; i++) bl->keep(i, r, 0);
        CHECK(bl->oldest() > 0 && (bl->next() - 1) / BatteryLog::PER % LOG_SECTORS == 9 && raw.size() / 8 <= 2 * BatteryLog::PER); // its newest sector is 9, where the loaded lines, in 0 and 1, do not come
        CHECK(bl->replace(buf.data(), (uint32_t)buf.size() / 8, 0x7777));
        // TST-loaded_log_replaces_the_old: After a load over a full log, its newest sector one the load does not write, the log holds the loaded lines alone, from position 0, each byte for byte, across a restart too, and its other sectors are blank. Verifies RUL-load_replaces_log, RUL-load_new_id.
        for (int k = 0; k < 2; k++) { bool blank = true; for (size_t i = 2 * SECTOR; i < LOG_SECTORS * SECTOR; i++) blank &= ram->m[i] == 0xFF; CHECK(blank);
            CHECK(bl->id() == 0x7777 && bl->oldest() == 0 && bl->next() == raw.size() / 8 && bl->boot() == 2); bool ok = true; uint8_t b[8]; for (uint32_t i = 0; i < raw.size() / 8; i++) ok &= bl->raw(i, b) && !memcmp(b, &raw[i * 8], 8); CHECK(ok); boot(); }
        // TST-new_boot_after_a_load: After a log loaded whose last boot is 2, the X1's next reading is preceded by a boot line numbered 3. Verifies RUL-load_new_boot_line.
        CHECK(bl->replace(buf.data(), (uint32_t)buf.size() / 8, 0x7778)); bl->sample(5000, r, 1798200000); uint8_t b[8]; LogLine l; CHECK(bl->boot() == 3 && bl->raw(raw.size() / 8, b) && readLine(b, l) && l.kind == LineKind::Boot && l.a == 3 && l.utc == 1798200000 && bl->raw(raw.size() / 8 + 1, b) && readLine(b, l) && l.a == 0 && !l.r.loaded); // the X1's own go on after it
        int through = 0; for (int k = 0; k < 3000; k++) { std::string bad = good; const size_t i = (size_t)rand() % bad.size(); const char ch = "0123456789ABCDEF\n x"[rand() % 19]; if (bad[i] == ch || bad[i] == '\r') continue; bad[i] = ch; if (load(bad) == 1) through++; } CHECK(!through);
        // TST-log_load_refused: A load that announces 4001 lines is refused; that 4000 are taken is not asserted. Verifies RUL-load_4000_lines.
        CHECK(load(text(1)) == 0 && load(good.substr(0, good.size() - 3)) == 2 && load("4001 00000000\n") == 0 && load("0 00000000\n") == 0 && load("x\n") == 0);
        // TST-log_load_unmarked_refused: A load with one reading that lacks the mark is refused for that reason, and TST-new_boot_after_a_load shows the X1's own reading without the mark. Verifies RUL-load_lines_marked.
        const auto keepRaw = raw; put(LineKind::Reading, 8, 0, 3600, false); CHECK(load(now()) == 0 && why == "a reading not marked loaded"); raw = keepRaw; put(LineKind::Boot, 2, 0, 0); CHECK(load(now()) == 0); raw = keepRaw; put(LineKind::Reading, 6, 0, 3600); CHECK(load(now()) == 0); raw.erase(raw.begin(), raw.begin() + 8); CHECK(load(now()) == 0);
    }
    if (part()) { // the light: how many flashes, how often, which colour
        auto count = [](Show s, bool plugged, uint8_t step, uint32_t from, uint32_t to, uint8_t Light::*c) { int n = 0; bool was = false; for (uint32_t t = from; t < to; t++) { Light l = lightAt(s, plugged, step, t); bool on = l.*c > 0; n += on && !was; was = on; if ((l.r > 0) + (l.g > 0) + (l.b > 0) > 1) n = -999; } return n; };
        // TST-logging_one_green: Logging flashes green once in 10 s and no other colour with it. Verifies RUL-light_logging, RUL-flashes_repeat.
        CHECK(count(Show::Logging, false, 0, 0, 10000, &Light::g) == 1 && count(Show::Logging, true, 0, 0, 9000, &Light::g) == 3);
        // TST-best_accuracy_two_blue: Best accuracy flashes blue twice in 10 s and no other colour with it. Verifies RUL-light_logging_best.
        CHECK(count(Show::Best, false, 0, 0, 10000, &Light::b) == 2 && count(Show::BatteryLow, false, 0, 0, 10000, &Light::r) == 1 && count(Show::BatteryLow, true, 0, 0, 9000, &Light::r) == 3);
        for (uint32_t t = 0; t < 3000; t++) { const Light l = lightAt(Show::BatteryLow, true, 0, t), c = lightAt(Show::Charging, true, 1, t); CHECK(l.r == c.r && !l.g && !l.b); } // battery low is the charge's one pulse: it swells, no blink
        CHECK(lightAt(Show::BatteryLow, false, 0, 250).r > 100 && lightAt(Show::BatteryLow, false, 0, 250).r < 150 && lightAt(Show::BatteryLow, false, 0, 500).r == 255);
        CHECK(count(Show::Searching, false, 0, 0, 20000, &Light::g) == 2 && count(Show::Searching, true, 0, 0, 21000, &Light::g) == 7); // on the cable every 3 s
        for (uint32_t t = 0; t < 6000; t++) CHECK((lightAt(Show::Searching, true, 0, t).g > 0) == (t % 3000 < 800) && lightAt(Show::Full, true, 0, t).g == 255); // steady green: off and full only
        // TST-charging_red_pulses: Charging shows as many red pulses in a group as the charge's step, 1 to 5, and is the state off on the cable (a check under TST-nag_light_red_fast). Verifies RUL-light_off_charging.
        for (uint8_t s = 1; s <= 5; s++) CHECK(count(Show::Charging, true, s, 0, chargeGroupMs(s), &Light::r) == s);
        CHECK(count(Show::Dark, true, 1, 0, 10000, &Light::r) == 0 && count(Show::Full, true, 1, 0, 10000, &Light::g) == 1);
        // TST-nag_light_red_fast: The nag flashes red 10 times in 4 s, it is the light shown when off on the cable (a check in this block), and full with the nag off is not red (TST-nag_light_red_but_full_nag_off). Verifies RUL-light_off_past_80.
        CHECK(count(Show::Nag, true, 1, 0, 4000, &Light::r) == 10 && count(Show::Nag, false, 1, 0, 4000, &Light::r) == 10); // fast, plugged or not
        CHECK(showOf({false, true, false, false, false, false, false, true}) == Show::Nag && showOf({false, true, true, false, false, false, false, true}) == Show::Nag);
        CHECK(showOf({false, true, true, false, false, false, false, false}) == Show::Full && showOf({false, true, false, false, false, false, false, false}) == Show::Charging);
        // TST-off_unplugged_dark: Off and unplugged the state is dark, even with the nag's mark still set. Verifies RUL-light_off_unplugged, CON-plugged_logging_shows_logging.
        CHECK(showOf({true, true, false, false, false, true, false, true}) == Show::Logging && showOf({false, false, false, false, false, false, false, true}) == Show::Dark);
        CHECK(showOf({true, false, false, false, true, false, false, false}) == Show::Searching && showOf({true, false, false, false, true, true, true, false}) == Show::Best); // battery low: the state all the same,
        CHECK(lowTurns({true, false, false, false, true, true, false, false}) && !lowTurns({true, false, false, false, false, true, false, false}) && !lowTurns({false, true, false, false, true, false, false, false})); // and its turns, only while logging
        CHECK(showOf({true, false, false, true, true, true, false, false}) == Show::WriteError && !lowTurns({true, false, false, true, true, true, false, false})); // the write error above both
        const auto same = [](const uint16_t *v, std::vector<uint16_t> w) { size_t n = 0; while (v[n]) n++; return std::vector<uint16_t>(v, v + n) == w; };
        CHECK(same(kVibrateOn, {700}) && same(kVibrateOff, {150, 150}) && same(kVibrateNo, {150, 150, 150}));
        // Bluetooth's light, second by second: waiting one flash of 100 ms, switching off two (100 on, 100 off, 100 on), white both, and never the same
        for (uint32_t t = 0; t < 5000; t++) { const uint32_t in = t % 1000; const Light w = pushLightAt(PushShow::Waiting, t), l = pushLightAt(PushShow::Leaving, t);
            CHECK(w.r == (in < 100 ? 255 : 0) && w.g == w.r && w.b == w.r && l.r == (in < 100 || (in >= 200 && in < 300) ? 255 : 0) && l.g == l.r && l.b == l.r); }
    }
    if (part()) { // battery low takes turns with the state: group by group, each with its own flashes, and the vote at the state's only
        for (bool plugged : {false, true}) for (Show s : {Show::Searching, Show::Logging, Show::Best}) {
            Indicator ind; const uint32_t every = plugged ? 3000 : 10000, from = 777; ind.groupDue(plugged, false, 5); ind.at(s, plugged, 1, 5);
            bool right = true; int votes = 0;
            for (uint32_t t = 0; t < 8 * every; t += 20) { const bool lows = t / every % 2, due = ind.groupDue(plugged, true, from + t); const Light l = ind.at(s, plugged, 1, from + t), w = lightAt(lows ? Show::BatteryLow : s, plugged, 1, t % every);
                right &= ind.fades(s, from + t) == (lows && t % every < 1000); votes += due; right &= due == (t && t % (2 * every) == 0) && ind.lowsTurn() == lows && l.r == w.r && l.g == w.g && l.b == w.b; }
            // TST-battery_low_takes_turns: With battery low the groups alternate for searching, logging and best accuracy, the state's first, on battery and plugged in. Verifies RUL-battery_low_takes_turns.
            CHECK(right && votes == 3);
        }
        { Indicator off; off.groupDue(true, false, 0); off.at(Show::Charging, true, 2, 0); CHECK(off.fades(Show::Charging, 9999) && !off.fades(Show::Full, 0) && !off.fades(Show::Logging, 0)); } // the charge dims throughout, nothing else
        Indicator ind; const auto turn = [&](Show s, bool low, uint32_t t) { ind.groupDue(false, low, t); return ind.at(s, false, 1, t); };
        turn(Show::Logging, true, 0); CHECK(turn(Show::Logging, true, 10500).r == 255 && turn(Show::Best, true, 10540).r && turn(Show::Best, true, 20000).b); // the kind of logging changes: the turns go on
        CHECK(turn(Show::Best, true, 30500).r == 255 && turn(Show::Searching, true, 30540).g && !ind.lowsTurn() && turn(Show::Searching, true, 41040).r == 255); // a new state shows at once, then battery low
        CHECK(turn(Show::Searching, false, 41100).g && !ind.lowsTurn() && turn(Show::Searching, false, 51100).g && turn(Show::Searching, false, 61100).g); // low no more: the state alone
    }
    // TST-nag_sounds: The nag's sounds, for a loop that goes on. Verifies RUL-nag_two_beeps, RUL-nag_five_beeps, RUL-beeps_hold_nothing_up.
    if (part()) { // the nag's sounds, for a loop that goes on (RUL-nag_two_beeps, RUL-nag_five_beeps, RUL-beeps_hold_nothing_up): the instants, across the clock's end too, and late polls
        using A = NagSound::Act; struct Step { uint32_t at; A act; };
        const auto run = [](uint8_t beeps, uint32_t from, uint32_t every) { NagSound n; std::vector<Step> v; n.start(beeps, from); for (uint32_t t = 0; t < 5000; t += every) { const A a = n.poll(from + t); if (a != A::None) v.push_back({t, a}); } CHECK(!n.busy()); return v; };
        const auto is = [](const std::vector<Step> &v, const std::vector<Step> &w) { bool ok = v.size() == w.size(); for (size_t i = 0; ok && i < v.size(); i++) ok = v[i].at == w[i].at && v[i].act == w[i].act; return ok; };
        const std::vector<Step> five = {{0, A::Beep}, {400, A::Beep}, {800, A::Beep}, {1200, A::Beep}, {1600, A::Beep}, {2000, A::BeepsOver}};
        CHECK(NagSound::BEEP_MS == 200 && is(run(5, 12345, 1), five) && is(run(5, 0xFFFFFFFFu - 1500, 1), five));
        CHECK(is(run(2, 7, 1), {{0, A::Beep}, {400, A::Beep}, {800, A::BeepsOver}}));
        const auto late = run(5, 0, 23); CHECK(late.size() == five.size()); // every step, in turn, no length or gap shorter, none longer by more than a turn of the loop
        for (size_t i = 1; i < late.size() && i < five.size(); i++) { const uint32_t gap = late[i].at - late[i - 1].at, due = five[i].at - five[i - 1].at; CHECK(late[i].act == five[i].act && gap >= due && gap < due + 23); }
        NagSound n; CHECK(!n.busy() && n.poll(5) == A::None); n.start(5, 0); CHECK(n.poll(0) == A::Beep && n.busy()); n.stop(); CHECK(!n.busy() && n.poll(400) == A::None && n.poll(9000) == A::None);
        n.start(2, 9000); CHECK(n.poll(9000) == A::Beep && n.poll(9399) == A::None && n.poll(9400) == A::Beep); // begun anew after a stop
    }
    if (part()) { // the loop's clock: the core's millis() until the ticks' end, then on without a jump, and round at 2^32 ms
        const auto core = [](uint32_t ticks) { return (uint32_t)((uint64_t)ticks * 1000 / 1024); };
        { LongClock c; for (uint32_t t : {0u, 1u, 1023u, 1024u, 3000000000u, 0xFFFFFFFFu}) CHECK(c.ms(t) == core(t)); CHECK(core(0xFFFFFFFFu) == 4194303999u && c.ms(0) == 4194304000u && c.ms(1024) == 4194305000u); }
        LongClock c; uint64_t ticks = 0; uint32_t was = 0; bool right = true; // 200 days in steps of up to 11 hours: across the ticks' end four times, the milliseconds' four
        for (int i = 0; ticks < 200ull * 86400 * 1024; i++) { const uint32_t step = i % 3 ? (uint32_t)rand() % 40000000u : 1 + (uint32_t)rand() % 30; ticks += step; const uint32_t now = c.ms((uint32_t)ticks), gone = now - was; const uint64_t exact = (uint64_t)step * 1000 / 1024; right &= now == (uint32_t)(ticks * 1000 / 1024) && gone >= exact && gone <= exact + 1; was = now; }
        CHECK(right);
        LongClock e; const uint32_t since = e.ms(0xFFFFFFFFu - 511); CHECK(e.ms(512) - since == 1000); // a second across the ticks' end is a second
    }
    if (part()) { // from the receiver's words to the light, as the loop runs it every 20 ms: blue when due, and only then
        struct Run { std::string seen; int blue = 0, green = 0; };
        auto run = [](const std::vector<int> &errs, uint16_t limit, bool plugged) { // one estimate a second, 0.1 m; -1: no fix
            NmeaIn in; BestVote gate; Indicator ind; Run o; Fix f; uint32_t lastFix = 0; char last = 0; char b[160], x[128]; uint32_t lastOn = 0; std::string group;
            for (uint32_t ms = 0; ms < errs.size() * 1000; ms += 20) {
                if (ms % 1000 == 0) {
                    const int e = errs[ms / 1000], s = (int)(ms / 1000); auto say = [&](const char *body) { size_t n = nmeaCommand(body, b, sizeof b);
                        for (size_t i = 0; i < n; i++) if (in.feed(b[i], f)) { if (!lastFix || ms - lastFix > 3500) gate.lost(); gate.fix(f.err, limit); lastFix = ms; } };
                    snprintf(x, sizeof x, "$GNGGA,%02d%02d%02d.000,4512.3,N,09023.4,E,%d,30,0.7,10.0,M,47.3,M,,", s / 3600, s / 60 % 60, s % 60, e >= 0); say(x);
                    snprintf(x, sizeof x, "$GNGST,%02d%02d%02d.000,9.9,%d.%d,0.1,0.0,0.1,0.1,0.1", s / 3600, s / 60 % 60, s % 60, e < 0 ? 0 : e / 10, e < 0 ? 0 : e % 10); say(x);
                    snprintf(x, sizeof x, "$GNRMC,%02d%02d%02d.000,%c,4512.3,N,09023.4,E,0.0,0.0,171226,,,A", s / 3600, s / 60 % 60, s % 60, e < 0 ? 'V' : 'A'); say(x);
                }
                if (ind.groupDue(plugged, false, ms)) gate.decide();
                const Light l = ind.at(showOf({true, plugged, false, false, false, lastFix && ms - lastFix <= 3500, gate.best(), false}), plugged, 5, ms);
                const char on = l.b ? 'b' : l.g ? 'g' : l.r ? 'r' : 0;
                if (on && !last) { if (!group.empty() && ms - lastOn > 1000) o.seen += group + " ", group.clear(); group += on; lastOn = ms; (on == 'b' ? o.blue : o.green)++; }
                last = on;
            }
            o.seen += group; return o;
        };
        auto groups = [](const std::string &s) { std::vector<std::string> v; std::string g; for (char c : s + " ") if (c == ' ') { v.push_back(g); g.clear(); } else g += c; return v; };
        const std::vector<int> good(120, 12), poor(120, 42), edge(120, 15);
        for (bool plugged : {false, true}) {
            auto v = groups(run(good, 15, plugged).seen); int bb = 0; for (auto &g : v) bb += g == "bb"; CHECK(bb >= (plugged ? 36 : 11) && (int)v.size() - bb <= 3); // blue, always two
            CHECK(run(edge, 15, plugged).blue > 20 && run(poor, 15, plugged).blue == 0 && run(poor, 15, plugged).green >= (plugged ? 38 : 12)); // at the limit: blue; above: never
        }
        auto share = [&](int good, bool plugged) { std::vector<int> e; for (int i = 0; i < 3600; i++) e.push_back(i * good / 10 != (i + 1) * good / 10 ? 14 : 16); auto v = groups(run(e, 15, plugged).seen); int bb = 0; for (auto &g : v) bb += g == "bb"; return bb / (double)v.size(); }; // of every ten fixes, so many are good
        // TST-blue_when_most_fixes_good: With eight or six good fixes of every ten nearly every group is blue, with five or four none is. Verifies RUL-blue_when_most_fixes_best.
        CHECK(share(8, false) > 0.99 && share(6, false) > 0.99 && share(5, false) == 0 && share(4, false) == 0); // more than half
        CHECK(share(10, true) > 0.99 && share(0, true) == 0);
        std::vector<int> blocks; for (int i = 0; i < 7200; i++) blocks.push_back(rand() % 400 == 0 ? -1 : i / 37 % 2 ? 12 : 40); // changes at every phase of the pattern
        // TST-group_never_mixed: With the accuracy changing at every phase of the pattern each whole group is one green flash or two blue ones. Verifies RUL-group_never_mixed.
        bool pure = true; auto v = groups(run(blocks, 15, false).seen); int two = 0; for (size_t i = 1; i + 1 < v.size(); i++) pure &= v[i] == "g" || v[i] == "bb", two += v[i] == "bb"; CHECK(pure && two > 200 && two < 500);
        std::vector<int> back(30, 12); back.insert(back.end(), 30, -1); back.insert(back.end(), 30, 12); const std::string s = run(back, 15, false).seen; CHECK(s.find("bb g") != std::string::npos && s.rfind("bb") > s.rfind("g")); // lost, searching, best again
    }
    if (part()) { // a flash that erases but takes no byte: one sector tried again and again, never the ring walked
        for (bool midFile : {false, true}) {
            fresh(); Walk w(9847, 0, 5, 5); for (uint32_t i = 0; i < TRACK_SECTORS + 50; i++) { w.f.sod += 10; CHECK(tl->append(w.step(), 3, 1)); if (!midFile || i + 1 < TRACK_SECTORS + 50) tl->close(); }
            const auto headed = [&] { uint32_t n = 0; for (uint32_t s = TRACK_FIRST_SECTOR; s < FLASH_SECTORS; s++) n += ram->m[s * SECTOR] != 0xFF; return n; };
            // TST-track_ring_filled: With more one-sector files than the ring has sectors, every sector after the battery log's to the flash's end has a header and as many files are listed as the ring has sectors. Verifies RUL-track_ring_sectors.
            std::vector<TrackFile> was(TRACK_SECTORS), is(TRACK_SECTORS); CHECK(tl->flush()); const size_t n0 = tl->list(was.data(), was.size()); CHECK(n0 == TRACK_SECTORS && headed() == TRACK_SECTORS);
            ram->noProgram = true; int refused = 0; for (int i = 0; i < 3000; i++) refused += !tl->append(w.step(), 3, 1); CHECK(refused > (midFile ? 2500 : 2999));
            // TST-refused_header_costs_one_sector: 3000 fixes on a flash that erases but does not write cost one file of one sector, and a check in this block shows the logging going on once it writes again. Verifies RUL-sector_header_retried.
            CHECK(headed() >= TRACK_SECTORS - 1); size_t n1 = tl->list(is.data(), is.size()); CHECK(n1 == n0 - 1); for (size_t i = 0; i < n1; i++) CHECK(is[i].id == was[i + 1].id && is[i].fixes == was[i + 1].fixes);
            ram->noProgram = false; for (int i = 0; i < 50; i++) CHECK(tl->append(w.step(), 3, 1)); // it takes bytes again: the logging goes on, in the sector tried
            CHECK(tl->flush() && headed() == TRACK_SECTORS); boot(); n1 = tl->list(is.data(), is.size()); CHECK(n1 == (midFile ? n0 - 1 : n0) && is[0].id == was[1].id && (midFile ? is[n1 - 1].fixes > 51 : is[n1 - 1].fixes == 50)); // mid-file, the page lost counts: void lines
        }
    }
    if (part()) { // the list of files read again: only the open file's last sector from the flash, and the same in every field
        const auto eq = [](const TrackFile &a, const TrackFile &b) { return a.id == b.id && a.seq == b.seq && a.fixes == b.fixes && a.startSod == b.startSod && a.endSod == b.endSod && a.sector == b.sector && a.sectors == b.sectors && a.day == b.day && a.carries == b.carries; };
        static TrackFile a[MAX_FILES], b[MAX_FILES]; SectorReader *rd = new SectorReader;
        // each file's fixes as they decode, sector for sector's index and its last one's fixes; and the list of a log just mounted, on a
        // flash of its own: to it no file is open. A file's end was written before a page of it was damaged: it may be past the last fix read
        auto right = [&](size_t n) { Ram *copy = new Ram(*ram); TrackLog *anew = new TrackLog(*copy); anew->mount(); bool ok = anew->list(b, MAX_FILES, rd) == n; for (size_t i = 0; ok && i < n; i++) { Fix f; uint32_t k = 0;
            ok = eq(a[i], b[i]) && rd->load(*ram, (a[i].sector + a[i].sectors - 1u) % TRACK_SECTORS) && rd->file() == a[i].id && rd->startSod() == a[i].startSod && rd->day() == a[i].day && rd->carries() == a[i].carries; while (rd->next(f)) k++;
            ok = ok && a[i].fixes == rd->first() + k && (!k || a[i].endSod == f.sod || (a[i].endSod > f.sod && a[i].id <= 300)); } delete anew, delete copy; return ok; };
        fresh(); Walk w(9847, 0, 5, 5); for (int i = 0; i < 300; i++) { const int n = i % 40 ? 1 + rand() % 200 : 3000; for (int k = 0; k < n; k++) tl->append(w.step(), (uint8_t)(i % 4), 1); tl->close(); w.f.sod += 10; }
        for (int i = 0; i < 20; i++) ram->m[(TRACK_FIRST_SECTOR + (uint32_t)rand() % 300) * SECTOR + 32 + (uint32_t)rand() % 600] ^= 4; // damaged pages among them
        for (int k = 0; k < 500; k++) tl->append(w.step(), 3, 1);
        CHECK(tl->flush()); const size_t n = tl->list(a, MAX_FILES, rd); CHECK(n > 280 && right(n)); static TrackFile first[MAX_FILES]; std::copy(a, a + n, first);
        ram->readBytes = 0; CHECK(tl->list(a, MAX_FILES) == n && ram->readBytes > 0 && ram->readBytes <= (long)SECTOR); bool same2 = true; for (size_t i = 0; i < n; i++) same2 &= eq(a[i], first[i]); CHECK(same2);
        tl->close(); tl->list(a, MAX_FILES); ram->readBytes = 0; CHECK(tl->list(a, MAX_FILES) == n && ram->readBytes == 0 && right(n)); // none open: nothing read
        bool ok = true; for (int i = 0; i < 150; i++) { const int k = rand() % 4 ? rand() % 300 : 4000; for (int j = 0; j < k; j++) tl->append(w.step(), 3, 1); if (rand() % 2) tl->close(), w.f.sod += 10; else tl->flush(); if (i % 5 == 0) boot(); ok &= right(tl->list(a, MAX_FILES, rd)); } CHECK(ok); // as it grows, across restarts
        // a page kept by a restart is written into a file already closed: listed with it
        for (int j = 0; j < 20; j++) tl->append(w.step(), 3, 1);
        boot(); CHECK(rescued && right(tl->list(a, MAX_FILES, rd))); delete rd;
    }
    if (part()) { // the geoid separation read back as it went in, below -100 m too
        for (int g : {-1060, -999, 0, 480, -9999, 9999, -5}) { char b[MAX_BLOCK]; Fix f, x; f.day = 9847, f.sod = 5, f.quality = 1; const size_t n = fixBlock(&f, 3, (int16_t)g, b); NmeaIn in; for (size_t i = 0; i < n; i++) in.feed(b[i], x);
            CHECK(in.flush(x) && in.geoid() == g && in.badChecksum == 0); const std::string s(b, n); if (g == -1060) CHECK(s.find(",M,-106.0,M,,*") != std::string::npos); if (g == 480) CHECK(s.find(",M,0048.0,M,,*") != std::string::npos); }
    }
    if (part()) { // a switch-on: the second collected before the switch-off does not come out after it
        for (bool restarted : {false, true}) { NmeaIn in; Fix f; auto hear = [&](const char *body) { char s[120]; nmeaCommand(body, s, sizeof s); bool got = false; for (char *p = s; *p; p++) got |= in.feed(*p, f); return got; };
            hear("$PAIR001,062,0"); CHECK(!hear("$GNRMC,100000.000,A,4512.3,N,09023.4,E,0,0,171226,,,A") && !hear("$GNGGA,100000.000,4512.3,N,09023.4,E,1,05,1.5,10.0,M,47.3,M,,"));
            for (const char *p = "$GNGST,1000"; *p; p++) in.feed(*p, f); // a line cut off by the switch-off
            if (restarted) in.restart();
            for (const char *p = "00.000,1*00\r\n"; *p; p++) CHECK(!in.feed(*p, f));
            CHECK(hear("$GNRMC,180000.000,V,,,,,,,171226,,,N") == !restarted); // without it the fix of eight hours before is the first
            CHECK(in.rmc == 2 && in.gga == 1 && in.acks == 1 && in.ackId == 62 && in.badChecksum == (restarted ? 0 : 1)); CHECK(!in.flush(f)); }
    }
    if (part()) { // the drive shown while the flash takes nothing: told, and the rest shown
        fresh(); Walk w(9847, 0, 5, 5); CHECK(dr->snapshot()); for (int i = 0; i < 10; i++) tl->append(w.step(), 3, 1); CHECK(dr->snapshot()); tl->append(w.step(), 3, 1); ram->dead = true; CHECK(!dr->snapshot());
        CHECK(nmea().size() == 1 && parse(nmea()[0].data).size() == 10); ram->dead = false; CHECK(dr->snapshot());
    }
    if (part()) { // the battery log's file as it was at the plug-in: a table and an anchor that come later change no byte
        fresh(); chargeTable.reset(); const uint32_t T = 1798000000; Reading r; r.logger = true; for (uint32_t i = 0; i < 80; i++) r.mv = (uint16_t)(4200 - 10 * i), bl->keep(10 * i, r, 0); bl->anchor(900, T + 900);
        auto csv = [&] { for (auto &f : files()) if (f.name == "X1_battery.csv") return f.data; return std::string(); };
        std::vector<uint8_t> m = {MSG_TABLE, 0, 200, 0, (uint8_t)3300, (uint8_t)(3300 >> 8), 101}; for (int i = 0; i <= 100; i++) m.push_back((uint8_t)i); const uint16_t c = crc16(m.data(), m.size()); m.push_back((uint8_t)c), m.push_back((uint8_t)(c >> 8));
        char a[BatteryLog::ROW], b[BatteryLog::ROW]; bl->row(20, a); CHECK(chargeTable.take(m.data(), m.size())); bl->row(20, b); CHECK(memcmp(a, b, sizeof a)); chargeTable.reset(); // not frozen yet: the table in use
        dr->snapshot(); const std::string was = csv(); CHECK(was.size() == strlen(BatteryLog::heading()) + 82 * BatteryLog::ROW);
        // TST-battery_file_frozen_at_plug_in: A table that comes after the drive was shown changes no byte of the file, and a check in this block shows the file changed once the drive is shown again. Verifies RUL-battery_file_percent, RUL-battery_file_dates_at_plug_in.
        CHECK(chargeTable.take(m.data(), m.size()) && bl->anchor(950, T + 5000)); r.mv = 3300; bl->keep(960, r, 0); CHECK(csv() == was);
        dr->snapshot(); CHECK(csv().size() == was.size() + 2 * BatteryLog::ROW && csv().compare(0, was.size(), was)); chargeTable.reset(); // shown anew: as it is then
    }
    if (part()) { // full once, then a top-up or a cell settling lower: the nag off still holds to the unplugging
        ChargeNag n; std::string log; const auto run = [&](uint32_t from, uint32_t to, bool full) { for (uint32_t t = from; t < to; t++) if (n.update(t, 95, false, full, false).beeps) log += "beep "; };
        // TST-nag_off_kept_to_unplugging: One answer with the nag off still holds 940 s later, and a check under TST-nag_and_its_asks shows that a new charge begins with the nag on. Verifies RUL-nag_off_to_unplugging.
        run(0, 60, false); n.answered(LEAVE_NOISE | LEAVE_NAG_OFF); run(60, 1000, false); CHECK(n.nagOff() && !n.fullSeen() && n.red(false));
        run(1000, 1100, true); CHECK(n.fullSeen() && !n.red(true)); run(1100, 1150, false); n.answered(LEAVE_NOISE); CHECK(n.nagOff() && !n.aloud() && !n.red(false)); // the phone's nag on in the gap
        run(1150, 1200, false); n.answered(LEAVE_NOISE); run(1200, 9000, true); CHECK(log.empty() && n.nagOff() && !n.red(true) && !n.red(false));
        n.plugged(); CHECK(!n.fullSeen()); run(0, 70, false); n.answered(LEAVE_NAG_OFF); n.answered(LEAVE_NOISE); CHECK(!n.nagOff() && n.red(false)); // a new charge: before full, the nag on undoes it
    }
    if (part()) { // a line for the temperature moves neither the voltage's reference, its direction nor the hour
        LinePicker p; Reading r; r.logger = true; uint32_t t = 0; auto step = [&](int mv, int temp) { t += 10; r.mv = (uint16_t)mv, r.temp = (int16_t)temp; const bool d = p.due(t, r); if (d) p.taken(t, r); return d; };
        auto falling = [&] { p.restart(); return step(4000, 200) && step(3990, 200); };
        // TST-temperature_line_moves_nothing: After a line for the temperature the voltage's steps still count from the line before it and in its direction, and the hour too (another check in this block). Verifies RUL-log_temperature_moves_nothing.
        CHECK(falling() && step(4002, 202) && !step(4009, 202) && !step(3981, 202) && step(3980, 202) && step(3970, 202)); // 12 mV back is no reversal: still falling from 3990
        CHECK(falling() && step(4002, 202) && step(4010, 202) && !step(3991, 202) && step(3990, 202)); // 20 mV back is one, and then 20 mV the other way
        CHECK(falling() && step(4002, 202) && step(4010, 202) && step(3980, 202));
        p.restart(); r.mv = 4000, r.temp = 200; p.taken(0, r); r.temp = 202; CHECK(p.due(1800, r)); p.taken(1800, r); CHECK(!p.due(3599, r) && p.due(3600, r)); // the hour from the line before it
        p.restart(); r.mv = 4000; p.taken(0, r); r.mv = 3990; p.taken(10, r); r.mv = 4002; CHECK(p.due(3610, r)); p.taken(3610, r); r.mv = 3992; CHECK(p.due(3620, r)); // the hour's line moves the reference, and turns nothing
        p.restart(); r.mv = 4000; p.taken(0, r); r.charging = true; CHECK(p.due(10, r)); p.taken(10, r); CHECK(!p.due(20, r)); r.plugged = true; r.mv = 4100; CHECK(p.due(30, r)); p.taken(30, r); r.mv = 4109; CHECK(!p.due(40, r)); r.mv = 4110; CHECK(p.due(40, r)); // a change of state
    }
    if (part()) { // the newest reading off the cable, for the charge before the plug: never a loaded line, nor one that cannot be read
        fresh(); OffCable o = bl->offCable(); CHECK(!o.mv && !o.plugged); Reading r; r.logger = true, r.mv = 3900; bl->keep(10, r, 0); r.logger = false, r.mv = 3880; bl->keep(20, r, 0); bl->anchor(30, 1798000000);
        o = bl->offCable(); CHECK(o.mv == 3880 && !o.plugged); boot(); o = bl->offCable(); CHECK(o.mv == 3880 && !o.plugged); // before this start's first line, the anchor passed over
        const auto place = [](const LogLine &l) { const uint32_t p = bl->next() - 1; uint8_t b[LINE_BYTES]; writeLine(l, b); memcpy(&ram->m[p / BatteryLog::PER * SECTOR + BatteryLog::HEAD + p % BatteryLog::PER * LINE_BYTES], b, LINE_BYTES); }; // over the last line
        r.mv = 3500; bl->keep(5, r, 0); CHECK(bl->offCable().mv == 3500); place(LogLine()); CHECK(bl->offCable().mv == 3880); // a None line
        bl->keep(6, r, 0); ram->m[(bl->next() - 1) * LINE_BYTES + BatteryLog::HEAD + 3] ^= 4; CHECK(bl->offCable().mv == 3880); // a damaged one
        r.plugged = r.charging = true, r.mv = 4000; bl->keep(20, r, 0); r.mv = 4100; bl->keep(30, r, 0); boot(); o = bl->offCable(); CHECK(o.mv == 3880 && o.plugged); // a start in the middle of a charge
        r.plugged = r.charging = false, r.rest = true, r.mv = 3950; bl->keep(90, r, 0); o = bl->offCable(); CHECK(o.mv == 3950 && !o.plugged); // the one a minute after
        for (bool cable : {false, true}) { // loaded lines, 10 of them, off the cable: another run's
            std::vector<uint8_t> v; for (int i = 0; i < 11; i++) { LogLine l; l.kind = i ? LineKind::Reading : LineKind::Boot, l.a = i ? (uint32_t)i : 1; l.r.mv = 3700, l.r.loaded = i > 0; uint8_t b[LINE_BYTES]; writeLine(l, b); v.insert(v.end(), b, b + LINE_BYTES); }
            // TST-loaded_lines_never_before_plug: A log whose readings off the cable are all loaded gives none for the charge before the plug, also after a restart and with a line on the cable after them. Verifies RUL-before_plug_never_loaded.
            CHECK(bl->replace(v.data(), 11, 0x7777) && !bl->offCable().mv); boot(); CHECK(!bl->offCable().mv); r = Reading(), r.mv = 3950, r.plugged = cable; bl->keep(5, r, 0); o = bl->offCable(); CHECK(o.mv == (cable ? 0 : 3950) && !o.plugged);
            ram->readBytes = 0; bl->offCable(); CHECK(ram->readBytes <= (long)(3 * LINE_BYTES)); } // no further than the last of them
        fresh(); r = Reading(); for (uint32_t i = 0; i < 9000; i++) r.mv = (uint16_t)(3400 + i % 800), bl->keep(i, r, 0);
        ram->readBytes = 0; CHECK(bl->offCable().mv == 3400 + 8999 % 800 && ram->readBytes == (long)LINE_BYTES); // a full log: the last line alone
        r.plugged = true; for (uint32_t i = 0; i < 9000; i++) bl->keep(9000 + i, r, 0);
        ram->readBytes = 0; CHECK(!bl->offCable().mv && ram->readBytes == (long)((bl->next() - bl->oldest()) * LINE_BYTES)); // none left: each line once
    }
    if (part()) { // the hook before a decode: once for each file that ended without its end, none for the others
        static int decoded; decoded = 0; static TrackFile tf[MAX_FILES]; static SectorReader rd; fresh(); tl->onDecode([] { decoded++; }); Walk w(9847, 0, 5, 5);
        for (int k = 0; k < 6; k++) { for (int i = 0; i < 100; i++) tl->append(w.step(), 3, 1); if (k % 2) tl->close(); else boot(), tl->onDecode([] { decoded++; }); w.f.sod += 10; }
        CHECK(tl->list(tf, MAX_FILES) == 6 && decoded == 0); // nothing to decode in
        CHECK(tl->list(tf, MAX_FILES, &rd) == 6 && decoded == 3 && tl->list(tf, MAX_FILES, &rd) == 6 && decoded == 3); // the three a restart ended, once
        boot(); tl->onDecode([] { decoded++; }); CHECK(tl->list(tf, MAX_FILES, &rd) == 6 && decoded == 3); // their ends are written
        for (int i = 0; i < 100; i++) tl->append(w.step(), 3, 1);
        CHECK(tl->flush() && tl->list(tf, MAX_FILES, &rd) == 7 && decoded == 3); // the open one needs none
        boot(); CHECK(tl->list(tf, MAX_FILES, &rd) == 7 && decoded == 3); // no hook set: decoded all the same
    }
    if (part()) { // a track's dates: made at its first fix, written at its last, which is the last the drive shows
        static TrackFile tf[MAX_FILES]; static SectorReader rd; const auto last = [] { return parse(nmea().back().data).back().sod; };
        const auto ended = [](uint32_t sector) { const uint8_t *e = &ram->m[(TRACK_FIRST_SECTOR + sector) * SECTOR + 26]; return u32(e) == 0xFFFFFFFF ? -1L : crc8(e, 3) == e[3] ? (long)(u32(e) & 0xFFFFFF) : -2L; }; // -1: not written
        const auto fixes = [] { size_t n = 0; for (auto &f : nmea()) n += parse(f.data).size(); return n; };
        const auto one = [&](SectorReader *r) { ram->readBytes = 0; const size_t n = tl->list(tf, MAX_FILES, r); return n == 1 ? (long)tf[0].endSod : -1L; };
        fresh(); Walk w(9847, 36000, 5, 5); for (int i = 0; i < 100; i++) { if (i == 90) w.f.sod += 500; tl->append(w.step(), 3, 1); } // 10:00:01 on, seconds missing
        const std::string name = "X1_2026-12-17_100001.nmea";
        // TST-track_dates: A track's date of writing on the drive is the second of its last fix, and TST-battery_file_date shows the same for the battery log and TST-pin_and_address_file_dates 1980 for the PIN's and the address's files. Verifies RUL-file_date_last_write, RUL-file_dates_in_utc, RUL-track_file_made_first_fix, RUL-track_file_written_last_fix.
        CHECK(dr->snapshot() && w.f.sod == 36600 && last() == 36600 && dated(entry(name), fatTime(12, 17, 10, 0, 1), fatTime(12, 17, 10, 10, 0))); // open
        for (int i = 0; i < 7; i++) tl->append(w.step(), 3, 1);
        CHECK(dated(entry(name), fatTime(12, 17, 10, 0, 1), fatTime(12, 17, 10, 10, 0))); // as it was at the plug-in
        // TST-drive_shown_again_has_the_rest: Seven fixes logged after the drive's picture are in the next picture's date of the track, and a check under TST-battery_file_frozen_at_plug_in shows the battery log's new lines there; that a plug-in takes the picture is the device's part. Verifies CON-plugging_again_shows_rest.
        CHECK(dr->snapshot() && dated(entry(name), fatTime(12, 17, 10, 0, 1), fatTime(12, 17, 10, 10, 6)));
        for (int i = 0; i < 4; i++) tl->append(w.step(), 3, 1);
        // TST-last_fix_second_at_close: After the close the header's bytes 26-28 hold the last fix's second and byte 29 their CRC-8, and the file is still listed, its header still good. Verifies RUL-header_last_fix_second, RUL-last_fix_second_at_file_end, RUL-page_written_at_file_close.
        CHECK(ended(0) == -1 && tl->close() && ended(0) == 36611 && dr->snapshot() && dated(entry(name), fatTime(12, 17, 10, 0, 1), fatTime(12, 17, 10, 10, 10))); // closed
        boot(); w.f.sod = 86389; for (int i = 0; i < 20; i++) tl->append(w.step(), 3, 1); // over midnight; the page in RAM written by a restart
        // TST-last_fix_second_at_the_listing: A file ended by a restart has no second written until the drive is shown, then its last fix's, and a check in this block shows the same after a power loss. Verifies RUL-last_fix_second_at_plug_in.
        boot(); CHECK(rescued && ended(0) == 36611 && ended(1) == 86399 && ended(2) == -1 && dr->snapshot() && ended(2) == 9 && fixes() == 111 + 20 && dated(entry("X1_2026-12-17_235950.nmea"), fatTime(12, 17, 23, 59, 50), fatTime(12, 17, 23, 59, 59)) &&
                      dated(entry("X1_2026-12-18_000000.nmea"), fatTime(12, 18, 0, 0, 0), fatTime(12, 18, 0, 0, 9)) && dated(entry(name), fatTime(12, 17, 10, 0, 1), fatTime(12, 17, 10, 10, 10)));
        w.f.sod = 5000; tl->append(w.step(), 3, 1), w.f.sod = 100, tl->append(w.step(), 3, 1); CHECK(ended(3) == 5001 && ended(4) == -1); // a clock set right
        // ended in order: listed after a restart from its header and its pages' counts, no sector loaded to be decoded
        const auto log = [&](int n) { fresh(); w = Walk(9847, 0, 5, 5); for (int i = 0; i < n; i++) tl->append(w.step(), 3, 1); };
        log(200); tl->close(); boot(); CHECK(one(&rd) == 200 && ram->readBytes < (long)SECTOR && dr->snapshot() && fixes() == 200);
        // by a restart: decoded once; with no reader to decode in, its first fix's second, and nothing written
        log(200); boot(); CHECK(rescued && one(nullptr) == 1 && ended(0) == -1 && one(&rd) == 200 && ram->readBytes > (long)SECTOR && ended(0) == 200);
        CHECK(one(&rd) == 200 && ram->readBytes == 0); boot(); CHECK(one(&rd) == 200 && ram->readBytes < (long)SECTOR && dr->snapshot() && fixes() == 200);
        // the end cut off after each of its bytes, or damaged in any way: decoded, the header still good
        for (long cut = 0; cut < 4; cut++) { log(200); CHECK(tl->flush()); ram->budget = cut; CHECK(tl->close() && ended(0) == -2); ram->budget = -1; powerLost(); boot(); CHECK(dr->snapshot() && fixes() == 200 && one(&rd) == 200 && ended(0) == 200); }
        log(200); tl->close(); for (int t = 0; t < 300; t++) { uint8_t *e = &ram->m[TRACK_FIRST_SECTOR * SECTOR + 26]; for (int i = 0; i < 4; i++) e[i] = (uint8_t)rand();
            if (ended(0) >= 0 && ended(0) < 86400) continue; // right by chance, 1 in 1000
            boot(); CHECK(one(&rd) == 200 && (ended(0) == 200 || ended(0) < 0 || ended(0) >= 86400)); if (t % 30 == 0) CHECK(dr->snapshot() && fixes() == 200 && last() == 200); }
        // the flash refusing it, at the close and at the listing: the date right all the same, written once it takes it
        log(200); CHECK(tl->flush()); ram->noProgram = true; CHECK(tl->close() && ended(0) == -1 && dr->snapshot() && fixes() == 200 && one(&rd) == 200 && ended(0) == -1);
        ram->noProgram = false; boot(); CHECK(one(&rd) == 200 && ended(0) == 200);
        // a sector filled to its end: how many fixes that is, then a file of just as many
        std::vector<Fix> in; fresh(); w = Walk(9847, 0, 5, 5); while (ram->erases < 2) { in.push_back(w.step()); tl->append(in.back(), 3, 1); }
        const uint32_t full = in[in.size() - 2].sod; const auto lastPage = [](uint32_t sector) { return &ram->m[(TRACK_FIRST_SECTOR + sector + 1) * SECTOR - PAGE]; };
        const auto again = [&](size_t n) { fresh(); for (size_t i = 0; i < n; i++) tl->append(in[i], 3, 1); };
        powerLost(); boot(); // the second sector opened, its first page lost: the first one is decoded, the second has the end
        CHECK(one(&rd) == (long)full && tf[0].sectors == 2 && tf[0].fixes == in.size() - 1 && ended(0) == -1 && ended(1) == (long)full && dr->snapshot() && last() == full);
        again(in.size()); powerLost(); boot(); lastPage(0)[9] ^= 1; // and the first one's last page damaged: the last fix before it
        CHECK(one(&rd) < (long)full && tf[0].endSod > tf[0].startSod && dr->snapshot() && last() == tf[0].endSod);
        again(in.size()); powerLost(); boot(); ram->m[TRACK_FIRST_SECTOR * SECTOR + 40] ^= 1; CHECK(one(&rd) == (long)in[0].sod && ended(1) == (long)in[0].sod); // its first: none readable, the file's first fix
        again(in.size()); ram->noProgram = true; CHECK(!tl->flush()); ram->noProgram = false; // the second sector's first page refused, then the close
        CHECK(tl->close() && ended(0) == -1 && ended(1) == (long)full); boot(); CHECK(one(&rd) == (long)full && ram->readBytes < (long)SECTOR && tf[0].sectors == 2 && tf[0].fixes == in.size() - 1 && dr->snapshot() && last() == full);
        again(in.size() - 1); CHECK(tl->close() && ram->erases == 1 && PageReader::whole(lastPage(0), PAGE) && ended(0) == (long)full && one(&rd) == (long)full && tf[0].sectors == 1);
        lastPage(0)[9] ^= 1; boot(); CHECK(one(&rd) == (long)full && dr->snapshot() && last() < full); // its last page damaged since: the end stands
        again(in.size() - 1); CHECK(tl->flush()); powerLost(); boot(); lastPage(0)[9] ^= 1; CHECK(one(&rd) < (long)full && dr->snapshot() && last() == tf[0].endSod); // ended by a power loss: the last fix that can be read
        // the drive's reader, used for the listing, then for the blocks: every order of files right
        fresh(); w = Walk(9847, 0, 5, 5); in.clear(); for (int k = 0; k < 6; k++) { for (int i = 0; i < 150; i++) in.push_back(w.step()), tl->append(in.back(), 3, 1); boot(); w.f.sod += 10; }
        for (int k = 0; k < 2; k++) { CHECK(dr->snapshot()); std::vector<Fix> out; for (auto &f : nmea()) for (auto &x : parse(f.data)) out.push_back(x); bool ok = out.size() == in.size(); for (size_t i = 0; ok && i < in.size(); i++) ok = same(in[i], out[i]); CHECK(ok); }
    }
    if (part()) { // the other files' dates: the battery log's newest line that has one, as at the plug-in; none for the rest
        const uint32_t none = 0x00210000, T = 1798000000; const std::string csv = "X1_battery.csv"; Reading r; r.logger = true, r.mv = 4100; // T: 2026-12-23 04:26:40
        // TST-battery_file_date_no_time: Beside a track of 2026 an empty battery log's file is dated 1980-01-01, and so is, a few lines on, that of a log of undated boots alone. Verifies RUL-battery_file_date_no_time.
        fresh(); Walk w(9847, 36000, 5, 5); for (int i = 0; i < 10; i++) tl->append(w.step(), 3, 1); // a track, so that the drive has a newest date
        dr->setPin(42), dr->setAddress(0x04A5B6C7u, 0xFFFF1203u); CHECK(dr->snapshot() && dated(entry("X1_2026-12-17_100001.nmea"), fatTime(12, 17, 10, 0, 1), fatTime(12, 17, 10, 0, 10)));
        CHECK(dated(entry(csv), none, none)); // empty
        // TST-pin_and_address_file_dates: The PIN's file and the address's file are both dated 1980-01-01, as made and as written. Verifies RUL-pin_address_file_dates.
        CHECK(dated(entry("X1_PIN_000042.txt"), none, none) && dated(entry(dr->addressName()), none, none) && dated(chain(2, 0).substr(0, 32), none, none));
        for (int i = 0; i < 3; i++) { bl->keep(5, r, 0), bl->keep(70, r, 0); boot(); }
        CHECK(dr->snapshot() && bl->newest() == 0 && dated(entry(csv), none, none)); // undated boots alone
        bl->keep(10, r, 0), bl->anchor(20, T + 60), bl->anchor(40, T + 40), bl->keep(3640, r, 0); // the boot's last anchor
        // TST-battery_file_date: The battery log's file is dated at its newest line, reckoned from its boot's last anchor, and a check in this block shows undated boots after it changing nothing. Verifies RUL-battery_file_date.
        CHECK(dated(entry(csv), none, none) && dr->snapshot() && bl->newest() == T + 3640 && dated(entry(csv), fatTime(12, 23, 5, 27, 20), fatTime(12, 23, 5, 27, 20)));
        bl->anchor(3700, T + 9000); CHECK(bl->newest() == T + 3640 && dr->snapshot() && bl->newest() == T + 9000);
        for (int i = 0; i < 2; i++) { boot(); bl->keep(5, r, 0), bl->keep(70, r, 0); }
        CHECK(dr->snapshot() && bl->newest() == T + 9000 && dated(entry(csv), fatTime(12, 23, 6, 56, 40), fatTime(12, 23, 6, 56, 40))); // undated boots after it
        boot(); bl->keep(8, r, T + 20008); bl->keep(100, r, 0); CHECK(dr->snapshot() && bl->newest() == T + 20100); // dated by its boot's line alone
        fresh(); for (uint32_t i = 0; i < 9000; i++) { if (i % 50 == 0) boot(); bl->keep(i % 50, r, 0); } // full of undated boots: each line read once at the plug-in, none for the directory
        ram->readBytes = 0; CHECK(bl->newest() == 0 && ram->readBytes == (long)((bl->next() - bl->oldest()) * LINE_BYTES));
        CHECK(dr->snapshot()); ram->readBytes = 0; CHECK(dated(chain(2, 0).substr(96, 32), none, none) && ram->readBytes == 0);
    }
    if (argc > 1 && mine_ == parts_ - 1) { // an image for the tools that read real drives, and the fixes it must hold
        fresh(); Walk w(9847, 85000, 270000000, 540000000); FILE *ref = fopen((std::string(argv[1]) + ".ref").c_str(), "w"); Fix f;
        for (int i = 0; i < 6000; i++) { f = w.step(); tl->append(f, 3, 473); fprintf(ref, "%ld %.7f %.7f\n", 946684800L + f.day * 86400L + (long)f.sod, f.lat / 6e6, f.lon / 6e6); if (i == 4000) tl->close(); }
        Reading rd; for (uint32_t i = 0; i < 700; i++) rd.mv = (uint16_t)(4300 - i), bl->keep(i * 60, rd, 1798000000 + i * 60); fclose(ref); dr->setAddress(0x04A5B6C7u, 0xFFFF1203u); dr->setPin(42); dr->snapshot(); FILE *o = fopen(argv[1], "wb"); uint8_t s[512];
        for (uint32_t l = 0; l < Drive::sectors(); l++) { // sparse: the volume is 2.3 GB, nearly all of it empty
            dr->read(l, s); bool zero = true; for (uint8_t x : s) zero &= x == 0;
            if (zero) fseek(o, 512, SEEK_CUR); else fwrite(s, 1, 512, o);
        }
        fflush(o); CHECK(ftruncate(fileno(o), (off_t)Drive::sectors() * 512) == 0); fclose(o);
    }
    if (part()) { // the charge's groups: every percent has its number of slow red pulses
        bool right = true;
        for (int p = 0; p <= 100; p++) {
            const int want = p < 20 ? 1 : p < 40 ? 2 : p < 60 ? 3 : p < 80 ? 4 : 5; const uint8_t step = stepOf((uint8_t)p);
            int pulses = 0; bool was = false; for (uint32_t t = 0; t < chargeGroupMs(step); t++) { const Light l = lightAt(Show::Charging, true, step, t); pulses += l.r && !was; was = l.r; }
            right &= step == want && pulses == want;
        }
        // TST-pulses_for_every_percent: From 0 to 100 % the charge is shown as 1 pulse below 20 %, 2 from 20, 3 from 40, 4 from 60 and 5 from 80 %. Verifies RUL-charge_as_slow_pulses.
        CHECK(right && stepOf(39) == 2 && stepOf(40) == 3);
    }
    if (part()) { // full: not in the first minute, then to the unplugging
        ChargeNag n; n.plugged(); n.answered(LEAVE_NAG_OFF); n.update(30, 95, false, true, false); n.update(59, 95, false, true, false); const bool early = n.fullSeen();
        n.update(60, 95, false, true, false); const bool seen = n.fullSeen(); bool holds = true;
        for (uint32_t t = 61; t < 4000; t++) n.update(t, 90, false, false, false), holds &= n.fullSeen() && !n.red(false); // topping up, settled lower
        n.plugged();
        // TST-full_from_the_second_minute: Full told at 30 and 59 s after the plug does not count, at 60 s it does and holds with the charger busy again and the charge lower, until the next plug. Verifies RUL-full_holds_to_unplugging.
        CHECK(!early && seen && holds && !n.fullSeen());
    }
    if (part()) { // an ask's window with no phone: leave to nag, but not with the nag off
        const auto beeps = [](uint8_t leave, bool &off, bool &aloud) { ChargeNag n; int k = 0; n.plugged(); const uint8_t ask = n.update(60, 82, false, false, false).ask; n.answered(leave);
            for (uint32_t t = 61; t < 660; t++) k += n.update(t, 82, false, false, false).beeps;
            const int before = k; k = 0; const uint8_t again = n.update(660, 82, false, false, false).ask; for (uint32_t t = 661; t < 720; t++) k += n.update(t, 82, false, false, true).beeps;
            n.unanswered(); const int during = k; k = 0; for (uint32_t t = 720; t < 1260; t++) k += n.update(t, 82, false, false, false).beeps;
            off = n.nagOff(), aloud = n.aloud(); return ask == CAUSE_AT_80 && again == CAUSE_ASK && !before && !during ? k : -1; };
        bool off, aloud; const int dnd = beeps(0, off, aloud); const bool nags = !off && aloud; const int none = beeps(LEAVE_NAG_OFF, off, aloud);
        // TST-no_phone_keeps_nag_off: After an ask's window with no phone the X1 beeps two a minute if the last answer was Do Not Disturb, and never if it was the nag off. Verifies RUL-no_phone_is_leave.
        CHECK(dnd == 2 * 9 && nags && none == 0 && off && !aloud);
    }
    if (part()) { // the last charge: every field of its record from a charge, and through the file
        const ChargeTable inUse = chargeTable; CHECK(drainTable(184)); Curve q; for (int i = 0; i <= 50; i++) q.s[(size_t)i] = (uint16_t)(332 * i);
        CHECK(q.unknown(0, 50).into(chargeCurve)); // 166 s a percent, no voltages
        const auto is = [](const ChargeRecord &r, int before, int after, int minutes, int past80, bool nagOff, bool counted) { return r.before == before && r.after == after && r.minutes == minutes && r.past80 == past80 && r.nagOff == nagOff && r.counted == counted && !r.beforeEstimate && !r.afterEstimate; };
        const auto stored = [](const Cycles &y) { uint8_t b[CYCLES_BYTES]; y.write(b); Cycles k; CHECK(k.read(b, sizeof b) && k.cycles() == y.cycles()); return k.last(); };
        Cycles y; ChargeCount c; c.plugged(true, 0, 3700, OffCable(), 3950); c.at(4980, true, false, false, 3950); c.unplugged(89, 5, true); const ChargeRecord counted = c.result(); const bool first = y.add(c.rested(4010));
        // TST-last_charge_all_fields: A charge from 40 % gives a record with before, after, the minutes on the cable and past 80 %, the nag off and counted, as counted at the unplugging, with the reading a minute after, and read back from the file (that the message to the phone tells them is the device's part). Verifies RUL-last_charge_fields.
        CHECK(is(counted, 40, 70, 89, 5, true, false) && first && y.cycles() == 31 && is(y.last(), 40, 71, 89, 5, true, true) && is(stored(y), 40, 71, 89, 5, true, true));
        c = ChargeCount(); c.plugged(true, 0, 3700, OffCable(), 3950); c.at(500, true, false, false, 3950); c.unplugged(8, 0, false); // 3 %: not counted
        CHECK(!y.add(c.rested(3730)) && is(y.last(), 40, 43, 8, 0, false, false) && is(stored(y), 40, 43, 8, 0, false, false));
        chargeTable = inUse; chargeCurve.reset();
    }
    if (part()) { // which readings make a line, each cause alone
        const auto reading = [](int mv, int temp = NO_TEMP) { Reading r; r.mv = (uint16_t)mv, r.temp = (int16_t)temp; return r; };
        {
            LinePicker p; Reading r = reading(4000); r.logger = true; p.taken(0, r); const bool none = p.due(10, r); r.temp = 200; const bool first = p.due(10, r); p.taken(10, r); const bool same = p.due(20, r);
            r.temp = 201; const bool tenth = p.due(20, r); r.temp = 202; const bool up = p.due(20, r); r.temp = 198; const bool down = p.due(20, r);
            // TST-picker_first_temperature: After a line without a temperature the first one makes a line, and then only one two tenths of a degree from it, up or down (that none is read on the cable or with the logger off is the device's part). Verifies RUL-log_line_temperature.
            CHECK(!none && first && !same && !tenth && up && down);
        }
        bool alone = true;
        for (bool Reading::*flag : {&Reading::plugged, &Reading::charging, &Reading::logger}) {
            LinePicker p; Reading r = reading(4000, 200); p.taken(0, r); alone &= !p.due(10, r);
            r.*flag = true; alone &= p.due(10, r); p.taken(10, r); alone &= !p.due(20, r); r.*flag = false; alone &= p.due(20, r);
        }
        // TST-picker_each_state_alone: The cable, the charger or the logger changing by itself, the voltage and the temperature the same, makes a line, and so does its going back. Verifies RUL-log_line_state_change.
        CHECK(alone);
        bool counts = true;
        for (bool Reading::*flag : {&Reading::plugged, &Reading::logger}) { // the change at 4005 mV and second 10 starts the count
            LinePicker p; p.taken(0, reading(4000)); Reading r = reading(4005); r.*flag = true; p.taken(10, r);
            counts &= !p.due(3609, r) && p.due(3610, r); r.mv = 4010; counts &= !p.due(20, r); r.mv = 4014; counts &= !p.due(20, r); r.mv = 4015; counts &= p.due(20, r); r.mv = 3996; counts &= !p.due(20, r); r.mv = 3995; counts &= p.due(20, r);
        }
        { // the first reading after a boot line; then a line for the charger alone, which starts no count
            LinePicker p; p.taken(0, reading(3900)); p.restart(); p.taken(500, reading(4000)); counts &= !p.due(4099, reading(4009)) && p.due(4100, reading(4000)) && p.due(510, reading(4010));
            Reading r = reading(4005); r.charging = true; p.taken(510, r); counts &= !p.due(4099, r) && p.due(4100, r); r.mv = 4009; counts &= !p.due(520, r); r.mv = 4010; counts &= p.due(520, r);
        }
        // TST-picker_count_starts: The 10 mV and the hour count from the line that a change of the cable or of the logger or the first reading after a boot line made, and not from one that the charger alone made. Verifies RUL-log_steps_count_from.
        CHECK(counts);
        Settled s; const int one = s.add(4000), two = s.add(4060); for (int i = 0; i < 3; i++) s.add(4060);
        const int six = s.add(4060), seven = s.add(4060);
        // TST-mean_of_exactly_six: The reading of 4000 mV still counts among the last six and is gone at the seventh, and fewer than six give the mean of those there are (which lines are of a single reading is the device's part). Verifies RUL-log_voltage_mean.
        CHECK(one == 4000 && two == 4030 && six == 4050 && seven == 4060);
    }
    if (part()) { // a boot line's UTC: none before an anchor, the clock's before a reading
        const uint32_t T = 1798000000; uint8_t b[LINE_BYTES]; LogLine l, m;
        fresh(); CHECK(bl->anchor(90, T + 90) && bl->next() == 2 && bl->raw(0, b) && readLine(b, l) && bl->raw(1, b) && readLine(b, m));
        // TST-boot_line_before_an_anchor: When a start's first line is an anchor, a boot line with number 1 and no UTC comes just before it, and the anchor has its second and its UTC. Verifies RUL-log_boot_line.
        CHECK(l.kind == LineKind::Boot && l.a == 1 && l.utc == 0 && m.kind == LineKind::Anchor && m.a == 90 && m.utc == T + 90);
        boot(); CHECK(bl->keep(90, Reading(), T + 90) && bl->next() == 4 && bl->raw(2, b) && readLine(b, l) && l.kind == LineKind::Boot && l.a == 2 && l.utc == T);
    }
    if (part()) { // the app's table: the bounds of its size and drain, and what is worth writing
        const auto message = [](const std::vector<uint8_t> &p, uint16_t drain, uint8_t flags = 0) {
            std::vector<uint8_t> m = {MSG_TABLE, flags, (uint8_t)drain, (uint8_t)(drain >> 8), (uint8_t)3300, (uint8_t)(3300 >> 8), (uint8_t)p.size()};
            m.insert(m.end(), p.begin(), p.end()); const uint16_t c = crc16(m.data(), m.size()); m.push_back((uint8_t)c), m.push_back((uint8_t)(c >> 8)); return m; };
        const auto takes = [&](ChargeTable &t, const std::vector<uint8_t> &p, uint16_t drain, uint8_t flags = 0) { const auto m = message(p, drain, flags); return t.take(m.data(), m.size()); };
        const auto rising = [](int n) { std::vector<uint8_t> p; for (int i = 0; i < n; i++) p.push_back((uint8_t)std::min(100, i)); return p; };
        ChargeTable t; const bool most = takes(t, rising(128), 200) && t.top() == 3300 + 1270 && t.percent(3800) == 50; const uint16_t was = t.crc(); const bool over = takes(t, rising(129), 200), stays = t.crc() == was && t.top() == 3300 + 1270;
        // TST-table_of_2_to_128_values: A table of 128 values and one of 2 are taken, and one of 129, otherwise right, is refused and leaves the one in use. Verifies RUL-table_checked_for_damage.
        CHECK(most && !over && stays && takes(t, {0, 100}, 200) && t.top() == 3310 && t.percent(3305) == 50);
        ChargeTable low, high;
        // TST-table_any_drain_but_0: The smallest and the largest drain the message can carry, 1 and 65535 hundredths, are taken as they are. Verifies RUL-table_no_limits.
        CHECK(takes(low, rising(101), 1) && low.drain() == 1 && takes(high, rising(101), 65535) && high.drain() == 65535);
        ChargeTable kept, step, more, flag; auto one = rising(101); one[50] = 51;
        CHECK(takes(kept, rising(101), 200) && takes(step, one, 200) && takes(more, rising(102), 200) && takes(flag, rising(101), 200, 2) && flag.crc() != kept.crc());
        // TST-table_written_for_a_step: On another day a table with one step a whole percent higher, or with a step more, is worth writing, and one that differs in a flag alone is not. Verifies RUL-table_written_for_a_change.
        CHECK(ChargeTable::worthKeeping(kept, 5, step, 6) && ChargeTable::worthKeeping(kept, 5, more, 6) && !ChargeTable::worthKeeping(kept, 5, flag, 6));
        // TST-drain_before_the_app: A table that came from no app has a drain of 186 hundredths of a percent an hour. Verifies RUL-drain_of_a_new_x1.
        CHECK(!ChargeTable().own() && ChargeTable().drain() == 186);
    }
    if (part()) { // the battery log's file: its columns, and a line that cannot be read
        fresh(); chargeTable.reset(); const uint32_t T = 1798000000; // 2026-12-23 04:26:40
        const auto row = [](uint32_t at) { char o[BatteryLog::ROW]; bl->row(at, o); return std::string(o, sizeof o); };
        CHECK(!strcmp(BatteryLog::heading(), "boot,seconds,utc,kind,millivolts,celsius,percent,logger,plugged,charging,rest,loaded\r\n"));
        bool Reading::*const flags[5] = {&Reading::logger, &Reading::plugged, &Reading::charging, &Reading::rest, &Reading::loaded}; bool right = true;
        for (uint32_t i = 0; i < 5; i++) {
            Reading r; r.mv = 4110, r.temp = 215; r.*flags[i] = true; CHECK(bl->keep(30 + i, r, T + 30 + i)); std::string marks = ",0,0,0,0,0\r\n"; marks[1 + 2 * i] = '1';
            right &= row(1 + i) == "0000001,000003" + std::to_string(i) + ",2026-12-23T04:27:1" + std::to_string(i) + "Z,R,4110,+21.5,080" + marks;
        }
        // TST-csv_each_column: A reading's row has the boot, the second, the UTC, the kind, the millivolts, the temperature and the percent, then the logger, the cable, the charger, the minute after and the loaded mark each in its own column, in the heading's order. Verifies RUL-battery_file_columns.
        CHECK(right);
        std::vector<std::string> was; for (uint32_t i = 0; i < bl->next(); i++) was.push_back(row(i));
        const std::string bad = std::string(7, ' ') + "," + std::string(7, ' ') + "," + std::string(20, ' ') + ",X," + std::string(4, ' ') + "," + std::string(5, ' ') + "," + std::string(3, ' ') + ", , , , , \r\n"; bool told = bad.size() == BatteryLog::ROW;
        for (int k = 0; k < 64; k++) { uint8_t &x = ram->m[BatteryLog::HEAD + 3 * LINE_BYTES + (size_t)k / 8]; x ^= (uint8_t)(1 << k % 8); bl->redate(); for (uint32_t i = 0; i < was.size(); i++) told &= row(i) == (i == 3 ? bad : was[i]); x ^= (uint8_t)(1 << k % 8); }
        // TST-csv_damaged_line_is_x: With any one bit of a line turned in the flash its row is of kind X with blanks for the rest, and the rows beside it are as before. Verifies RUL-battery_file_unreadable_line.
        CHECK(told);
    }
    if (part()) { // a load: each check singled out, the log otherwise right
        const auto line = [](LineKind k, uint32_t a, bool loaded = true) { LogLine l; l.kind = k, l.a = a; if (k == LineKind::Reading) l.r.mv = 3900, l.r.loaded = loaded; std::vector<uint8_t> b(LINE_BYTES); writeLine(l, b.data()); return b; };
        std::string why; // "" taken, else the reason; "more": still waiting for lines
        const auto load = [&](const std::vector<std::vector<uint8_t>> &lines, int count = 0, uint32_t crcOff = 0) {
            std::vector<uint8_t> raw, buf; for (auto &l : lines) raw.insert(raw.end(), l.begin(), l.end());
            char t[40]; snprintf(t, sizeof t, "%d %08X\n", (int)lines.size() + count, (unsigned)(crc32(raw.data(), raw.size()) ^ crcOff)); std::string s = t; for (size_t i = 0; i < raw.size(); i++) { snprintf(t, sizeof t, "%02X", raw[i]); s += t; if (i % LINE_BYTES == LINE_BYTES - 1) s += "\n"; }
            LogLoader d; d.begin(); why = "more";
            for (char c : s) { const LogLoader::Step st = d.feed(c, 1); if (st == LogLoader::Step::Ready) buf.resize(d.lines() * LINE_BYTES), d.room(buf.data()); if (st == LogLoader::Step::Whole) return why = "", why; if (st == LogLoader::Step::Refused) return why = d.why(), why; }
            return why; };
        const auto B = LineKind::Boot, A = LineKind::Anchor, R = LineKind::Reading;
        const std::vector<std::vector<uint8_t>> good = {line(B, 1), line(R, 10), line(A, 20), line(B, 2), line(R, 5)}; auto crc = good; crc[1][7] ^= 1;
        // TST-load_each_check_alone: A right log is taken, and with one fault alone it is refused for that fault, a line's CRC-8, the CRC-32, no boot line first, the boots not rising, the seconds going back or a reading without the mark, and a count of one more is not whole. Verifies RUL-load_checks.
        CHECK(load(good).empty() && load(crc) == "a line's own CRC is wrong" && load(good, 0, 1) == "the CRC-32 is wrong" && load(good, 1) == "more" && !load(good, -1).empty() && load({line(R, 10), line(R, 20)}) == "it does not begin with a boot" &&
              load({line(A, 10), line(B, 1)}) == "it does not begin with a boot" && load({line(B, 2), line(R, 1), line(B, 2)}) == "the boots' numbers do not rise" && load({line(B, 1), line(R, 10), line(R, 9)}) == "a boot's seconds go back" && load({line(B, 1), line(R, 10, false)}) == "a reading not marked loaded");
        const bool alone = load({line(B, 1)}).empty(), refused = !load({line(B, 1), line(LineKind::None, 0)}).empty() && why != "more";
        fresh(); bool ok = true; Reading r; r.logger = true; const uint32_t T = 1798000000;
        for (uint32_t i = 0; i < 15000; i++) { r.mv = (uint16_t)(3400 + i % 800); ok &= i % 3 == 0 ? bl->keep(i, r, 0) : i % 3 == 1 ? bl->sample(i, r, 0) : bl->anchor(i, T + i); // round the 16 sectors
            if (i == 14000) { ram->m[(bl->next() - 1) / BatteryLog::PER % LOG_SECTORS * SECTOR + BatteryLog::HEAD + (bl->next() - 1) % BatteryLog::PER * LINE_BYTES + 2] ^= 4; boot(); } } // a damaged place, a restart, and on
        { LogSender s; uint8_t m[LogSender::BYTES_MAX]; s.begin(*bl, bl->next() - 1000, 244, 0); while (s.message(m, 1)) s.sent(1); } // telling a bad place writes nothing either
        int none = 0, whole = 0, damaged = 0; for (uint32_t s = 0; s < LOG_SECTORS; s++) for (uint32_t i = 0; i < BatteryLog::PER; i++) { LogLine l; const uint8_t *p = &ram->m[s * SECTOR + BatteryLog::HEAD + i * LINE_BYTES]; if (readLine(p, l)) whole++, none += l.kind == LineKind::None; else damaged += u32(p) != 0xFFFFFFFF; }
        // TST-none_never_in_the_flash: A load with a line of type none is refused, and after 15000 calls for a line, a damaged place and a restart among them, no place of the log's sectors reads as type none. Verifies RUL-log_line_none_never_written.
        CHECK(alone && refused && ok && whole > 7000 && damaged == 1 && none == 0);
    }
    if (part()) { // a line's bytes, each type; what the X1 tells for a place gone bad
        const auto is = [](const uint8_t *b, std::vector<uint8_t> want) { want.push_back(crc8(want.data(), 7)); return want.size() == LINE_BYTES && !memcmp(b, want.data(), LINE_BYTES); };
        const auto bytes = [&](LineKind k, uint32_t a, uint32_t utc, const std::vector<uint8_t> &want) { LogLine l; l.kind = k, l.a = a, l.utc = utc; uint8_t b[LINE_BYTES]; writeLine(l, b); return is(b, want); };
        // TST-boot_line_bytes: A boot line numbered 3 at five seconds into 2026 has type 1, the 3 in A and the 5 in B. Verifies RUL-log_line_boot.
        CHECK(bytes(LineKind::Boot, 3, 1767225605, {0x10, 0, 0, 0xC0, 0, 0, 5}));
        uint8_t b[LINE_BYTES]; fresh(); CHECK(bl->keep(0, Reading(), 0) && bl->raw(0, b));
        // TST-boot_line_bytes_no_utc: A boot line without a trusted UTC has all ones in B, also as the log writes it. Verifies RUL-log_line_boot_no_utc.
        CHECK(bytes(LineKind::Boot, 1, 0, {0x10, 0, 0, 0x7F, 0xFF, 0xFF, 0xFF}) && is(b, {0x10, 0, 0, 0x7F, 0xFF, 0xFF, 0xFF}));
        // TST-anchor_line_bytes: An anchor 90 s after the boot at 95 s into 2026 has type 2, the 90 in A and the 95 in B. Verifies RUL-log_line_anchor.
        CHECK(bytes(LineKind::Anchor, 90, 1767225695, {0x20, 0, 0x16, 0x80, 0, 0, 0x5F}));
        // TST-reading_bytes_no_temperature: A reading of nothing else and without a temperature has the ten bits of the temperature all ones, also as the log writes it. Verifies RUL-log_line_no_temperature.
        CHECK(bytes(LineKind::Reading, 0, 0, {0x30, 0, 0, 0, 0x01, 0xFF, 0x80}) && bl->raw(1, b) && is(b, {0x30, 0, 0, 0, 0x01, 0xFF, 0x80}));
        for (uint32_t i = 1; i < 6; i++) { Reading r; r.mv = 3900, r.temp = 200; bl->keep(i, r, 0); }
        ram->m[BatteryLog::HEAD + 3 * LINE_BYTES + 4] ^= 0x10; LogSender s; uint8_t m[LogSender::BYTES_MAX]; s.begin(*bl, 0, 244, 0); const size_t n = s.message(m, 1);
        // TST-bad_place_told_as_zeros: A place whose line is damaged is told to the phone as a line of zeros with their CRC-8, and the lines beside it as they are. Verifies RUL-log_line_none.
        CHECK(n == 10 + 7 * LINE_BYTES && is(m + 8 + 3 * LINE_BYTES, {0, 0, 0, 0, 0, 0, 0}) && !memcmp(m + 8, &ram->m[BatteryLog::HEAD], 3 * LINE_BYTES) && !memcmp(m + 8 + 4 * LINE_BYTES, &ram->m[BatteryLog::HEAD + 4 * LINE_BYTES], 3 * LINE_BYTES));
    }
    if (part()) { // the RTC chip's 16 registers
        uint8_t r[16]; memset(r, 0xEE, sizeof r); rtcInitRegs(1797772800, r); // 2026-12-20 13:20:00, a Sunday
        const uint8_t want[16] = {0x00, 0x20, 0x13, 0x01, 0x20, 0x12, 0x26, 0x00, 0x80, 0x80, 0x80, 0x00, 0x00, 0x02, 0x00, 0x40};
        // TST-clock_chip_every_register: For a time every one of the 16 registers has its value, the time, the RAM, the alarm, the timer, the extension, the flags and the control (that all are written to the chip at each setting is the device's part). Verifies RUL-rtc_registers_all_set.
        CHECK(!memcmp(r, want, sizeof r));
    }
    if (part()) { // the messages of the battery log, one by one, from the first to the last
        fresh(); Reading r; r.logger = true; for (uint32_t i = 0; i < 1500; i++) r.mv = (uint16_t)(3400 + i % 700), bl->keep(i, r, 0);
        LogSender s; uint8_t m[LogSender::BYTES_MAX]; s.begin(*bl, 0, 244, 0); uint32_t at = 0; int count = 0, last = 0; bool right = sizeof m == 242;
        while (s.state() == LogSender::State::Sending && count < 100) {
            const size_t n = s.message(m, 1); if (!n) break;
            const uint32_t lines = std::min<uint32_t>(29, bl->next() - at); const bool end = at + lines == bl->next(); const uint16_t c = crc16(m, n - 2); LogLine l;
            right &= n == (end ? 10 + 8 * lines : 242) && m[0] == 0x85 && m[1] == 0x34 && m[2] == 0x12 && u32(m + 3) == at && m[7] == (lines | (end ? 0x80 : 0)) && m[n - 2] == (uint8_t)c && m[n - 1] == (uint8_t)(c >> 8);
            for (uint32_t i = 0; i < lines; i++) { uint8_t b[LINE_BYTES]; right &= bl->raw(at + i, b) && !memcmp(b, m + 8 + 8 * i, 8) && readLine(m + 8 + 8 * i, l); }
            s.sent(1); at += lines, count++, last += end;
            if (count % LogSender::BATCH == 0 || end) { uint8_t a[9] = {MSG_LOG_RECEIPT, 0x34, 0x12, (uint8_t)at, (uint8_t)(at >> 8), (uint8_t)(at >> 16), (uint8_t)(at >> 24)}; const uint16_t k = crc16(a, 7); a[7] = (uint8_t)k, a[8] = (uint8_t)(k >> 8); s.receipt(a, sizeof a, 1); }
        }
        // TST-message_85_full_size: A log of 1501 lines goes in 51 messages of 29 lines and 242 bytes and one of 22, each with the id, its first line's position, the number of lines, the lines with their CRC-8 and the CRC-16, the last one alone marked as such. Verifies RUL-msg_85_log.
        CHECK(right && count == 52 && last == 1 && at == 1501 && s.state() == LogSender::State::Done);
    }
    if (part()) { // the charge read off the cable: the voltage's alone, whatever the charging curve
        const ChargeTable inUse = chargeTable; CHECK(drainTable(184)); Curve line, bent; for (int i = 0; i <= 50; i++) line.s[(size_t)i] = (uint16_t)(332 * i);
        line.unknown(0, 50), bent.unknown(0, 50); const auto counted = [] { ChargeCount c; c.plugged(true, 0, 3700, OffCable(), 3950); c.at(1400, true, false, false, 3950); c.unplugged(23, 0, false); return c; };
        chargeCurve.reset(); std::vector<uint8_t> was; for (int mv = 3000; mv <= 4400; mv++) was.push_back(percentOf(mv));
        CHECK(line.into(chargeCurve)); ChargeCount a = counted(); CHECK(bent.into(chargeCurve)); ChargeCount b = counted(); bool same = true; for (int mv = 3000; mv <= 4400; mv++) same &= percentOf(mv) == was[(size_t)(mv - 3000)];
        // TST-curve_leaves_the_unplugged_charge: Another charging curve changes the charge counted on the cable and neither the percent of any voltage nor the charge read a minute after the unplugging. Verifies CON-log_curve_unplugged_untouched.
        CHECK(same && a.percent() == 48 && b.percent() == 52 && a.rested(3800).after == 50 && b.rested(3800).after == 50);
        chargeTable = inUse; chargeCurve.reset();
    }
    { // the orbit files: their slots, the help and a push's gifts to the receiver, the run into the receiver's own flash
        using Files = std::vector<std::vector<uint8_t>>;
        struct WordFlash : Nvm { // words only, programming clears bits, erase by page; the lowest and the highest place touched
            std::vector<uint8_t> m = std::vector<uint8_t>(0x100000, 0xFF); uint32_t lo = 0xFFFFFFFF, hi = 0;
            void touched(uint32_t a, size_t n) { lo = std::min(lo, a), hi = std::max(hi, a + (uint32_t)n); }
            bool read(uint32_t a, void *o, size_t n) override { if (a + n > m.size()) return false; memcpy(o, &m[a], n); return true; }
            bool write(uint32_t a, const void *i, size_t n) override {
                if (a % 4 || n % 4 || a + n > m.size()) return false;
                touched(a, n); for (size_t k = 0; k < n; k++) m[a + k] &= ((const uint8_t *)i)[k];
                return !memcmp(&m[a], i, n);
            }
            bool erase(uint32_t a) override { if (a % NVM_PAGE || a + NVM_PAGE > m.size()) return false; touched(a, NVM_PAGE); memset(&m[a], 0xFF, NVM_PAGE); return true; }
        };
        const uint32_t base = 0x84000, now = 1766102400, h0 = gpsHour(now) - gpsHour(now) % 6; // 2025-12-19 00:00:00 UTC; the 6-hour set valid then
        const auto offer = [](const Files &f, uint32_t first) { EpoHeader h; h.version = EPO_PROTOCOL, h.utc = 1766102400; for (size_t k = 0; k < f.size(); k++) h.files[k] = {true, first, (uint32_t)f[k].size(), crc32(f[k].data(), f[k].size())}; return h; };
        const auto push = [](EpoSlots &s, const Files &f, const EpoHeader &h, uint8_t want) { // the files wanted, in pieces; true: just those were wanted, and the set was taken
            uint8_t big; const uint8_t w = s.wanted(h, big); if (w != want || big || !s.begin(h, w)) return false;
            for (size_t k = 0; k < f.size(); k++) if (w & 1 << k) for (size_t o = 0; o < f[k].size(); o += 240) s.data(k, (uint32_t)o, f[k].data() + o, std::min<size_t>(240, f[k].size() - o));
            FileResult r[EPO_KINDS]; bool taken = false; s.end(r, taken); return taken; };
        const auto holds = [](const EpoSlots &s, const Files &f) { for (size_t k = 0; k < f.size(); k++) { std::vector<uint8_t> b(f[k].size()); if (s.held(k).size != b.size() || !s.read(k, 0, b.data(), b.size()) || b != f[k]) return false; } return true; };
        const auto filling = [](int seed) { Files f; for (size_t len : {65536, 65536, 49152}) { std::vector<uint8_t> v(len); for (size_t i = 0; i < len; i++) v[i] = (uint8_t)(i * 7 + (size_t)seed * 13 + (i >> 8) * 3 + f.size() * 101); f.push_back(v); } return f; }; // files as large as their rooms
        const auto orbits = [h0] { // sets of 6 h as the files have them: GPS + GLONASS 4 from the one before now on, Galileo and BDS 3 behind their ionosphere record
            Files f(3); const auto rec = [&](size_t k, int set, int sv) { const uint32_t hour = h0 + (uint32_t)(6 * set); std::vector<uint8_t> r(72, 0x11); r[0] = (uint8_t)hour, r[1] = (uint8_t)(hour >> 8), r[2] = (uint8_t)(hour >> 16), r[3] = (uint8_t)sv; f[k].insert(f[k].end(), r.begin(), r.end()); };
            f[1].assign(72, 0x22), f[2].assign(72, 0x22);
            for (int set = -1; set < 3; set++) { for (int sv = 1; sv <= 32; sv++) { rec(0, set, sv); } for (int sv = 65; sv <= 88; sv++) { rec(0, set, sv); } }
            for (int set = 0; set < 3; set++) { for (int sv = 101; sv <= 136; sv++) { rec(1, set, sv); } for (int sv = 201; sv <= 254; sv++) { rec(2, set, sv); } }
            return f; };

        if (part()) { // the slots' places, files as large as their rooms, push after push
            WordFlash n; EpoSlots s(n, base); s.mount(); const Files a = filling(1), b = filling(2);
            const auto at = [&](uint32_t from, const Files &f) { return !memcmp(&n.m[from + 4096], f[0].data(), 65536) && !memcmp(&n.m[from + 69632], f[1].data(), 65536) && !memcmp(&n.m[from + 135168], f[2].data(), 49152); };
            const bool first = push(s, a, offer(a, 100), 7) && at(base, a) && n.lo == base && n.hi == base + 184320;
            // TST-orbitslot_places: Files that fill their rooms lie 4096, 69632 and 135168 bytes into the first slot and, at the next push, into the second one 184320 bytes on, and nothing outside the two is written or erased. Verifies RUL-orbit_slots.
            CHECK(SLOT_SIZE == 184320 && first && push(s, b, offer(b, 106), 7) && at(base, a) && at(base + 184320, b) && n.lo == base && n.hi == base + 2 * 184320);
            bool all = true; for (int i = 0; i < 10; i++) { const Files f = filling(3 + i); all &= push(s, f, offer(f, 112 + 6 * (uint32_t)i), 7) && holds(s, f); }
            // TST-orbitslot_ten_full_pushes: Ten pushes in a row of files as large as their rooms are each taken and read back whole. Verifies CON-push_never_out_of_room.
            CHECK(all && n.lo == base && n.hi == base + 2 * 184320);
        }
        if (part()) { // the same first hour with another CRC-32
            WordFlash n; EpoSlots s(n, base); s.mount(); const Files a = {std::vector<uint8_t>(720, 1), std::vector<uint8_t>(720, 2), std::vector<uint8_t>(720, 3)}; CHECK(push(s, a, offer(a, 100), 7));
            Files b = a; b[1][500] ^= 0x10; uint8_t big; const auto wants = [&](const Files &f, uint32_t first) { return (int)s.wanted(offer(f, first), big); };
            // TST-orbitwant_same_hour_other_crc: Of three files with the first hour held the one with another CRC-32 alone is wanted, and with an earlier first hour it is not (the app's sending of what is wanted is not part of this). Verifies RUL-only_newer_set_stored, RUL-missing_or_older_sent, RUL-xfer_wants_lacking_or_older, RUL-xfer_newer_by_first_hour.
            CHECK(wants(a, 100) == 0 && wants(b, 100) == 2 && wants(b, 99) == 0 && wants(a, 101) == 7);
            // TST-orbitwant_other_crc_stored: That file pushed is stored in the place of the one held, the two others kept. Verifies RUL-only_newer_set_stored.
            CHECK(push(s, b, offer(b, 100), 2) && holds(s, b) && wants(b, 100) == 0);
        }
        if (part()) { // a flash path that erases as it writes: nothing erased for a push
            struct SelfErasing : WordFlash { int erases = 0;
                bool write(uint32_t a, const void *i, size_t k) override { if (a % 4 || k % 4 || a + k > m.size()) return false; memcpy(&m[a], i, k); return true; }
                bool erase(uint32_t a) override { erases++; return WordFlash::erase(a); }
                bool erasesItself() const override { return true; } } n;
            std::fill(n.m.begin(), n.m.end(), 0x5A); EpoSlots s(n, base); s.mount(); bool all = !s.any();
            for (int i = 0; i < 3; i++) { const Files f = filling(20 + i); all &= s.prepareStep() && push(s, f, offer(f, 100 + 6 * (uint32_t)i), 7) && holds(s, f); }
            // TST-orbitslot_no_erase_in_advance: On a flash that erases as it writes the free slot is ready at once, and three whole sets are pushed over old bytes without one page erased by the slots (that the device's path does erase as it writes is not shown here). Verifies RUL-nothing_erased_in_advance.
            CHECK(all && n.erases == 0);
        }
        if (part()) { // what the receiver is given with no position in the header, as the X1's own help has it
            WordFlash n; EpoSlots s(n, base); s.mount(); const Files f = orbits(); CHECK(push(s, f, offer(f, h0), 7));
            const auto give = [&](const EpoHeader &h, uint32_t readyAt) { // every command, each answered at once; the header came at 1000 ms
                HostAid aid; NmeaIn in; std::vector<std::string> v; aid.start(h, s, 1000);
                for (uint32_t t = 1000; t < 100000 && aid.busy(); t += 20) { const char *c = aid.poll(t, in, t >= readyAt); if (!c) continue;
                    v.push_back(c); char b[40], o[60]; snprintf(b, sizeof b, "$PAIR001,%d,0", atoi(c + 5)); const size_t k = nmeaCommand(b, o, sizeof o); Fix x; for (size_t i = 0; i < k; i++) in.feed(o[i], x); }
                CHECK(!aid.busy() && v.size() > 2); v.resize(std::max<size_t>(v.size(), 3)); return v; };
            const auto whole = [](const std::vector<std::string> &v, size_t from, uint32_t hour) { // from there on the $PAIR471 of that hour's set, each satellite once, and no other
                int sys[4] = {}, iono = 0; bool ok = true; std::vector<std::string> seen;
                for (size_t i = from; i < v.size(); i++) { unsigned y = 9, prn = 0; unsigned long w = 0; if (sscanf(v[i].c_str(), "$PAIR471,%u,%X,%lX,", &y, &prn, &w) != 3 || y > 3) { ok = false; continue; }
                    seen.push_back(v[i].substr(0, v[i].find(',', 11))); if (prn == (y == 2 ? 0xFEu : 0xFFu)) iono++; else sys[y]++, ok &= (w & 0xFFFFFF) == hour; }
                std::sort(seen.begin(), seen.end()); ok &= std::adjacent_find(seen.begin(), seen.end()) == seen.end();
                return ok && sys[0] == 32 && sys[1] == 24 && sys[2] == 36 && sys[3] == 54 && iono == 2; };
            EpoHeader h; h.version = EPO_PROTOCOL, h.utc = now; const auto v = give(h, 1000);
            // TST-aidbare_time_first: From a header with the time alone, as the help makes it, the first command is that time (that the help takes it from the clock is main.cpp's). Verifies RUL-help_gives_time.
            CHECK(v[0] == "$PAIR590,2025,12,19,00,00,00");
            bool placed = false; for (auto &c : v) placed |= !c.compare(0, 8, "$PAIR600");
            // TST-aidbare_no_position: With no position in the header no $PAIR600 is ever sent, and an orbit comes right after the time. Verifies RUL-help_gives_no_position, RUL-xfer_receiver_given_position.
            CHECK(!placed && !v[1].compare(0, 9, "$PAIR471,"));
            EpoHeader later = h; later.utc += 6 * 3600; const auto w = give(later, 1000);
            // TST-aidbare_orbits_valid_then: After the time come the orbits of the 6-hour set valid then, every satellite of the four systems once and the two ionosphere records, and nothing else, and six hours later those of the next set. Verifies RUL-help_gives_orbits, RUL-xfer_receiver_given_orbits.
            CHECK(whole(v, 1, h0) && whole(w, 1, h0 + 6));
            EpoHeader p = h; p.hasPos = true, p.lat10 = 123, p.lon10 = -45; const auto q = give(p, 1000);
            // TST-aidbare_position_when_there: The same header with a position has it sent once, between the time and the same orbits. Verifies RUL-xfer_receiver_given_position, RUL-xfer_receiver_given_orbits.
            CHECK(q[1] == "$PAIR600,12.300000,-4.500000,0.0,8000.0,8000.0,0,3000.0" && whole(q, 2, h0));
            h.ms = 500;
            // TST-aidbare_time_counted_on: A header of half a second past midnight, the receiver ready 2.6 s after it arrived, gives the receiver 00:00:03, and ready 2.48 s after it 00:00:02 (that this is done with the logger on is main.cpp's). Verifies RUL-xfer_receiver_given_time.
            CHECK(give(h, 3600)[0] == "$PAIR590,2025,12,19,00,00,03" && give(h, 3480)[0] == "$PAIR590,2025,12,19,00,00,02");
            EpoHeader u; u.version = EPO_PROTOCOL, u.utc = now; HostAid aid; NmeaIn in; std::vector<std::string> r; aid.start(u, s, 1000);
            for (uint32_t t = 1000; t < 6000 && r.size() < 3; t += 20) if (const char *c = aid.poll(t, in, true)) r.push_back(c); // never answered
            // TST-time_sent_again_as_it_is_then: A time the receiver does not answer is sent again 1.5 s and 3 s later with the time of that moment, not the first sending's. Verifies RUL-xfer_receiver_given_time.
            CHECK(r.size() == 3 && r[0] == "$PAIR590,2025,12,19,00,00,00" && r[1] == "$PAIR590,2025,12,19,00,00,01" && r[2] == "$PAIR590,2025,12,19,00,00,03");
        }
        if (part()) { // the charge in `81`: every cause's number, and no last charge
            const uint8_t causes[] = {CAUSE_BUTTON, CAUSE_MORNING, CAUSE_CABLE_IN, CAUSE_CABLE_OUT, CAUSE_AT_80, CAUSE_ASK, CAUSE_SWITCH_OFF, CAUSE_FULL}; bool ok = true;
            for (uint8_t i = 0; i < 8; i++) { ChargeTell c; c.cause = causes[i]; uint8_t t[CHARGE_TELL_BYTES]; memset(t, 0xEE, sizeof t); writeChargeTell(c, t); ok &= t[0] == i; }
            // TST-tellcharge_every_cause: The eight causes of a window, from the button to full, are told as 0 to 7 in the charge's first byte. Verifies RUL-msg_81_charge_cause.
            CHECK(ok);
            uint8_t t[CHARGE_TELL_BYTES]; memset(t, 0xEE, sizeof t); writeChargeTell(ChargeTell(), t);
            // TST-tellcharge_none_past_80: With no last charge the minutes past 80 % are told as 0, right after the last charge's end, which is 255 (that none is told while plugged in is main.cpp's). Verifies RUL-msg_81_last_charge_past_80.
            CHECK(t[11] == 255 && t[12] == 0 && t[13] == 0);
        }

        struct Sent { uint32_t at; std::string text; std::vector<uint8_t> bin; };
        struct Rig { // the run, and a receiver that answers at once: each question, and each binary message that `ack` lets through
            const EpoSlots &s; FlashEpo fe; NmeaIn in; BinIn bin; uint32_t t = 0; std::vector<Sent> sent; int flow = 0;
            int runs = 0, n = 0, texts = 0, bins = 0; std::function<bool(int, int)> ack = [](int, int) { return true; }; // the run's number and the message's in it, from 1
            uint16_t sets[4] = {}; uint32_t first[4] = {}; int keepsGps = -1; // as many GPS sets kept, whatever was sent
            uint32_t lo = 0, hi = 0; int recs = 0;
            explicit Rig(const EpoSlots &slots) : s(slots) { fe.arm(0); }
            void line(const char *body) { char o[120]; Fix x; const size_t k = nmeaCommand(body, o, sizeof o); for (size_t i = 0; i < k; i++) in.feed(o[i], x); }
            bool step(bool free = true, uint32_t ms = 20) { // true: something was sent
                t += ms; FlashEpo::Out o; if (!fe.poll(t, free, in, bin, s, o)) return false;
                char b[96];
                if (o.text) { texts++; sent.push_back({t, o.text, {}});
                    if (!strncmp(o.text, "$PAIR867", 8)) runs++, n = 0, snprintf(b, sizeof b, "$PAIR867,%d", flow);
                    else { const int y = o.text[9] - '0'; snprintf(b, sizeof b, "$PAIR470,%d,%u,%u,%u,0,0,0,0,0,0", y, sets[y], first[y] / 168, first[y] % 168 * 3600); }
                    line(b); return true; }
                bins++, n++; sent.push_back({t, "", std::vector<uint8_t>(o.bin, o.bin + o.n)}); if (!ack(runs, n)) return true;
                const uint8_t *m = o.bin; // a set, once ended, replaces what it held of its system
                if (m[2] == 0xB0) lo = 0xFFFFFFFF, hi = 0, recs = 0;
                if (m[2] == 0xB1 && !(m[6] == 0x22 && m[9] == 0x22)) { const uint32_t h = m[6] | m[7] << 8 | m[8] << 16; lo = std::min(lo, h), hi = std::max(hi, h), recs++; }
                if (m[2] == 0xB2) { const int y = m[6] == 'G' ? 0 : m[6] == 'R' ? 1 : m[6] == 'E' ? 2 : 3; sets[y] = recs ? (uint16_t)((hi - lo) / 6 + 1) : 0, first[y] = recs ? lo : 0; if (!y && keepsGps >= 0) sets[0] = (uint16_t)keepsGps; }
                uint8_t a[14]; const uint8_t pay[5] = {m[2], m[3], 0, 0, 0}; const size_t k = epoMessage(EPO_ACK, pay, 5, a); for (size_t i = 0; i < k; i++) fd(bin, a[i]);
                return true;
            }
            void until(const std::function<bool()> &there) { for (int i = 0; i < 40000 && fe.busy() && !there(); i++) step(); }
            void toEnd() { until([] { return false; }); }
            bool quiet(uint32_t ms) { bool none = true; for (uint32_t i = 0; i < ms; i++) none &= !step(true, 1); return none; } // asked every millisecond, it sends nothing
            bool lastEnds(char system) const { if (sent.empty()) return false; uint8_t e[10]; epoMessage(EPO_END, (const uint8_t *)&system, 1, e); return sent.back().bin == std::vector<uint8_t>(e, e + 10); }
        };
        const auto held = [&](EpoSlots &s) { s.mount(); const Files f = orbits(); return push(s, f, offer(f, h0), 7); };

        if (part()) { // when the run begins, and what it asks first
            WordFlash n; EpoSlots s(n, base); CHECK(held(s));
            const auto begins = [&](uint32_t alsoTaken) { Rig g(s); while (g.sent.empty() && g.t < 100000) g.step(g.t + 20 > 6000 && g.t + 20 != alsoTaken); return g.sent.empty() || g.sent[0].text != "$PAIR867,0,0" ? 0 : g.sent[0].at; };
            // TST-flashrun_waits_30_s: The run sends its first question 30 s after the receiver was last not free, and a moment not free in between starts the 30 s again (what makes it free is main.cpp's). Verifies RUL-orbit_run_waits_30_s.
            CHECK(begins(0) == 36000 && begins(20000) == 50000);
            Rig on(s); on.flow = 1; on.toEnd();
            // TST-flashrun_flow_control_on: A receiver that says its flow control is on ends the run there, with nothing asked of its sets and no orbit sent. Verifies RUL-orbit_run_checks_flow_control.
            CHECK(!on.fe.busy() && on.fe.result == FlashEpo::Result::FlowControlOn && on.sent.size() == 1 && on.sent[0].text == "$PAIR867,0,0");
            // TST-flashrun_earlier_file_not_due: Fewer sets in the receiver do not make a file due that starts earlier than they do, by six hours or by one, and do when it starts with them. Verifies RUL-system_written_when_fewer_sets.
            CHECK(!FlashEpo::due(94, 12, 100, 7) && !FlashEpo::due(99, 12, 100, 7) && FlashEpo::due(100, 12, 100, 7));
        }
        if (part()) { // how long each message is waited for
            WordFlash n; EpoSlots s(n, base); CHECK(held(s));
            Rig a(s); a.ack = [](int run, int m) { return run > 1 || m != 1; }; a.until([&] { return a.bins == 1; }); const bool start = a.sent.back().bin.size() == 10 && a.sent.back().bin[2] == 0xB0;
            // TST-flashrun_start_15_s: After a start never acknowledged nothing is sent for 14999 ms, and at 15000 ms the end message of its set. Verifies RUL-orbit_start_waits_15_s, RUL-interrupted_set_ended.
            CHECK(start && a.quiet(14999) && a.step(true, 1) && a.lastEnds('G'));
            Rig b(s); b.ack = [](int run, int m) { return run > 1 || m != 7; }; b.until([&] { return b.bins == 7; }); const bool record = b.sent.back().bin.size() == 81 && b.sent.back().bin[2] == 0xB1;
            // TST-flashrun_record_1_s: After a record never acknowledged nothing is sent for 999 ms, and at 1000 ms the end message of its set. Verifies RUL-orbit_record_waits_1_s, RUL-interrupted_set_ended.
            CHECK(record && b.quiet(999) && b.step(true, 1) && b.lastEnds('G'));
            Rig c(s); c.ack = [](int, int m) { return m != 130; }; c.until([&] { return c.bins == 130; }); const bool end = c.lastEnds('G') && c.quiet(2999) && c.fe.busy() && !c.step(true, 1);
            // TST-flashrun_end_3_s: After a whole set's end never acknowledged the run is still under way at 2999 ms, and at 3000 ms it is over, with no answer as its result. Verifies RUL-orbit_end_waits_3_s.
            CHECK(end && !c.fe.busy() && c.fe.result == FlashEpo::Result::NoAnswer);
            for (int i = 0; i < 5000; i++) c.step();
            // TST-flashrun_end_unanswered_stops: That run counts nothing as written and is not begun again in the 100 s after, its 5 questions and 130 messages being all it ever sent. Verifies RUL-unacknowledged_end_stops_run.
            CHECK(c.fe.written == 0 && c.bins == 130 && c.texts == 5 && c.runs == 1 && !c.fe.busy());
        }
        if (part()) { // switched off in the middle of a set; sent back again and again
            WordFlash n; EpoSlots s(n, base); CHECK(held(s));
            Rig a(s); a.until([&] { return a.bins == 50; }); FlashEpo::Out o, none; const bool once = a.fe.closing(o); uint8_t e[10]; const uint8_t gps[1] = {'G'};
            // TST-flashrun_closing_ends_set: Switched off in the middle of GPS's set, the run gives that set's end message, once. Verifies RUL-interrupted_set_ended.
            CHECK(once && o.n == 10 && epoMessage(EPO_END, gps, 1, e) == 10 && !memcmp(o.bin, e, 10) && !a.fe.closing(none) && !none.bin);
            a.fe.stop(); const bool stopped = !a.fe.busy() && a.fe.result == FlashEpo::Result::Stopped; for (int i = 0; i < 5000; i++) a.step();
            // TST-flashrun_stopped_for_good: The switch-off stops the run, which does not go back to waiting, and nothing is sent in the 100 s after. Verifies RUL-interrupted_run_waits_again.
            CHECK(stopped && a.bins == 50 && a.runs == 1 && !a.fe.busy() && a.fe.result == FlashEpo::Result::Stopped);
            const auto thrice = [&](bool armed) { Rig g(s); g.ack = [](int run, int m) { return run > 3 || m != 7; }; g.until([&] { return g.runs == 3 && g.bins && g.n == 1; }); if (armed) g.fe.arm(g.t); g.toEnd(); return std::make_pair(g.runs, g.fe.result); };
            // TST-flashrun_push_counts_anew: A run sent back twice stops at the third interruption, and with a push come during its third time it goes back once more and ends as written. Verifies RUL-orbit_run_twice_at_most.
            CHECK(thrice(false) == std::make_pair(3, FlashEpo::Result::NoAnswer) && thrice(true) == std::make_pair(4, FlashEpo::Result::Written));
        }
        if (part()) { // the check at the run's end
            WordFlash n; EpoSlots s(n, base); CHECK(held(s));
            Rig a(s); a.keepsGps = 2; a.toEnd();
            // TST-flashrun_not_kept: A receiver that reports 2 GPS sets at the end where 4 were sent makes the run end as not kept, told for GPS. Verifies RUL-orbit_run_counts_as_written.
            CHECK(!a.fe.busy() && a.fe.result == FlashEpo::Result::NotKept && !strcmp(a.fe.why, "G") && a.fe.sets[0] == 2);
            const auto cut = [&](Rig &g, bool lost) { // taken away at the check's first question; then, if so, GPS's sets gone
                g.until([&] { return g.texts == 6; }); const int sentThen = g.bins; g.step(false); const bool open = g.fe.busy() && g.fe.result != FlashEpo::Result::Written;
                if (lost) g.sets[0] = 0, g.first[0] = 0;
                g.until([&] { return g.texts == 11; }); const bool still = open && g.fe.busy() && g.fe.result != FlashEpo::Result::Written && g.bins == sentThen;
                g.toEnd(); return still && g.fe.result == FlashEpo::Result::Written ? g.bins - sentThen : -1; };
            Rig b(s), c(s); const int kept = cut(b, false), again = cut(c, true);
            // TST-flashrun_check_cut_short: A run whose check was cut short is not written until, begun again, it has asked of all four systems and found none due, and one that finds GPS gone first sends its 130 messages again. Verifies RUL-orbit_run_counts_as_written.
            CHECK(kept == 0 && b.texts == 11 && again == 130 && c.texts > 11);
        }
    }
    if (part()) { // the settings the receiver is given, word for word, at each of two starts
        Receiver rx; NmeaIn in; uint32_t t = 0; bool ready = true; std::vector<std::string> sent[2];
        const auto say = [&](const char *body) { char o[160]; Fix f; const size_t n = nmeaCommand(body, o, sizeof o); for (size_t i = 0; i < n; i++) in.feed(o[i], f); };
        for (auto &s : sent) {
            rx.started(t, in);
            for (const uint32_t end = t + 10000; t < end && !(rx.ready() && !s.empty()); t += 20) {
                if (t % 1000 == 0) say("$GNGGA,,,,,,0,00,,,M,,M,,");
                if (rx.poll(t, in) != Receiver::Act::Send) continue;
                s.push_back(rx.command); const int id = atoi(rx.command + 5); char b[40]; snprintf(b, sizeof b, "$PAIR001,%03d,0", id); say(b);
                if (id == 867) say("$PAIR867,0"); // its flow control is off
            }
            ready &= rx.ready() && rx.refused() == 0; t += 5000;
        }
        CHECK(ready);
        const auto once = [&](const char *command, int id) { // in each start: this command once, and no other with its number
            bool ok = true; for (const auto &s : sent) { int same = 0, any = 0; for (const auto &c : s) same += c == command, any += atoi(c.c_str() + 5) == id; ok &= same == 1 && any == 1; } return ok; };
        // TST-receiver_told_one_fix_a_second: At each of two starts the receiver is told once, before it counts as set up, to give a fix every 1000 ms (that it obeys only the X1 shows). Verifies RUL-fix_every_second.
        CHECK(once("$PAIR050,1000", 50));
        // TST-receiver_told_four_systems: At each start the receiver is told once to use GPS, GLONASS, Galileo and BeiDou and no other system (the satellites really used only the X1 shows). Verifies RUL-four_satellite_systems.
        CHECK(once("$PAIR066,1,1,1,1,0,0", 66));
        // TST-receiver_told_no_low_speed_hold: At each start the receiver is told once not to hold the position at low speed. Verifies RUL-low_speed_hold_off.
        CHECK(once("$PAIR070,0", 70));
        // TST-receiver_told_epoc_on: At each of two starts EPOC is switched on, once. Verifies RUL-epoc_on_at_start.
        CHECK(once("$PAIR496,1", 496));
        // TST-receiver_told_epoc_systems: At each of two starts EPOC is set to GPS and Galileo, once. Verifies RUL-epoc_gps_galileo.
        CHECK(once("$PAIR498,3", 498));
    }
    if (part()) { // the barometer's settings: constants alone, their writing to the chip is main.cpp's
        // TST-barometer_rate_setting: The rate bits of the pressure's and the temperature's settings are 0, one reading a second, and the mode is the continuous one for both. Verifies RUL-barometer_once_a_second.
        CHECK((BARO_PRS_CFG >> 4 & 7) == 0 && (BARO_TMP_CFG >> 4 & 7) == 0 && BARO_MEAS_CONTINUOUS == 7);
        // TST-barometer_oversampling_setting: The pressure's setting is 16 times oversampled, 2 to the 4th, with the result shift that goes with more than 8 times and the scale that belongs to 16 times. Verifies RUL-barometer_standard_setting.
        CHECK((BARO_PRS_CFG & 15) == 4 && (BARO_CFG_REG & 4) && BARO_KP == 253952);
    }
    if (part()) { // the sentences of a fix, text by text
        const auto linesOf = [](const Fix *f, uint8_t carries) { // each without its CRLF; a rest that does not end in one comes last
            char b[MAX_BLOCK]; const std::string s(b, fixBlock(f, carries, 473, b)); std::vector<std::string> v; size_t at = 0;
            for (size_t e; (e = s.find("\r\n", at)) != std::string::npos; at = e + 2) v.push_back(s.substr(at, e - at));
            if (at < s.size()) v.push_back(s.substr(at));
            return v; };
        const auto is = [](const std::string &line, const std::string &body) { return line.size() == body.size() + 3 && line.compare(0, body.size(), body) == 0 && line[body.size()] == '*'; }; // the body, then its checksum
        const auto begins = [](const std::string &s, const char *with) { return s.compare(0, strlen(with), with) == 0; };
        Fix f; f.day = 9847, f.sod = 36001, f.lat = 1000, f.lon = 2000, f.alt = 500, f.speed = 20, f.course = 900, f.hdop = 62, f.sats = 24, f.quality = 1, f.err = 13, f.pres = 405300;
        const std::vector<std::string> plain = linesOf(&f, 0), all = linesOf(&f, CARRIES_ERR | CARRIES_X1);
        // TST-nmea_rmc_then_gga: A fix with nothing more to carry is two sentences, a GNRMC and then a GNGGA. Verifies RUL-nmea_rmc_gga.
        CHECK(plain.size() == 2 && begins(plain[0], "$GNRMC,") && begins(plain[1], "$GNGGA,"));
        // TST-nmea_fix_four_sentences: A fix with all it can carry is an RMC, a GGA, a GST and the logger's own line of two fields, the time and the pressure, so that no temperature and no voltage is among them. Verifies RUL-temperature_voltage_not_in_track.
        CHECK(all.size() == 4 && all[0] == plain[0] && all[1] == plain[1] && begins(all[2], "$GNGST,") && begins(all[3], "$PX1BA,") && std::count(all[3].begin(), all[3].end(), ',') == 2);
        if (all.size() == 4) {
            // TST-nmea_gst_major_axis_alone: The GST of an error estimate of 1.3 m has its time and the semi-major axis, and its other fields empty. Verifies RUL-nmea_gst.
            CHECK(is(all[2], "$GNGST,100001.000,,001.3,,,,,"));
            // TST-nmea_times_to_the_millisecond: The first field of each of a fix's four sentences is its time with 3 decimals. Verifies RUL-nmea_times_3_decimals.
            CHECK(begins(all[0], "$GNRMC,100001.000,") && begins(all[1], "$GNGGA,100001.000,") && begins(all[2], "$GNGST,100001.000,") && begins(all[3], "$PX1BA,100001.000,"));
        }
        Fix none = f; none.sod = 43200, none.err = ERR_UNKNOWN, none.pres = 0; const std::vector<std::string> without = linesOf(&none, 3); none.pres = 405300; const std::vector<std::string> with = linesOf(&none, 3);
        CHECK(without.size() == 4 && with.size() == 4);
        if (without.size() == 4 && with.size() == 4) {
            // TST-nmea_gst_without_estimate: A second with no error estimate has 999.9 as its GST's semi-major axis. Verifies RUL-nmea_gst_none.
            CHECK(is(without[2], "$GNGST,120000.000,,999.9,,,,,"));
            // TST-nmea_pressure_line_always: The pressure's line is there with a reading, 1013.2500 hPa, and without one, then 9999.9999 (that the reading is of that second is main.cpp's). Verifies RUL-pressure_of_that_second, RUL-nmea_pressure_none.
            CHECK(is(with[3], "$PX1BA,120000.000,1013.2500") && is(without[3], "$PX1BA,120000.000,9999.9999"));
        }
        none.pres = 0; char b[MAX_BLOCK]; const std::string s(b, fixBlock(&none, 3, 473, b)); const std::vector<Fix> back = parse(s);
        // TST-nmea_no_pressure_read_back: The line with 9999.9999 read back gives the fix without a pressure. Verifies RUL-nmea_pressure_none.
        CHECK(back.size() == 1 && back[0].sod == 43200 && back[0].pres == 0);
    }
    if (part()) { // the files on the drive as text, a sector's stretch that cannot be read among them
        fresh(); Walk w(9847, 36000, 270000, 540000); for (int i = 0; i < 3000; i++) tl->append(w.step(), 3, 473);
        CHECK(tl->flush() && ram->erases > 1 && dr->snapshot()); const auto n = nmea(), g = gpx(); CHECK(n.size() == 1 && g.size() == 1);
        if (n.size() == 1 && g.size() == 1) {
            const std::string &d = n[0].data, &x = g[0].data;
            // TST-nmea_header_line_whole: The NMEA file begins with the logger's header line, the firmware's version, here test, at its end. Verifies RUL-nmea_header_line.
            CHECK(d.find("$PX1LG,3,MeshTracker X1 logger,test*") == 0);
            bool crlf = d.size() > 2 && d.compare(d.size() - 2, 2, "\r\n") == 0; size_t ends = 0; for (size_t i = 0; i < d.size(); i++) if (d[i] == '\n' || d[i] == '\r') crlf &= d[i] == '\n' ? i && d[i - 1] == '\r' : i + 1 < d.size() && d[i + 1] == '\n', ends += d[i] == '\n';
            // TST-nmea_lines_end_in_crlf: Every line of an NMEA file, its header's and the four of each of 3000 fixes, ends in CR and LF, and neither stands alone. Verifies RUL-nmea_crlf.
            CHECK(crlf && ends == 1 + 4 * 3000);
            size_t points = 0; for (size_t at = 0; (at = x.find("<trkpt ", at)) != std::string::npos; at++) points++;
            // TST-gpx_is_plain_1_1: The GPX file is of version 1.1 with its namespace alone, has no extensions, and has the same 3000 fixes as the NMEA file of the same name. Verifies RUL-gpx_plain.
            CHECK(x.find("<gpx version=\"1.1\" ") != std::string::npos && x.find(" xmlns=\"http://www.topografix.com/GPX/1/1\">") != std::string::npos && x.find("xmlns") == x.rfind("xmlns") && x.find("extensions") == std::string::npos && points == 3000 && parse(d).size() == points && g[0].name == "X1_2026-12-17_100001.gpx" && n[0].name == "X1_2026-12-17_100001.nmea");
            ram->m[TRACK_FIRST_SECTOR * SECTOR + 40] ^= 1; boot(); CHECK(dr->snapshot()); const auto n2 = nmea(); CHECK(n2.size() == 1); // the first sector's first page damaged: none of its fixes can be read
            if (n2.size() == 1) {
                const std::string &v = n2[0].data; size_t rmc = 0, gga = 0, voids = 0, zeros = 0;
                for (size_t at = 0, e; (e = v.find('\n', at)) != std::string::npos; at = e + 1) { const std::string l = v.substr(at, e - at); if (l.find(",235959.999,") == std::string::npos) continue;
                    std::vector<std::string> q(1); for (char c : l) { if (c == ',') q.emplace_back(); else q.back() += c; }
                    if (q[0] == "$GNRMC") rmc++, voids += q[1] == "235959.999" && q[2] == "V"; else if (q[0] == "$GNGGA") gga++, zeros += q[1] == "235959.999" && q[6] == "0"; }
                const size_t read = parse(v).size();
                // TST-nmea_unreadable_stretch_is_void: The fixes of a damaged sector are each an RMC of status V and a GGA of quality 0, both at 235959.999, and a reader makes a fix of none of them. Verifies RUL-unreadable_stretch_void.
                CHECK(rmc > 0 && rmc == gga && voids == rmc && zeros == gga && read > 0 && read + rmc == 3000 && v.size() == d.size());
            }
        }
        Fix f; f.day = 9847, f.sod = 5, f.sats = 8, f.hdop = 90; char o[170]; memset(o, 0x55, sizeof o); gpxPoint(&f, nullptr, true, o);
        const std::string p(o, 160); const size_t end = p.find("</trkpt>") + 8; bool blank = end < 159; for (size_t i = end; i < 159; i++) blank &= p[i] == ' ';
        // TST-gpx_point_of_160_bytes: A short point takes 160 bytes, blanks from its text's end to the line end that is the 160th, and the byte after it is not touched. Verifies RUL-gpx_point_160_bytes.
        CHECK(blank && p[159] == '\n' && o[160] == 0x55);
    }
    if (part()) { // the receiver's $PAIR lines, kept for the serial port: each counted, without its checksum, 95 characters of it at most
        NmeaIn in; Fix f; const auto hear = [&](const std::string &body) { char o[160]; const size_t n = nmeaCommand(body.c_str(), o, sizeof o); for (size_t i = 0; i < n; i++) in.feed(o[i], f); return n > 0; };
        std::string longest = "$PAIR999,"; while (longest.size() < 110) longest += (char)('0' + longest.size() % 10);
        // TST-pair_line_without_checksum: Two lines of the receiver, an answer and one of another kind, are each kept as they are without the checksum, and one of 110 characters is cut to its first 95 (that each is shown, for 10 s, is main.cpp's). Verifies RUL-serial_pair_answers.
        CHECK(hear("$PAIR001,050,0") && in.pairs == 1 && !strcmp(in.pair, "$PAIR001,050,0") && hear("$PAIR051,1000") && in.pairs == 2 && !strcmp(in.pair, "$PAIR051,1000") && hear(longest) && in.pairs == 3 && in.pair == longest.substr(0, 95));
    }
    if (part()) { // the pages' coding, told by the room it takes
        using Fixes = std::vector<Fix>;
        Fix still; still.day = 9847, still.sod = 1000, still.lat = 123457, still.lon = -765433, still.alt = 5001, still.speed = 20, still.course = 901, still.hdop = 63, still.sats = 25, still.quality = 1, still.err = 13, still.pres = 380001;
        const auto series = [&](int n, const std::function<void(Fix &, int)> &change) { Fixes v; Fix f = still; for (int i = 0; i < n; i++) { if (i) f.sod++, change(f, i); v.push_back(f); } return v; };
        const auto same_ = [](Fix &, int) {};
        const auto taken = [](const Fixes &v, size_t len) { std::vector<uint8_t> b(len); PageWriter w; w.begin(b.data(), len); size_t n = 0; while (n < v.size() && w.add(v[n])) n++; return n; }; // how many a fresh page of `len` bytes takes
        const auto room = [&](const Fixes &v) { size_t lo = 4, hi = 8192; while (hi - lo > 1) { const size_t mid = (lo + hi) / 2; (taken(v, mid) == v.size() ? hi : lo) = mid; } return (int)hi; }; // the shortest page that takes them all
        const auto backAgain = [](const Fixes &v, size_t len) { std::vector<uint8_t> b(len); PageWriter w; w.begin(b.data(), len); for (const Fix &f : v) if (!w.add(f)) return false;
            w.seal(); PageReader r; if (!r.begin(b.data(), len) || r.count() != v.size()) return false;
            Fix g; for (const Fix &f : v) { if (!r.next(g)) return false; g.day = f.day; if (!same(f, g)) return false; }
            return !r.next(g) && !r.broken(); };
        {
            const Fixes v = series(255, same_); uint8_t page[256]; PageWriter w; w.begin(page, sizeof page); bool ok = true; for (int i = 0; i < 254; i++) ok &= w.add(v[(size_t)i]);
            const bool more = w.add(v[254]);
            // TST-page_holds_254_fixes: A page takes 254 fixes that hardly need room, refuses the 255th, and gives the 254 back. Verifies RUL-page_254_fixes.
            CHECK(ok && !more && w.count() == 254 && taken(v, 8192) == 254 && backAgain(Fixes(v.begin(), v.end() - 1), 256));
        }
        {
            const int one = room(series(1, same_)), two = room(series(2, same_)), hundred = room(series(100, same_));
            // TST-page_whole_fix_then_changes: The first fix of a fresh page takes the 22 bytes of a whole one beside the count and the CRC, the next second 3 at most, and a hundred of them fit where ten whole ones would. Verifies RUL-whole_fix_then_changes.
            CHECK(one >= 22 + 3 && two - one <= 3 && hundred <= 224 && backAgain(series(100, same_), 224));
        }
        {
            const std::function<void(Fix &, int)> toggles[] = { // each field alone, up by one step and down again
                [](Fix &f, int i) { f.lat += i % 2 ? 1 : -1; }, [](Fix &f, int i) { f.lon += i % 2 ? 1 : -1; }, [](Fix &f, int i) { f.alt += i % 2 ? 1 : -1; },
                [](Fix &f, int i) { f.speed = (uint16_t)(20 + i % 2); }, [](Fix &f, int i) { f.course = (uint16_t)(901 + i % 2); }, [](Fix &f, int i) { f.hdop = (uint16_t)(63 + i % 2); },
                [](Fix &f, int i) { f.sats = (uint8_t)(25 + i % 2); }, [](Fix &f, int i) { f.err = (uint16_t)(13 + i % 2); }, [](Fix &f, int i) { f.pres = (uint32_t)(380001 + i % 2); }};
            // 200 seconds: at even odds ten bits of changed or not, a sign and a size class each, 300 bytes; learnt, little more than the sign's
            bool learnt = true; for (const auto &t : toggles) { const Fixes v = series(200, t); learnt &= room(v) < 130 && backAgain(v, 256); }
            // TST-fields_coded_with_learnt_odds: Two hundred seconds in which one field goes up and down by a step take less than half the room of even odds, for each of the nine fields, and 254 with no change fit into 224 bytes. Verifies RUL-field_coded_by_change.
            CHECK(learnt && taken(series(254, same_), 224) == 254);
            const auto north = [&](const std::function<int(int)> &by) { return room(series(200, [&](Fix &f, int i) { f.lat += by(i); })); }; // standing, so that nothing is predicted
            const int one = north([](int) { return 1; }), four = north([](int) { return 4; }), signs = north([](int i) { return i % 2 ? 4 : -4; }), sizes = north([](int i) { return 1 + i % 2; }), tops = north([](int i) { return 4 + i % 4; });
            const int low = north([](int) { return 1024; }), high = north([](int) { return 1279; }); // binary 100 0000 0000 and 100 1111 1111: alike in their size and top bits, eight bits below
            // TST-change_sign_size_top_bits: Against a change that is always the same, one whose sign or size turns costs about a bit more each time and one whose top two bits go round about two, while the eight bits below those take eight whatever they are. Verifies RUL-field_coded_by_change.
            CHECK(signs - four >= 20 && sizes - one >= 20 && tops - four >= 40 && low - four >= 199 && low - four <= 235 && abs(high - low) <= 1);
        }
        {
            const auto going = [&](uint16_t speed) { Fixes v = series(254, [](Fix &f, int) { f.lat += 540, f.lon += 840; }); for (Fix &f : v) f.speed = speed; return v; };
            // TST-position_predicted_from_last_two: At 10 knots 254 seconds of an even course fit into one page, their place as good as told by the last two, while the same steps at 0.2 knot, taken as standing, fill it before 200. Verifies RUL-position_predicted_moving.
            CHECK(taken(going(1000), 256) == 254 && backAgain(going(1000), 256) && taken(going(20), 256) < 200);
        }
        {
            const auto cost = [&](const std::function<void(Fix &)> &before, const std::function<void(Fix &)> &then) { // of the 21st second, after 20 alike
                Fixes v = series(21, same_); for (Fix &f : v) before(f); const int was = room(Fixes(v.begin(), v.end() - 1)); then(v.back()); return backAgain(v, 256) ? room(v) - was : -1; };
            const std::function<void(Fix &)> nothing = [](Fix &) {}, noErr =[](Fix &f) { f.err = ERR_UNKNOWN; }, noPres = [](Fix &f) { f.pres = 0; }, err = [](Fix &f) { f.err = 13; }, pres = [](Fix &f) { f.pres = 380001; }, quality = [](Fix &f) { f.quality = 2; };
            const int steady = cost(nothing, nothing);
            // TST-change_not_carried_is_whole: After twenty steady seconds one with another quality, or whose error estimate or pressure goes or comes back, takes the room of a whole fix, a steady one 2 bytes at most (a change too large no valid position reaches). Verifies RUL-change_too_large_whole_fix.
            CHECK(steady >= 0 && steady <= 2 && cost(nothing, quality) >= 21 && cost(nothing, noErr) >= 21 && cost(noErr, err) >= 21 && cost(nothing, noPres) >= 21 && cost(noPres, pres) >= 21);
        }
        {
            uint8_t page[64]; PageWriter w; w.begin(page, sizeof page); CHECK(w.add(still)); int ones = 0; bool ok = true;
            for (int k = 0; k < 65536; k++) { page[60] = (uint8_t)k, page[61] = (uint8_t)(k >> 8); // every value of the two bytes before the CRC, so every CRC-16 there is
                PageWriter::sealPage(page, sizeof page); ok &= PageReader::whole(page, sizeof page) && !(page[62] == 0xFF && page[63] == 0xFF);
                if (crc16(page, 62) == 0xFFFF) { ones++; ok &= page[62] == 0xFF && page[63] == 0x7F; }
                page[62] = page[63] = 0xFF; ok &= !PageReader::whole(page, sizeof page); }
            // TST-page_crc_never_ones: Over 65536 pages that give every CRC-16 once, none is sealed with FF FF, the one whose CRC-16 is FFFF gets FF 7F, and none passes with its last two bytes unwritten. Verifies RUL-cut_page_never_passes.
            CHECK(ok && ones == 1);
        }
    }
    if (part()) { // the light with its colours left out: every state still told from every other, and each shape with one subject
        struct State { Show s; uint8_t step; }; struct Seen { int blinks; uint32_t lit, dark; bool swells; }; // in a minute: how many, the longest lit and dark, in ms
        const State all[] = {{Show::Dark, 1}, {Show::Searching, 1}, {Show::Logging, 1}, {Show::Best, 1}, {Show::BatteryLow, 1}, {Show::WriteError, 1}, {Show::Full, 1}, {Show::Nag, 1},
                             {Show::Charging, 1}, {Show::Charging, 2}, {Show::Charging, 3}, {Show::Charging, 4}, {Show::Charging, 5}};
        const auto watch = [](const State &x, bool plugged) { Seen o = {0, 0, 0, false}; uint32_t on = 0, off = 0;
            for (uint32_t t = 0; t < 60000; t++) { const Light l = lightAt(x.s, plugged, x.step, t); const uint8_t v = std::max({l.r, l.g, l.b});
                if (v) o.blinks += !on, on++, off = 0; else off++, on = 0;
                o.lit = std::max(o.lit, on), o.dark = std::max(o.dark, off), o.swells |= v && v < 255; }
            return o; };
        for (bool plugged : {false, true}) {
            bool apart = true, own = true, notSteady = true;
            for (const State &x : all) {
                const Seen a = watch(x, plugged);
                for (const State &y : all) { if (x.s == y.s) continue;
                    const Seen b = watch(y, plugged); apart &= a.blinks != b.blinks || a.swells != b.swells || std::max(a.lit, b.lit) >= 2 * std::min(a.lit, b.lit); }
                own &= a.swells == (x.s == Show::Charging || x.s == Show::BatteryLow); // slow pulses: the charge
                own &= (!a.swells && a.lit <= 100 && a.dark > 1000 && a.blinks > 0) == (x.s == Show::Logging || x.s == Show::Best); // short blinks, counted: the precision
                own &= (!a.swells && a.lit >= 500 && a.blinks > 1) == (x.s == Show::Searching); // one long flash
                own &= (a.blinks > 1 && a.dark <= 1000) == (x.s == Show::WriteError || x.s == Show::Nag); // without pause: the user wanted now
                own &= (a.blinks == 0) == (x.s == Show::Dark);
                if (x.s != Show::Dark && x.s != Show::Full) notSteady &= a.blinks > 1 && a.dark > 0;
                if (x.s == Show::Full) notSteady &= a.blinks == 1 && a.lit == 60000;
            }
            // TST-shape_tells_states_apart: With the colours left out any two of the light's states differ in how often they are lit in a minute, in swelling instead of blinking, or by twice the length of a flash, on battery and plugged in. Verifies RUL-no_state_rests_on_colour.
            CHECK(apart);
            // TST-shape_has_one_subject: Only the charge and battery low swell, only the two kinds of logging are short blinks with a pause, only searching is a long flash, only the write error and the nag go on without a pause, and only off is dark. Verifies RUL-each_shape_one_subject.
            CHECK(own);
            // TST-shape_steady_is_full_only: Full is lit through a whole minute and every other state that has a light goes dark between its flashes, on battery and plugged in. Verifies RUL-light_off_full.
            CHECK(notSteady);
            const Seen w = watch({Show::WriteError, 1}, plugged); CHECK(w.blinks == 300 && w.lit == 100 && w.dark == 100);
        }
    }
    if (part()) { // the write error's light, and its place among the states
        bool red = true;
        for (bool plugged : {false, true}) for (uint32_t t = 0; t < 30000; t++) { const Light l = lightAt(Show::WriteError, plugged, 1, t); red &= l.r == (t % 200 < 100 ? 255 : 0) && !l.g && !l.b; }
        // TST-write_error_red_no_pause: The write error is red alone, 100 ms lit and 100 ms dark throughout, the same on battery and plugged in (the beep each second is made in the main program, on the device). Verifies RUL-light_write_error.
        CHECK(red);
        bool first = true, over = true, lowAlone = true;
        for (int bits = 0; bits < 256; bits++) {
            const auto bit = [&](int i) { return (bits >> i & 1) != 0; };
            Situation s = {bit(0), bit(1), bit(2), bit(3), bit(4), bit(5), bit(6), bit(7)};
            if (!s.logging && s.writeError) continue; // the tracks are written while logging only
            const struct { bool applies; Show show; } order[] = {{s.logging && s.writeError, Show::WriteError}, {s.logging && !s.fix, Show::Searching}, {s.logging && s.best, Show::Best}, {s.logging, Show::Logging},
                                                                 {s.plugged && s.nag, Show::Nag}, {s.plugged && s.full, Show::Full}, {s.plugged, Show::Charging}, {true, Show::Dark}};
            size_t k = 0; while (!order[k].applies) k++;
            first &= showOf(s) == order[k].show && lowTurns(s) == (s.logging && s.batteryLow && !s.writeError);
            if (s.writeError) over &= showOf(s) == Show::WriteError && !lowTurns(s);
            else { Situation other = s; other.batteryLow = !s.batteryLow; lowAlone &= showOf(other) == showOf(s) && showOf(s) != Show::WriteError; }
        }
        // TST-write_error_first_state_wins: Of every combination of the states' conditions the light shows the first in the rule's order, battery low taking its turns whenever it applies and the log can be written. Verifies RUL-first_state_that_applies.
        CHECK(first);
        // TST-write_error_over_everything: While logging, the write error is the state shown whatever else holds, with no turns for battery low, and battery low alone never takes the state's place (a push window and a short press are in the main program). Verifies RUL-write_error_replaces_all.
        CHECK(over && lowAlone);
    }
    if (part()) { // the light of a push coming in, and of one with errors
        bool turns = true, blinks = true; int blue = 0, green = 0, reds = 0; Light was = {0, 0, 0}, wasE = {0, 0, 0};
        for (uint32_t t = 0; t < 3000; t++) {
            const Light l = pushLightAt(PushShow::Receiving, t), e = pushLightAt(PushShow::Error, t); const bool b = t / 125 % 2;
            turns &= l.r == 0 && l.g == (b ? 0 : 255) && l.b == (b ? 255 : 0); blue += l.b && !was.b, green += l.g && !was.g, was = l;
            blinks &= e.r == (t % 250 < 125 ? 255 : 0) && !e.g && !e.b; reds += e.r && !wasE.r, wasE = e;
        }
        // TST-push_blue_green_in_turn: While a push comes in the light is blue and green in turn, never dark and never both, each four times a second. Verifies RUL-push_light_coming_in.
        CHECK(turns && blue == 12 && green == 12);
        // TST-push_error_red_at_push_pace: A push with errors blinks red alone, 12 times in 3 s, as often as each colour of a push coming in (that it lasts 3 s and the state's light comes after it is in the push's own code, on the device). Verifies RUL-push_with_errors_red.
        CHECK(blinks && reds == 12 && reds == blue);
    }
    if (part()) { // without GST the light is never blue
        const auto best = [](const char *gst) { NmeaIn in; BestVote vote; Fix f; int fixes = 0; bool unknown = true; char x[128], b[160];
            const auto say = [&](const char *body) { const size_t n = nmeaCommand(body, b, sizeof b); for (size_t i = 0; i < n; i++) if (in.feed(b[i], f)) fixes++, unknown &= f.err == ERR_UNKNOWN, vote.fix(f.err, 25); };
            for (int s = 0; s < 11; s++) {
                snprintf(x, sizeof x, "$GNGGA,1000%02d.000,4512.3,N,09023.4,E,1,30,0.7,10.0,M,47.3,M,,", s); say(x);
                if (*gst) { snprintf(x, sizeof x, "$GNGST,1000%02d.000,9.9,%s,0.1,0.0,0.1,0.1,0.1", s, gst); say(x); }
                snprintf(x, sizeof x, "$GNRMC,1000%02d.000,A,4512.3,N,09023.4,E,0.0,0.0,171226,,,A", s); say(x);
            }
            vote.decide(); CHECK(fixes == 10 && unknown == (*gst < '0')); return showOf({true, false, false, false, false, true, vote.best(), false}); };
        // TST-gst_missing_stays_green: Ten good fixes with no GST beside them have no error estimate and leave the light at plain logging, as does a GST with its estimate empty, while the same ten with an estimate of 1 m make it best accuracy. Verifies CON-no_gst_never_blue.
        CHECK(best("") == Show::Logging && best(",") == Show::Logging && best("1.0") == Show::Best);
    }
    if (part()) { // only a fix of the last one's second, or up to 4 s before it, is left out
        fresh(); Fix f; f.day = 9847, f.lat = 5, f.lon = 5, f.quality = 1; const auto at = [&](uint32_t sod) { f.sod = sod; return tl->append(f, 3, 1); };
        CHECK(at(1000) && at(1000) && at(999) && at(998) && at(997) && at(996) && dr->snapshot()); auto v = nmea(); CHECK(v.size() == 1 && parse(v[0].data).size() == 1);
        CHECK(at(995) && at(996) && dr->snapshot()); v = nmea();
        // TST-drops_only_four_seconds_back: After a fix at second 1000 those at 1000 and at 999 down to 996 are left out, while one at 995 is kept, in a new file, and so is the one after it. Verifies RUL-logger_drops_nothing.
        CHECK(v.size() == 2 && parse(v[0].data).size() == 1 && parse(v[1].data).size() == 2 && parse(v[1].data)[0].sod == 995 && parse(v[1].data)[1].sod == 996);
    }
    if (part()) { // the drive's name, and nothing of the drive in the flash
        fresh(); Walk w(9847, 36000, 5, 5); for (int i = 0; i < 1500; i++) tl->append(w.step(), 3, 473);
        CHECK(tl->close()); Reading r; r.mv = 3900, r.logger = true; for (uint32_t i = 0; i < 20; i++) bl->keep(i, r, 0);
        const std::vector<uint8_t> before = ram->m; const int erases = ram->erases;
        dr->setPin(42), dr->setAddress(0x04A5B6C7u, 0xFFFF1203u); CHECK(dr->snapshot()); uint8_t s[512]; const std::string root = chain(2, 0);
        for (uint32_t lba : {0u, 6u}) { dr->read(lba, s); CHECK(!memcmp(s + 71, "X1 LOGGER  ", 11)); } // the boot sector and its copy
        // TST-drive_named_x1_logger: The first entry of the root is the volume's label, X1 LOGGER, and the boot sector and its copy have the same name. Verifies RUL-drive_volume_name.
        CHECK(root.compare(0, 11, "X1 LOGGER  ") == 0 && root[11] == 0x08);
        size_t fixes = 0; for (auto &f : nmea()) fixes += parse(f.data).size();
        size_t bytes = 0; for (auto &f : gpx()) bytes += f.data.size();
        for (auto &f : files()) if (f.name == "X1_battery.csv") bytes += f.data.size();
        // TST-drive_leaves_flash_alone: With the track closed, showing the drive and reading every file of it changes no byte of the flash and erases nothing. Verifies RUL-drive_made_up_as_read.
        CHECK(fixes == 1500 && bytes > 1500 * GPX_POINT && ram->m == before && ram->erases == erases);
    }
    if (part()) { // the two folders' dates
        fresh(); const uint32_t none = 0x00210000; const auto folders = [](uint32_t date) { const std::string d = chain(2, 0), n = d.substr(128, 32), g = d.substr(160, 32); // after the label and the battery log's three entries
            return n.compare(0, 11, "NMEA       ") == 0 && g.compare(0, 11, "GPX        ") == 0 && n[11] & 0x10 && g[11] & 0x10 && dated(n, date, date) && dated(g, date, date); };
        CHECK(dr->snapshot() && folders(none));
        Walk w(9847, 36000, 5, 5); for (int i = 0; i < 50; i++) tl->append(w.step(), 3, 1);
        CHECK(tl->close() && dr->snapshot() && folders(fatTime(12, 17, 10, 0, 50)));
        w.f.day = 9849, w.f.sod = 7200; for (int i = 0; i < 130; i++) tl->append(w.step(), 3, 1);
        // TST-folders_dated_newest_track: With two tracks of different days both folders are dated, as made and as written, at the last fix of the newer one, and with no track they are of 1980-01-01. Verifies RUL-folder_date_newest_track.
        CHECK(dr->snapshot() && nmea().size() == 2 && folders(fatTime(12, 19, 2, 2, 10)));
    }
    if (part()) { // the PIN's file is a name alone
        fresh(); const std::vector<uint8_t> before = ram->m; bool seen = true;
        for (uint32_t pin : {42u, 999999u}) { dr->setPin(pin); CHECK(dr->snapshot()); char name[24]; snprintf(name, sizeof name, "X1_PIN_%06u.txt", (unsigned)pin); bool here = false; for (auto &f : files()) here |= f.name == name && f.data.empty(); seen &= here; }
        // TST-pin_file_writes_nothing: The PIN's file shown, and shown again with another PIN, changes no byte of an empty flash and erases no sector. Verifies CON-pin_file_no_flash.
        CHECK(seen && ram->m == before && ram->erases == 0);
    }
    if (part()) { // a track sector byte by byte: its header, then its 16 pages
        fresh(); Walk w(9847, 35999, 5, 5); uint32_t n = 0; const auto log = [&] { n++; return tl->append(w.step(), 3, 473); };
        const auto header = [](uint32_t sector, uint32_t seq, uint32_t file, uint32_t first, uint32_t sod) { // as the rule has it: day 9847, 47.3 m, both kinds of lines
            uint8_t h[32] = {0x58, 0x31, 0x54, 0x4B}; const uint32_t v[4] = {seq, file, first, sod}; for (int i = 0; i < 16; i++) h[4 + i] = (uint8_t)(v[i / 4] >> i % 4 * 8);
            h[20] = 0x77, h[21] = 0x26, h[22] = 0xD9, h[23] = 0x01, h[24] = 3, h[25] = 5; memset(h + 26, 0xFF, 4); const uint16_t c = crc16(h, 30); h[30] = (uint8_t)c, h[31] = (uint8_t)(c >> 8);
            return !memcmp(&ram->m[(16 + sector) * 4096], h, 32); };
        CHECK(log() && header(0, 1, 1, 0, 36000)); while (ram->erases < 2) CHECK(log());
        const uint32_t second = n - 1; const uint8_t *s = &ram->m[16 * 4096]; // the fix that opened the second sector is its first
        bool whole = PageReader::whole(s + 32, 224); uint32_t held = s[32]; for (uint32_t at = 256; at < 4096; at += 256) whole &= PageReader::whole(s + at, 256), held += s[at];
        // TST-sector_pages_224_then_256: A sector filled to its end has a whole page of 224 bytes after its header and 15 whole ones of 256, and together they hold every fix logged before the next sector. Verifies RUL-track_sector_pages.
        CHECK(whole && held == second);
        const bool next = header(1, 2, 1, second, 36000); CHECK(tl->close()); const uint32_t sod = w.f.sod + 11; w.f.sod += 10; CHECK(log());
        // TST-sector_header_bytes: The headers of a file's first sector, of its second and of the next file's first are right byte for byte, with the mark, the version, the number in the ring, the file, the index of the first fix, the day, the file's first second, the geoid separation, what the fixes carry, four bytes left blank and the CRC-16. Verifies RUL-track_sector_header.
        CHECK(next && header(2, 3, 2, 0, sod));
    }
    if (part()) { // the geoid separation, one for each sector: its first fix's
        fresh(); Walk w(9847, 0, 5, 5); const auto geoid = [](uint32_t i) { return (int)(473 + i % 200); }; uint32_t n = 0; // another with every fix
        while (ram->erases < 4) { CHECK(tl->append(w.step(), 3, (int16_t)geoid(n))); n++; }
        CHECK(tl->flush()); static SectorReader rd; std::vector<int> want; bool firsts = true; uint32_t starts[4];
        for (uint32_t s = 0; s < 4; s++) { CHECK(rd.load(*ram, s)); starts[s] = rd.first(); firsts &= rd.geoid() == geoid(starts[s]); }
        // TST-geoid_first_fix_of_sector: With another geoid separation given with every fix, each of four sectors has the one its own first fix came with. Verifies RUL-geoid_of_first_fix.
        CHECK(firsts && geoid(starts[1]) != 473 && geoid(starts[2]) != geoid(starts[1]));
        for (uint32_t i = 0, s = 0; i < n; i++) { while (s < 3 && i >= starts[s + 1]) s++; want.push_back(geoid(starts[s])); }
        CHECK(dr->snapshot()); auto v = nmea(); CHECK(v.size() == 1); std::vector<std::string> shown, right;
        for (size_t p = 0; (p = v[0].data.find("$GNGGA,", p)) != std::string::npos; p++) { size_t q = p; for (int comma = 0; comma < 11; comma++) q = v[0].data.find(',', q) + 1; shown.push_back(v[0].data.substr(q, v[0].data.find(',', q) - q)); }
        for (int g : want) { char t[16]; snprintf(t, sizeof t, "%04d.%d", g / 10, g % 10); right.push_back(t); }
        // TST-geoid_same_through_sector: On the drive the GGA of every fix has its sector's geoid separation, the one of the sector's first fix, whatever the fix itself came with. Verifies RUL-geoid_repeated_on_drive.
        CHECK(shown.size() == n && shown == right);
    }
    if (part()) { // a page goes to the flash whole, once
        struct Counting : Ram { struct Write { uint32_t at; size_t n; }; std::vector<Write> w; bool program(uint32_t a, const void *i, size_t n) override { w.push_back({a, n}); return Ram::program(a, i, n); } };
        const uint32_t base = 16 * 4096; Walk w(9847, 0, 5, 5);
        { Counting fl; TrackLog log(fl); log.mount(); CHECK(log.append(w.step(), 3, 1) && fl.w.size() == 1 && fl.w[0].at == base && fl.w[0].n == 32); // the header alone
          for (int i = 0; i < 10; i++) CHECK(log.append(w.step(), 3, 1));
          CHECK(fl.w.size() == 1 && fl.m[base + 32] == 0xFF); CHECK(log.flush() && fl.w.size() == 2 && fl.w[1].at == base + 32 && fl.w[1].n == 224 && fl.m[base + 32] == 11); }
        Counting fl; TrackLog log(fl); log.mount(); while (fl.erases < 3) CHECK(log.append(w.step(), 3, 1));
        bool whole = fl.w.size() == 2 * 17 + 1; for (size_t i = 0; whole && i < fl.w.size(); i++) { const uint32_t k = i % 17, at = base + (uint32_t)(i / 17) * 4096; whole = fl.w[i].at == (k == 0 ? at : k == 1 ? at + 32 : at + (k - 1) * 256) && fl.w[i].n == (k == 0 ? 32u : k == 1 ? 224u : 256u); }
        // TST-page_written_once_whole: Through two sectors the flash is written only with each header and then each page in one piece, 224 bytes and 15 times 256, and eleven fixes of a page not full write nothing until it is flushed, whole. Verifies RUL-page_built_in_ram.
        CHECK(whole);
    }
    if (part()) { // a file whose first sector is damaged is no file, whatever is left of it
        fresh(); Walk w(9847, 0, 5, 5); for (int k = 0; k < 3; k++) { for (int i = 0; i < 2500; i++) CHECK(tl->append(w.step(), 3, 1)); CHECK(tl->close()); w.f.sod += 10; }
        static TrackFile was[MAX_FILES], is[MAX_FILES]; static SectorReader rd; CHECK(tl->list(was, MAX_FILES) == 3 && was[0].sectors > 2 && was[1].sectors > 2 && was[2].sectors > 2);
        ram->m[(16u + was[1].sector) * 4096 + 9] ^= 1; boot(); bool rest = true; for (uint32_t s = 1; s < was[1].sectors; s++) rest &= rd.load(*ram, was[1].sector + s) && rd.file() == was[1].id;
        const size_t n = tl->list(is, MAX_FILES); CHECK(rest && !rd.load(*ram, was[1].sector));
        // TST-first_sector_gone_file_gone: Of three files of several sectors the one whose first sector has a damaged header is not listed nor on the drive, though its other sectors are whole, and the two others are there with all their fixes. Verifies RUL-file_needs_first_sector.
        CHECK(n == 2 && is[0].id == was[0].id && is[1].id == was[2].id && is[0].fixes == 2500 && is[1].fixes == 2500 && dr->snapshot() && nmea().size() == 2 && gpx().size() == 2);
    }
    if (part()) { // the ring full of files of several sectors: the oldest goes at once, with its first sector
        fresh(); Walk w(9000, 1000, 5, 5); const auto log = [&] { w.f.sod++; return tl->append(w.step(), 3, 1); }; bool ok = true; // every other second: whole fixes, a sector full sooner
        for (int i = 1; ram->erases < (int)TRACK_SECTORS; i++) { ok &= log(); if (i % 700 == 0 && ram->erases < (int)TRACK_SECTORS) ok &= tl->close(), w.f.day++, w.f.sod = 1000; }
        static TrackFile was[MAX_FILES], is[MAX_FILES]; static SectorReader rd; CHECK(ok && tl->flush()); const size_t n = tl->list(was, MAX_FILES);
        CHECK(n > 300 && n < MAX_FILES && was[0].id == 1 && was[0].sector == 0 && was[0].sectors > 2 && was[1].sectors > 2);
        const auto lost = [&](size_t gone) { const size_t k = tl->list(is, MAX_FILES); bool same = k == n - gone; for (size_t i = 0; same && i < k; i++) same = is[i].id == was[i + gone].id && is[i].seq == was[i + gone].seq && (i + 1 == k || is[i].fixes == was[i + gone].fixes); return same; };
        const auto take = [&](int sectors) { while (ram->erases < (int)TRACK_SECTORS + sectors) ok &= log(); };
        CHECK(lost(0)); take(1); // one sector more
        bool rest = rd.load(*ram, was[0].sector) && rd.file() == was[n - 1].id; for (uint32_t s = 1; s < was[0].sectors; s++) rest &= rd.load(*ram, was[0].sector + s) && rd.file() == was[0].id;
        const bool atOnce = lost(1); powerLost(); boot(); const bool afterReset = lost(1);
        // TST-ring_oldest_goes_at_once: With the ring full, the one sector taken next is the first of the oldest file, which is then gone whole from the list though its other sectors are still in the flash, before and after a reset, and no other file is. Verifies RUL-ring_takes_first_sector_first.
        CHECK(ok && rest && atOnce && afterReset);
    }
    if (part()) { // an acknowledgement broken on the way: taken out up to where it broke, what follows is the NMEA's
        uint8_t m[20]; const uint8_t pay[4] = {0xB1, 0x04, 0, 0}; const size_t n = epoMessage(EPO_ACK, pay, 4, m);
        auto given = [&](size_t at) { BinIn b; uint8_t x[20]; memcpy(x, m, n); if (at < n) x[at] ^= 0x55; size_t g = 0; for (size_t i = 0; i < n; i++) g += fd(b, x[i]); return g; };
        // TST-broken_acknowledgement_taken_out: A whole acknowledgement gives the NMEA nothing, one with a wrong checksum gives it only the two bytes after the checksum, one with a wrong end only the last byte. Verifies RUL-only_acknowledgements_taken_out.
        CHECK(given(n) == 0 && given(n - 3) == 2 && given(n - 2) == 1);
    }
    printf("part %d: %d checks, %d failed\n", mine_, checks, fails);
    return fails ? 1 : 0;
}
