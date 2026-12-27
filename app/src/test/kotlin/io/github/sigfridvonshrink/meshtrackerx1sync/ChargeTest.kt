// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.ZoneOffset

// Protocol version 3's charge, the hours to the switch-off, the dial, and the 7 days' charging.
class ChargeTest {
    private val h = 411576L // a GPS hour
    private val t0 = GpsTime.millisOf(h)
    private val hourMs = 3_600_000L
    private val minMs = 60_000L

    // `81` of version 3: want, flags, the battery (3920 mV, 81 %, drain learnt, 1.64 %/h), then the charge: the cable
    // out; 52 % before the plug, an estimate, counted; 89 min on the cable; 186 s a percent; 41.60 cycles; the last
    // charge ended at 81 %, 5 min past 80 %, unplugged 2 min ago; 70 % read at the last switch-on.
    private val want = byteArrayOf(
        0x81.toByte(), 5, 0, 0x50, 0x0F, 81, 8, 0xA4.toByte(), 0,
        3, 52, 0x21, 89, 0, 0xBA.toByte(), 0, 0x40, 0x10, 0, 0, 81, 5, 0, 2, 0, 70,
    )

    @Test fun chargeFromWant() {
        assertEquals(X1Charge.LENGTH, want.size)
        assertEquals(26, want.size) // 3 + the battery's 6 + the charge's 17
        val b = X1Battery.of(want)!!
        assertEquals(X1Battery(3920, 81, 8, 164), b)
        val c = X1Charge.of(want)!!
        assertEquals(X1Charge(X1Charge.CAUSE_UNPLUG, 52, 0x21, 89, 186, 4160, 81, 5, 2, 70), c)
        assertTrue(c.beforeEstimate && c.lastCounted)
        assertFalse(c.curveFromApp || c.lastEndEstimate || c.naggingAloud || c.nagOff)
        assertTrue(X1Charge.of(want.copyOf().also { it[11] = 0x02 })!!.curveFromApp)
        assertNull(X1Charge.of(want.copyOf(9))) // a firmware before version 3
        assertNull(X1Charge.of(want.copyOf(25))) // the 16 bytes of before the switch-on's reading: not taken
        assertEquals(X1Charge.NONE_U8, X1Charge.of(want.copyOf().also { it[25] = 0xFF.toByte() })!!.onRest)
        assertEquals(X1Charge.CAUSE_SWITCH_OFF, X1Charge.of(want.copyOf().also { it[9] = 6 })!!.cause)
        // the cycles' four bytes, little-endian; the 16-bit fields' "none"
        val big = want.copyOf(); big[16] = 4; big[17] = 3; big[18] = 2; big[19] = 1; big[23] = 0xFF.toByte(); big[24] = 0xFF.toByte()
        assertEquals(0x01020304L, X1Charge.of(big)!!.cyclesHundredths)
        assertEquals(X1Charge.NONE_U16, X1Charge.of(big)!!.minutesSinceUnplug)
        assertEquals(0xFFFFFFFFL, X1Charge.of(want.copyOf().also { for (i in 16..19) it[i] = 0xFF.toByte() })!!.cyclesHundredths)
    }

    @Test fun theLogAndTheCurveAfterIt() {
        val m = want + byteArrayOf(0x34, 0x12, 0xEF.toByte(), 0xBE.toByte(), 4, 3, 2, 1, 0xCD.toByte(), 0xAB.toByte())
        assertEquals(36, m.size); assertEquals(X1Log(0x1234, 0xBEEF, 0x01020304, 0xABCD), X1Log.of(m)); assertEquals("2.0.17", X1Log.of(m + byteArrayOf(2, 0, 17))!!.firmware); assertNull(X1Log.of(m + byteArrayOf(0, 0, 0))!!.firmware); assertNull(X1Log.of(m.copyOf(34))) // no curve told: another firmware
    }

