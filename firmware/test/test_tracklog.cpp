// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the tracks in the flash.
#include "test_common.h"

void test_tracklog() {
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
    if (part()) { // only a fix of the last one's second, or up to 4 s before it, is left out
        fresh(); Fix f; f.day = 9847, f.lat = 5, f.lon = 5, f.quality = 1; const auto at = [&](uint32_t sod) { f.sod = sod; return tl->append(f, 3, 1); };
        CHECK(at(1000) && at(1000) && at(999) && at(998) && at(997) && at(996) && dr->snapshot()); auto v = nmea(); CHECK(v.size() == 1 && parse(v[0].data).size() == 1);
        CHECK(at(995) && at(996) && dr->snapshot()); v = nmea();
        // TST-drops_only_four_seconds_back: After a fix at second 1000 those at 1000 and at 999 down to 996 are left out, while one at 995 is kept, in a new file, and so is the one after it. Verifies RUL-logger_drops_nothing.
        CHECK(v.size() == 2 && parse(v[0].data).size() == 1 && parse(v[1].data).size() == 2 && parse(v[1].data)[0].sod == 995 && parse(v[1].data)[1].sod == 996);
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
}
