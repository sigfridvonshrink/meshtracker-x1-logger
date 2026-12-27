// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the charge: the table, the charging curve, the nag, the cycles.
#include "test_common.h"

void test_battery() {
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
    if (part()) { // full once, then a top-up or a cell settling lower: the nag off still holds to the unplugging
        ChargeNag n; std::string log; const auto run = [&](uint32_t from, uint32_t to, bool full) { for (uint32_t t = from; t < to; t++) if (n.update(t, 95, false, full, false).beeps) log += "beep "; };
        // TST-nag_off_kept_to_unplugging: One answer with the nag off still holds 940 s later, and a check under TST-nag_and_its_asks shows that a new charge begins with the nag on. Verifies RUL-nag_off_to_unplugging.
        run(0, 60, false); n.answered(LEAVE_NOISE | LEAVE_NAG_OFF); run(60, 1000, false); CHECK(n.nagOff() && !n.fullSeen() && n.red(false));
        run(1000, 1100, true); CHECK(n.fullSeen() && !n.red(true)); run(1100, 1150, false); n.answered(LEAVE_NOISE); CHECK(n.nagOff() && !n.aloud() && !n.red(false)); // the phone's nag on in the gap
        run(1150, 1200, false); n.answered(LEAVE_NOISE); run(1200, 9000, true); CHECK(log.empty() && n.nagOff() && !n.red(true) && !n.red(false));
        n.plugged(); CHECK(!n.fullSeen()); run(0, 70, false); n.answered(LEAVE_NAG_OFF); n.answered(LEAVE_NOISE); CHECK(!n.nagOff() && n.red(false)); // a new charge: before full, the nag on undoes it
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
    if (part()) { // the charge read off the cable: the voltage's alone, whatever the charging curve
        const ChargeTable inUse = chargeTable; CHECK(drainTable(184)); Curve line, bent; for (int i = 0; i <= 50; i++) line.s[(size_t)i] = (uint16_t)(332 * i);
        line.unknown(0, 50), bent.unknown(0, 50); const auto counted = [] { ChargeCount c; c.plugged(true, 0, 3700, OffCable(), 3950); c.at(1400, true, false, false, 3950); c.unplugged(23, 0, false); return c; };
        chargeCurve.reset(); std::vector<uint8_t> was; for (int mv = 3000; mv <= 4400; mv++) was.push_back(percentOf(mv));
        CHECK(line.into(chargeCurve)); ChargeCount a = counted(); CHECK(bent.into(chargeCurve)); ChargeCount b = counted(); bool same = true; for (int mv = 3000; mv <= 4400; mv++) same &= percentOf(mv) == was[(size_t)(mv - 3000)];
        // TST-curve_leaves_the_unplugged_charge: Another charging curve changes the charge counted on the cable and neither the percent of any voltage nor the charge read a minute after the unplugging. Verifies CON-log_curve_unplugged_untouched.
        CHECK(same && a.percent() == 48 && b.percent() == 52 && a.rested(3800).after == 50 && b.rested(3800).after == 50);
        chargeTable = inUse; chargeCurve.reset();
    }
}
