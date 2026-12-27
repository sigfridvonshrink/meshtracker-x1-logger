// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the battery log.
#include "test_common.h"

void test_batterylog() {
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
}
