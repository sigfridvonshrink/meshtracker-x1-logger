// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the orbit files.
#include "test_common.h"

void test_epo() {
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
}
