// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the drive and its files.
#include "test_common.h"

void test_drive() {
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
    if (part()) { // the drive shown while the flash takes nothing: told, and the rest shown
        fresh(); Walk w(9847, 0, 5, 5); CHECK(dr->snapshot()); for (int i = 0; i < 10; i++) tl->append(w.step(), 3, 1); CHECK(dr->snapshot()); tl->append(w.step(), 3, 1); ram->dead = true; CHECK(!dr->snapshot());
        CHECK(nmea().size() == 1 && parse(nmea()[0].data).size() == 10); ram->dead = false; CHECK(dr->snapshot());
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
    if (imagePath && mine_ == parts_ - 1) { // an image for the tools that read real drives, and the fixes it must hold
        fresh(); Walk w(9847, 85000, 270000000, 540000000); FILE *ref = fopen((std::string(imagePath) + ".ref").c_str(), "w"); Fix f;
        for (int i = 0; i < 6000; i++) { f = w.step(); tl->append(f, 3, 473); fprintf(ref, "%ld %.7f %.7f\n", 946684800L + f.day * 86400L + (long)f.sod, f.lat / 6e6, f.lon / 6e6); if (i == 4000) tl->close(); }
        Reading rd; for (uint32_t i = 0; i < 700; i++) rd.mv = (uint16_t)(4300 - i), bl->keep(i * 60, rd, 1798000000 + i * 60); fclose(ref); dr->setAddress(0x04A5B6C7u, 0xFFFF1203u); dr->setPin(42); dr->snapshot(); FILE *o = fopen(imagePath, "wb"); uint8_t s[512];
        for (uint32_t l = 0; l < Drive::sectors(); l++) { // sparse: the volume is 2.3 GB, nearly all of it empty
            dr->read(l, s); bool zero = true; for (uint8_t x : s) zero &= x == 0;
            if (zero) fseek(o, 512, SEEK_CUR); else fwrite(s, 1, 512, o);
        }
        fflush(o); CHECK(ftruncate(fileno(o), (off_t)Drive::sectors() * 512) == 0); fclose(o);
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
}