    @Test fun lastChargeFromAPush() {
        val c = X1Charge.of(want)!!
        val b = X1Battery.of(want)!!
        val r = Charge.lastCharge(c, b, t0)!!
        assertEquals(ChargeRecord(t0 - 2 * minMs, 52, 81, 89, 5, true, beforeEstimate = true, endEstimate = false), r)
        assertEquals(29, r.gain)
        assertEquals(0.29, r.cyclesAdded, 1e-9)
        assertNull(Charge.lastCharge(c, b.copy(flags = 3), t0)) // plugged: a charge running, not the last
        assertNull(Charge.lastCharge(c.copy(lastEnd = 255), b, t0))
        assertNull(Charge.lastCharge(c.copy(minutesSinceUnplug = 65535), b, t0))
        assertEquals(0.0, r.copy(counted = false).cyclesAdded, 0.0)
        // the same unplugging told again at a later push is not new
        val later = Charge.lastCharge(c.copy(minutesSinceUnplug = 62), b, t0 + hourMs)!!
        assertFalse(Charge.isNew(later, listOf(r)))
        assertTrue(Charge.isNew(later.copy(unpluggedMillis = later.unpluggedMillis + 10 * minMs), listOf(r)))
    }

    // TST-eta_of_80_percent: From the plug at 52 % and 180 s a percent the time of 80 % is 84 min after the plug, and there is none with the charge before the plug unknown, at 80 % already or with no rate. Verifies RUL-app_note_80_estimate.
    @Test fun eta() {
        val plug = 1_766_102_400_000L + 20 * hourMs + 5 * minMs // 20:05 UTC
        assertEquals(plug + 84 * minMs, Charge.etaMillis(plug, 52, 180)) // (80 − 52) × 3 min
        assertNull(Charge.etaMillis(plug, X1Charge.NONE_U8, 180))
        assertNull(Charge.etaMillis(plug, 80, 180))
        assertNull(Charge.etaMillis(plug, 52, 0))
        val c = X1Charge(X1Charge.CAUSE_PLUG, 52, 0, 1, 180, 0, 255, 0, 65535)
        assertEquals(plug, Charge.plugMillis(c, plug + minMs))
        val eta = Charge.etaMillis(Charge.plugMillis(c, plug + minMs), c.before, c.rateSeconds)!!
        assertEquals("X1 charging: 80 % at about 21:29", Charge.plugTitle(eta, "52 %", ZoneOffset.UTC))
        assertEquals("52 % at the plug · in 1 h 24", Charge.plugText(c, eta, plug))
        assertEquals("~52 % at the plug · in 1 h 23", Charge.plugText(c.copy(flags = 1), eta, plug + minMs))
        assertEquals("X1 charging, at 85 %", Charge.plugTitle(null, X1Battery(4100, 85, 3 or 4, 164).percentWords, ZoneOffset.UTC))
        assertEquals("X1 charging, at ~85 %", Charge.plugTitle(null, X1Battery(4100, 85, 3, 164).percentWords, ZoneOffset.UTC)) // counted from an estimate
        assertTrue(Charge.NAG_OFF_TEXT.lines().first().let { "double-click the X1" in it && it.length <= 45 }) // the step, in the line a collapsed notification shows
    }

    // TST-hours_to_the_switch_off: 81 % at 1.64 % an hour is 49 h, 100 % is 60 h and 0 % none. Verifies RUL-app_hours_percent_over_drain.
    @Test fun hoursToTheSwitchOff() {
        assertEquals(49, Hours.of(81, 164))
        assertEquals(60, Hours.fromFull(164))
        assertEquals(0, Hours.of(0, 164))
        // now: the hours at the reading less the time since, never below 0
        assertEquals(49, Hours.now(81, 164, t0, t0))
        assertEquals(37, Hours.now(81, 164, t0, t0 + 12 * hourMs))
        assertEquals(0, Hours.now(81, 164, t0, t0 + 60 * hourMs))
        assertEquals(49, Hours.now(81, 164, t0, t0 - hourMs)) // a clock behind the reading counts nothing back
        assertEquals(0, Hours.now(81, 0, t0, t0))
    }

