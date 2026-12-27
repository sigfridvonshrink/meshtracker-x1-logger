// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the receiver: its words, its settings, its time.
#include "test_common.h"

void test_receiver() {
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
    if (part()) { // the receiver's $PAIR lines, kept for the serial port: each counted, without its checksum, 95 characters of it at most
        NmeaIn in; Fix f; const auto hear = [&](const std::string &body) { char o[160]; const size_t n = nmeaCommand(body.c_str(), o, sizeof o); for (size_t i = 0; i < n; i++) in.feed(o[i], f); return n > 0; };
        std::string longest = "$PAIR999,"; while (longest.size() < 110) longest += (char)('0' + longest.size() % 10);
        // TST-pair_line_without_checksum: Two lines of the receiver, an answer and one of another kind, are each kept as they are without the checksum, and one of 110 characters is cut to its first 95 (that each is shown, for 10 s, is main.cpp's). Verifies RUL-serial_pair_answers.
        CHECK(hear("$PAIR001,050,0") && in.pairs == 1 && !strcmp(in.pair, "$PAIR001,050,0") && hear("$PAIR051,1000") && in.pairs == 2 && !strcmp(in.pair, "$PAIR051,1000") && hear(longest) && in.pairs == 3 && in.pair == longest.substr(0, 95));
    }
    if (part()) { // an acknowledgement broken on the way: taken out up to where it broke, what follows is the NMEA's
        uint8_t m[20]; const uint8_t pay[4] = {0xB1, 0x04, 0, 0}; const size_t n = epoMessage(EPO_ACK, pay, 4, m);
        auto given = [&](size_t at) { BinIn b; uint8_t x[20]; memcpy(x, m, n); if (at < n) x[at] ^= 0x55; size_t g = 0; for (size_t i = 0; i < n; i++) g += fd(b, x[i]); return g; };
        // TST-broken_acknowledgement_taken_out: A whole acknowledgement gives the NMEA nothing, one with a wrong checksum gives it only the two bytes after the checksum, one with a wrong end only the last byte. Verifies RUL-only_acknowledgements_taken_out.
        CHECK(given(n) == 0 && given(n - 3) == 2 && given(n - 2) == 1);
    }
}
