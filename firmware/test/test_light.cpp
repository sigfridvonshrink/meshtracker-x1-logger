// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// Host tests of src/core: the light and the nag's sounds.
#include "test_common.h"

void test_light() {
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
}
