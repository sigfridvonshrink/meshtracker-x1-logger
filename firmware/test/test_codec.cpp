// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the calendar, the record and the pages' coding.
#include "test_common.h"

void test_codec() {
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
}