    // TST-charge_words: A charge's title in the log is "⚡ 21:34 · unplugged at 81 %"; that it is a line of its own, placed at the unplugging, is seen only on the phone (Ui.kt, Screen()). Verifies RUL-app_synclog_charge_line, RUL-app_note_no_cycles.
    @Test fun chargeWords() {
        val r = ChargeRecord(t0, 52, 81, 89, 5, true)
        assertEquals("X1 unplugged at 81 % · about 49 h of logging", Charge.unplugTitle(r, 164))
        assertEquals("52 → 81 % in 1 h 29 · 5 min past 80 % · +0.29 cycles", Charge.summary(r, withRate = false))
        assertEquals("52 → 81 % in 1 h 29 · 3.1 min/% · 5 min past 80 % · +0.29 cycles", Charge.summary(r, withRate = true))
        assertEquals("~47 → 79 % in 1 h 38 · 3.1 min/%", Charge.summary(ChargeRecord(t0, 47, 79, 98, 0, false, beforeEstimate = true), withRate = true))
        assertEquals("⚡ 21:34 · unplugged at 81 %", Charge.logTitle(r, "21:34"))
        val c = X1Charge(X1Charge.CAUSE_AT_80, 52, 0, 84, 180, 0, 255, 0, 65535)
        assertEquals("52 → 80 % in 1 h 24. It nags from now.", Charge.at80Text(c, noiseAllowed = true, nagOn = true))
        assertEquals("52 → 80 % in 1 h 24. It only flashes (Do Not Disturb on), and asks again in 10 min.", Charge.at80Text(c, false, true))
        assertEquals("52 → 80 % in 1 h 24. It only flashes: the nag is off for this charge.", Charge.at80Text(c, true, false))
        assertEquals("1 h 00", Charge.duration(60))
        assertEquals("45 min", Charge.duration(45))
    }

    // The nag ticks itself again when a push tells the X1 is full, or unplugged after it was unticked.
    // TST-retick: The box ticks itself at the X1's own mark of full, at the unplugging's push, at a later one telling an unplugging after the untick, or off the cable after a charge held as under way, and stays unticked otherwise. Verifies RUL-app_nag_ticks_itself.
    @Test fun retick() {
        val off = t0
        val charging = X1Battery(4100, 82, 3 or 4, 164)
        val full = X1Battery(4300, 100, 1 or 32, 164)
        val onBattery = X1Battery(3900, 79, 8, 164)
        val at80 = X1Charge(X1Charge.CAUSE_AT_80, 52, 0, 84, 180, 0, 255, 0, 65535)
        assertFalse(Charge.reticks(true, off, full, at80, off + hourMs)) // ticked already
        assertFalse(Charge.reticks(false, off, charging, at80, off + hourMs))
        assertFalse(Charge.reticks(false, off, full.copy(mv = 4100, percent = 82, flags = 1), at80, off + hourMs)) // the charger idle below 4.25 V: not full
        assertTrue(Charge.reticks(false, off, full, at80.copy(cause = X1Charge.CAUSE_ASK), off + hourMs))
        assertTrue(Charge.reticks(false, off, onBattery, at80.copy(cause = X1Charge.CAUSE_UNPLUG, lastEnd = 79, minutesSinceUnplug = 0), off + hourMs))
        // the unplugging's own push ticks it by its cause alone, when the X1 tells no last charge with it
        assertTrue(Charge.reticks(false, off, onBattery, at80.copy(cause = X1Charge.CAUSE_UNPLUG), off + hourMs))
        assertFalse(Charge.reticks(false, off, onBattery, at80.copy(cause = X1Charge.CAUSE_BUTTON), off + hourMs))
        // a double-click later: unplugged after the untick ticks it; an unplugging before it does not (set for tonight)
        val button = at80.copy(cause = X1Charge.CAUSE_BUTTON, lastEnd = 79)
        assertTrue(Charge.reticks(false, off, onBattery, button.copy(minutesSinceUnplug = 30), off + hourMs))
        assertFalse(Charge.reticks(false, off, onBattery, button.copy(minutesSinceUnplug = 90), off + hourMs))
        assertFalse(Charge.reticks(false, off, onBattery, button.copy(lastEnd = 255), off + hourMs))
        // the unplugging's sync missed and the X1 asleep since: it no longer says when, but the phone held that charge as under way
        assertTrue(Charge.reticks(false, off, onBattery, button.copy(lastEnd = 255), off + hourMs, chargingSince = off - hourMs))
        assertFalse(Charge.reticks(false, off, onBattery, button.copy(lastEnd = 255), off + hourMs, chargingSince = off + 1)) // unticked before that plug
        assertFalse(Charge.reticks(false, off, charging, button.copy(lastEnd = 255), off + hourMs, chargingSince = off - hourMs)) // still on the cable
        assertFalse(Charge.reticks(false, off, null, null, off + hourMs))
    }

    @Test fun word() {
        val c = X1Charge(X1Charge.CAUSE_PLUG, 52, 0, 1, 180, 0, 255, 0, 65535)
        val charging = X1Battery(4000, 52, 3, 164)
        assertFalse(Charge.isWord(c, charging))
        assertFalse(Charge.isWord(null, charging))
        assertTrue(Charge.isWord(c.copy(cause = X1Charge.CAUSE_AT_80), charging))
        assertTrue(Charge.isWord(c.copy(cause = X1Charge.CAUSE_ASK), charging))
        assertTrue(Charge.isWord(c.copy(cause = X1Charge.CAUSE_UNPLUG), charging.copy(flags = 0)))
        assertTrue(Charge.isWord(c.copy(cause = X1Charge.CAUSE_BUTTON), charging.copy(flags = 0))) // off the cable since
    }

    // TST-week_of_charging: Of four charges the three of the last 7 days are counted, and the cycles are the sum of those that counted. Verifies RUL-app_week_charging_cycles, RUL-app_week_charging_rate, RUL-app_week_charging_range, RUL-app_week_charging_past_80.
    @Test fun week() {
        val now = t0 + 10 * 86_400_000L
        val w = Charge.week(
            listOf(
                ChargeRecord(now - 8 * 86_400_000L, 30, 90, 180, 40, true), // older than 7 days
                ChargeRecord(now - 3 * 86_400_000L, 47, 79, 98, 0, true),
                ChargeRecord(now - 2 * 86_400_000L, 70, 73, 10, 0, false), // too small for the rate
                ChargeRecord(now - hourMs, 52, 81, 89, 5, true),
            ),
            now,
        )
        assertEquals(3, w.charges)
        assertEquals(0.61, w.cycles, 1e-9)
        assertEquals((98.0 / 32 + 89.0 / 29) / 2, w.medianMinutesPerPercent!!, 1e-9)
        assertEquals(73, w.lowEnd); assertEquals(81, w.highEnd)
        assertEquals(1, w.past80)
        assertEquals("1 charge", w.past80Words); assertEquals("2 charges", w.copy(past80 = 2).past80Words); assertEquals("0 charges", w.copy(past80 = 0).past80Words)
        assertEquals("73–81 %", w.endWords); assertEquals("81 %", w.copy(lowEnd = 81).endWords); assertEquals("—", w.copy(lowEnd = null, highEnd = null).endWords)
        assertEquals("~79 %", Charge.week(listOf(ChargeRecord(now - hourMs, 52, 79, 89, 0, true, endEstimate = true)), now).endWords)
        val none = Charge.week(emptyList(), now)
        assertEquals(ChargeWeek(0, 0.0, null, null, null, 0), none)
    }

    @Test fun drainDays() {
        var d = Charge.addDrain(emptyList(), 10, 164)
        assertEquals(listOf(DrainDay(10, 164)), d)
        assertEquals(d, Charge.addDrain(d, 11, 164)) // the same drain told again: not a new day learnt
        d = Charge.addDrain(d, 11, 160)
        assertEquals(listOf(DrainDay(10, 164), DrainDay(11, 160)), d)
        d = Charge.addDrain(d, 11, 158) // learnt again that day: the day's last
        assertEquals(listOf(DrainDay(10, 164), DrainDay(11, 158)), d)
        assertEquals(listOf(DrainDay(800, 150)), Charge.addDrain(d, 800, 150)) // two years kept
        assertEquals("today", Charge.age(5, 5))
        assertEquals("yesterday", Charge.age(4, 5))
        assertEquals("5 days ago", Charge.age(0, 5))
        assertEquals("3 weeks ago", Charge.age(0, 21))
        assertEquals("7 months ago", Charge.age(0, 213))
        assertEquals("2 years ago", Charge.age(0, 800))
    }

    // The dial: Galileo's 7 days the full circle, ending at the top; GPS + GLONASS and BeiDou 3 days, stopping 4 days
    // earlier; now 6 h after the files' first record.
    private val gal = Coverage(Kind.GAL, h, h + 27 * 6)
    private val gr = Coverage(Kind.GR, h, h + 11 * 6)
    private val bds = Coverage(Kind.BDS, h, h + 11 * 6)

    // TST-dial_rings_and_angles: Three files held give three rings, one of each system, and none held gives none; that they are drawn concentric is seen only on the phone. Verifies RUL-app_dial_arc_per_file, RUL-app_dial_longest_outside, RUL-app_dial_full_circle, RUL-app_dial_top_latest_stop, RUL-app_dial_arc_whole_coverage, RUL-app_dial_past_faint.
    @Test fun dialAngles() {
        val now = t0 + 6 * hourMs
        val rings = Dial.rings(listOf(bds, gr, gal), now)
        assertEquals(listOf(Kind.GAL, Kind.GR, Kind.BDS), rings.map { it.kind }) // the longest outside; a tie by kind
        val g = rings[0]
        assertEquals(0f, g.stopDeg, 1e-3f)
        assertEquals(360f, g.startDeg, 1e-3f)
        assertEquals(162f / 168f * 360f, g.nowDeg, 1e-3f) // time runs counterclockwise: 6 h used of 7 days
        assertEquals(360f - 162f / 168f * 360f, g.usedSweep, 1e-3f)
        val r = rings[1]
        assertEquals(96f / 168f * 360f, r.stopDeg, 1e-3f) // 4 days before the top
        assertEquals(360f, r.startDeg, 1e-3f)
        assertEquals(g.nowDeg, r.nowDeg, 1e-3f) // now is one angle on the one scale
        assertEquals(66f / 168f * 360f, r.leftSweep, 1e-3f) // 2 d 18 h left
        assertEquals(g.nowDeg, Dial.nowDeg(listOf(gal, gr, bds), now)!!, 1e-3f)
        // a day later, every ring's solid part is a day shorter: it shrinks toward its stop
        val later = Dial.rings(listOf(gal, gr, bds), now + 86_400_000L)
        assertEquals(r.leftSweep - 360f / 7, later[1].leftSweep, 1e-3f)
        // past a file's stop, all of it faint
        val after = Dial.rings(listOf(gal, gr), gr.stopMillis + hourMs)
        assertEquals(0f, after[1].leftSweep, 1e-3f)
        assertEquals(after[1].startDeg - after[1].stopDeg, after[1].usedSweep, 1e-3f)
        assertNull(Dial.nowDeg(listOf(gal), gal.stopMillis + 1))
        assertTrue(Dial.rings(emptyList(), now).isEmpty())
        assertEquals(listOf("Outer", "Middle", "Inner"), Dial.places(3))
        assertEquals(listOf("Outer", "Inner"), Dial.places(2))
        assertEquals(gr.stopMillis, Dial.firstStop(listOf(gal, gr, bds)))
    }

    // TST-which_notification_rings: Which of the charge's notifications rings, which only shows itself, and which stays silent. Verifies RUL-app_note_plug_no_sound, RUL-app_note_80_silent_dnd, RUL-app_note_unplugged_silent.
    // Which of the charge's notifications rings, which only shows itself, and which stays silent (RUL-app_note_plug_no_sound, RUL-app_note_80_silent_dnd, RUL-app_note_unplugged_silent).
    // TST-charge_channels: The plug's notification takes the channel shown without a sound, whether or not the phone is in Do Not Disturb; that this channel is itself silent is set in Android and only a phone shows it. Verifies RUL-app_note_plug_no_sound, RUL-app_note_80_silent_dnd, RUL-app_note_unplugged_silent.
    @Test
    fun chargeChannels() {
        fun of(noise: Boolean) = ChargeNote.entries.associateWith { Notify.channelOf(it, noise) }
        val all = mapOf(
            ChargeNote.PLUGGED to Notify.CHARGE_SHOWN, ChargeNote.AT_80 to Notify.CHARGE, ChargeNote.REMINDER to Notify.CHARGE,
            ChargeNote.UNPLUGGED to Notify.CHARGE_QUIET, ChargeNote.NAG_OFF to Notify.CHARGE_QUIET,
        )
        assertEquals(all, of(true))
        assertEquals(all + (ChargeNote.AT_80 to Notify.CHARGE_QUIET), of(false)) // Do Not Disturb
    }

    // TST-under_an_hour_is_empty: The chip of 1 % at 1.70 % an hour says "empty" in place of the hours. Verifies RUL-app_chip_empty.
    @Test
    fun underAnHourIsEmpty() {
        assertEquals("empty", Hours.words(0))
        assertEquals("about 1 h", Hours.words(1))
        assertEquals("~3 h", Hours.words(3, "~"))
        // 1 % at 1.70 %/h is under an hour: the chip says empty
        assertTrue(X1Battery.chip(X1Battery(3350, 1, 8, 170), 0L, 0L).startsWith("1 % · empty"))
    }
}
