// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.LocalDate
import java.time.ZoneId
import java.time.ZoneOffset
import java.time.ZonedDateTime

class CoreTest {
    // A synthetic file: `sets` sets of 6 hours from `first`, `perSet` records each; Galileo and BDS with an ionosphere record.
    private fun epo(kind: Kind, first: Long, sets: Int, perSet: Int = 4): ByteArray {
        val recs = mutableListOf<ByteArray>()
        if (kind != Kind.GR) recs += ByteArray(72) { 1 }
        for (s in 0 until sets) repeat(perSet) {
            val h = first + 6 * s
            recs += ByteArray(72).also { r -> r[0] = h.toByte(); r[1] = (h shr 8).toByte(); r[2] = (h shr 16).toByte(); r[3] = 9 }
        }
        return recs.reduce { a, b -> a + b }
    }

    private val hour = 411576L
    private val now = GpsTime.millisOf(hour) + 3_600_000

    @Test fun gpsHourRoundTrip() {
        assertEquals(hour, GpsTime.hourOf(GpsTime.millisOf(hour)))
        assertEquals(hour, GpsTime.hourOf(GpsTime.millisOf(hour) + 3_599_999))
        // the firmware's own formula: (unix + 18 - 315964800) / 3600
        val unix = 1_797_690_000L
        assertEquals((unix + 18 - 315964800) / 3600, GpsTime.hourOf(unix * 1000))
    }

    @Test fun fileHoursAndValidity() {
        val f = EpoFile(Kind.GAL, epo(Kind.GAL, hour, 28))
        assertEquals(hour, f.firstHour)
        assertEquals(hour + 27 * 6, f.lastHour)
        assertEquals(GpsTime.millisOf(hour + 28 * 6), f.validUntilMillis)
    }

    // TST-sense_check: A file one byte short of whole records is refused, the same file whole passes. Verifies RUL-epo_whole_records, RUL-epo_sets_in_order, RUL-epo_sets_as_days, RUL-epo_not_run_out.
    @Test fun senseCheck() {
        assertNull(EpoCheck.problem(Kind.GR, epo(Kind.GR, hour, 12), now))
        assertNull(EpoCheck.problem(Kind.GAL, epo(Kind.GAL, hour, 28), now))
        assertNotNull(EpoCheck.problem(Kind.GR, epo(Kind.GR, hour, 11), now)) // a set short
        assertNotNull(EpoCheck.problem(Kind.GR, epo(Kind.GR, hour, 12).copyOf(48 * 72 - 1), now)) // cut off
        assertNotNull(EpoCheck.problem(Kind.GR, epo(Kind.GR, hour, 12), GpsTime.millisOf(hour + 72))) // run out
        assertNotNull(EpoCheck.problem(Kind.GR, epo(Kind.GR, hour + 48, 12), now)) // two days ahead
        // a set missing in the middle with one more at the end, and two sets swapped: the X1 would misread the span
        val good = epo(Kind.GR, hour, 12); val set = 4 * 72
        val gap = good.copyOf(); for (i in 11 * set until 12 * set step 72) { val h = hour + 6 * 20; gap[i] = h.toByte(); gap[i + 1] = (h shr 8).toByte(); gap[i + 2] = (h shr 16).toByte() }
        assertNotNull(EpoCheck.problem(Kind.GR, gap, now))
        val swapped = good.copyOf(); System.arraycopy(good, 10 * set, swapped, 11 * set, set); System.arraycopy(good, 11 * set, swapped, 10 * set, set)
        assertNotNull(EpoCheck.problem(Kind.GR, swapped, now))
        assertNotNull(EpoCheck.problem(Kind.BDS, ByteArray(49 * 1024 / 72 * 72), now)) // more than the X1's slot for it
    }

    // The bench's layout, byte for byte: struct '<BBIHBhhB' then '<BIII' per file, then the morning start's '<BHhH' and the zone's
    // next clock change '<Ih', the leave 'B', and the battery log held '<HI'.
    // TST-header_layout: The header every push opens with carries the UTC seconds and milliseconds, with a place and files or without either. Verifies RUL-time_at_every_push, RUL-position_when_known, RUL-header_has_time, RUL-header_has_position, RUL-msg_little_endian, RUL-msg_01_version, RUL-msg_01_place.
    @Test fun headerLayout() {
        val gr = EpoFile(Kind.GR, epo(Kind.GR, hour, 12))
        val h = Messages.header(1_766_102_400_500L, Place10(-123, 456), listOf(gr), MorningBlock.OFF, Leave.byte(true, true))
        assertEquals(14 + 13 + 7 + 6 + 1 + 6, h.size)
        val expect = byteArrayOf(
            1, 4, 0x80.toByte(), 0x95.toByte(), 0x44, 0x69, 0xF4.toByte(), 0x01, 1,
            0x85.toByte(), 0xFF.toByte(), 0xC8.toByte(), 0x01, 1,
            0, 0xB8.toByte(), 0x47, 0x06, 0, 0x80.toByte(), 0x0D, 0, 0,
        ) + byteArrayOf(gr.crc.toByte(), (gr.crc shr 8).toByte(), (gr.crc shr 16).toByte(), (gr.crc shr 24).toByte()) +
            ByteArray(7 + 6) + byteArrayOf(1) + ByteArray(6)
        assertArrayEquals(expect, h)
        val none = Messages.header(1_766_102_400_000L, null, emptyList(), MorningBlock.OFF, 0)
        assertEquals(14 + 7 + 6 + 1 + 6, none.size)
        assertEquals(0, none[8].toInt())
        assertEquals(0, none[13].toInt())
        assertEquals(X1.HEADER_ROOM, Messages.header(0, null, List(3) { gr }, MorningBlock.OFF, 0).size)
    }

    // The morning start's 7 bytes after the files: flags, start minute, UTC offset, last day since 2000.
    // TST-header_morning_start_2: The 7 bytes after the files are the flag, the minute, the UTC offset, negative too, and the last day. Verifies RUL-msg_01_morning_start, RUL-msg_01_morning_start_off.
    @Test fun headerMorning() {
        val on = Messages.header(1_766_102_400_000L, null, emptyList(), MorningBlock(true, 450, 60, 9488), 0)
        assertArrayEquals(byteArrayOf(1, 0xC2.toByte(), 0x01, 0x3C, 0, 0x10, 0x25), on.copyOfRange(14, 21))
        val west = Messages.header(1_766_102_400_000L, null, emptyList(), MorningBlock(true, 1439, -300, 9484), 0)
        assertArrayEquals(byteArrayOf(1, 0x9F.toByte(), 0x05, 0xD4.toByte(), 0xFE.toByte(), 0x0C, 0x25), west.copyOfRange(14, 21))
        val off = Messages.header(1_766_102_400_000L, null, emptyList(), MorningBlock.OFF, 0)
        assertArrayEquals(ByteArray(7), off.copyOfRange(14, 21))
    }

    // The zone's next clock change, 6 bytes between the morning start and the leave: u32 UTC seconds, i16 the offset after it.
    // TST-header_clock_change: The 6 bytes after the morning start are the change's UTC time and the offset after it, and all zero with the morning start off. Verifies RUL-msg_01_clock_change.
    @Test fun headerClockChange() {
        val h = Messages.header(0, null, emptyList(), MorningBlock(true, 450, 120, 9797, 0x01020304L, -300), 3, 0xABCD to 5L)
        assertArrayEquals(byteArrayOf(4, 3, 2, 1, 0xD4.toByte(), 0xFE.toByte()), h.copyOfRange(21, 27))
        assertEquals(3, h[27].toInt()); assertEquals(0xCD.toByte(), h[28])
        assertArrayEquals(ByteArray(6), Messages.header(0, null, emptyList(), MorningBlock.OFF, 3).copyOfRange(21, 27))
    }

    // The leave, after the morning start: bit 0 noise allowed (no Do Not Disturb), bit 1 the nag unticked.
    // TST-header_leave: Bit 1 of the leave is set exactly when the nag is unticked, and the leave is the byte after the clock change. Verifies RUL-msg_01_leave_nag_off, RUL-msg_01_log_held.
    @Test fun headerLeave() {
        assertEquals(1, Leave.byte(noiseAllowed = true, nagOn = true))
        assertEquals(0, Leave.byte(noiseAllowed = false, nagOn = true))
        assertEquals(3, Leave.byte(noiseAllowed = true, nagOn = false))
        assertEquals(2, Leave.byte(noiseAllowed = false, nagOn = false))
        val h = Messages.header(1_766_102_400_000L, null, emptyList(), MorningBlock(true, 450, 60, 9488), Leave.byte(false, false))
        assertEquals(34, h.size)
        assertEquals(2, h[27].toInt())
        assertEquals(4, h[1].toInt()) // the version: 4 only, no fallback
        val held = Messages.header(0, null, emptyList(), MorningBlock.OFF, 0, 0xABCD to 0x01020304L)
        assertArrayEquals(byteArrayOf(0xCD.toByte(), 0xAB.toByte(), 4, 3, 2, 1), held.copyOfRange(28, 34))
    }

    @Test fun wantFlags() {
        assertEquals(0, Messages.wantFlags(byteArrayOf(0x81.toByte(), 7))) // version 1's 2 bytes
        assertEquals(1, Messages.wantFlags(byteArrayOf(0x81.toByte(), 7, 1)))
        assertEquals(0, Messages.wantFlags(byteArrayOf(0x81.toByte(), 7, 0)))
        assertEquals(0xFE, Messages.wantFlags(byteArrayOf(0x81.toByte(), 0, 0xFE.toByte())))
    }

    private val paris = ZoneId.of("Europe/Paris")
    private val fri = 1_766_102_400_000L // Friday 2025-12-19 00:00 UTC, 01:00 in Paris; day 9484 since 2000
    private fun local(h: Int, m: Int = 0, day: Int = 0) = fri + day * 86_400_000L + (h - 1) * 3_600_000L + m * 60_000L // Paris, winter

    // TST-morning_next_start_local: The next start is at the set minute of the phone's local day, today while still ahead and else tomorrow. Verifies RUL-app_morning_start_time.
    @Test fun morningNextStart() {
        assertEquals(9484, Morning.day2000(LocalDate.of(2025, 12, 19)))
        assertEquals(LocalDate.of(2025, 12, 19), Morning.dateOf(9484))
        assertEquals(LocalDate.of(2025, 12, 19), Morning.next(450, local(7), paris).toLocalDate()) // today, not yet passed
        assertEquals(LocalDate.of(2025, 12, 20), Morning.next(450, local(8), paris).toLocalDate()) // passed: tomorrow
        assertEquals(LocalDate.of(2025, 12, 20), Morning.next(450, local(7, 30), paris).toLocalDate()) // at the minute: passed
        assertEquals(local(7, 30), Morning.next(450, local(7, 29), paris).toInstant().toEpochMilli())
    }

    // TST-morning_last_day_and_remaining: Five starts set before today's time end on the fifth day from today, and set after it on the fifth from tomorrow. Verifies RUL-app_morning_days_from_next, RUL-app_morning_past_sent_off.
    @Test fun morningLastDayAndRemaining() {
        val s = Morning.switchOn(MorningSetting(days = 5), local(7), paris)
        assertEquals(9488, s.lastDay) // Fri to Tue: 5 starts
        assertEquals(5, Morning.remaining(s, local(7), paris))
        assertEquals(4, Morning.remaining(s, local(8), paris))
        assertEquals(9489, Morning.switchOn(MorningSetting(days = 5), local(8), paris).lastDay) // from tomorrow
        assertEquals(1, Morning.remaining(s, local(7, day = 4), paris)) // Tuesday before its start
        assertEquals(0, Morning.remaining(s, local(8, day = 4), paris)) // Tuesday after it: over
        assertFalse(Morning.active(s, local(8, day = 4), paris))
        assertEquals(MorningBlock.OFF, Morning.block(s, local(8, day = 4), paris))
        assertEquals(0, Morning.remaining(Morning.switchOff(s, local(7)), local(7), paris))
        assertEquals(MorningBlock.OFF, Morning.block(Morning.switchOff(s, local(7)), local(7), paris))
        // a new count from the next start, kept within 1..60, and remembered for the next switch-on
        val d = Morning.withDays(s, 2, local(8), paris)
        assertEquals(9486, d.lastDay); assertEquals(2, d.days); assertEquals(2, Morning.remaining(d, local(8), paris))
        assertEquals(1, Morning.withDays(s, 0, local(8), paris).days)
        assertEquals(60, Morning.withDays(s, 61, local(8), paris).days)
        // a new time keeps the starts to come: 06:00 has passed at 07:00, so they run from tomorrow
        val t = Morning.withMinute(s, 6 * 60, local(7), paris)
        assertEquals(9489, t.lastDay); assertEquals(5, Morning.remaining(t, local(7), paris)); assertEquals(5, t.days)
        assertEquals(local(7, 30, day = 4), Morning.lastStart(s, paris).toInstant().toEpochMilli())
    }

    @Test fun morningUtcOffset() {
        val s = Morning.switchOn(MorningSetting(), local(7), paris)
        assertEquals(MorningBlock(true, 450, 60, 9488, utc(2026, 3, 29, 1), 120), Morning.block(s, local(7), paris))
        val summer = ZonedDateTime.of(2026, 7, 1, 6, 0, 0, 0, paris).toInstant().toEpochMilli()
        assertEquals(120, Morning.block(Morning.switchOn(MorningSetting(), summer, paris), summer, paris).utcOffsetMinutes)
        // Auckland is 13 h ahead: at Friday 00:00 UTC it is Friday 13:00 there, so the first start is Saturday there
        val auckland = ZoneId.of("Pacific/Auckland")
        val a = Morning.switchOn(MorningSetting(days = 1), fri, auckland)
        assertEquals(9485, a.lastDay)
        assertEquals(MorningBlock(true, 450, 780, 9485, utc(2026, 4, 4, 14), 720), Morning.block(a, fri, auckland))
        val ny = ZoneId.of("America/New_York") // Thursday 19:00 there: the first start Friday
        assertEquals(MorningBlock(true, 450, -300, 9484, utc(2026, 3, 8, 7), -240), Morning.block(Morning.switchOn(MorningSetting(days = 1), fri, ny), fri, ny))
    }

    private fun utc(y: Int, m: Int, d: Int, h: Int) = ZonedDateTime.of(y, m, d, h, 0, 0, 0, ZoneOffset.UTC).toEpochSecond()

    // TST-morning_next_clock_change: The block for the X1 has the zone's next clock change and the offset after it, the following one from that second on, and zeros for a zone without changes. Verifies RUL-app_morning_change_told_ahead.
    @Test fun morningNextClockChange() {
        // Paris, the day before the last Sunday of October 2026: the change on the 25th at 01:00 UTC, +60 after it
        val sat = ZonedDateTime.of(2026, 10, 24, 6, 0, 0, 0, paris).toInstant().toEpochMilli()
        val s = Morning.switchOn(MorningSetting(), sat, paris)
        val b = Morning.block(s, sat, paris)
        assertEquals(1_792_890_000L, b.changeUtcSeconds); assertEquals(120, b.utcOffsetMinutes); assertEquals(60, b.offsetAfterMinutes)
        // at the change's own second it is the next one, in March
        val after = Morning.block(s, 1_792_890_000_000L, paris)
        assertEquals(60, after.utcOffsetMinutes); assertEquals(utc(2027, 3, 28, 1), after.changeUtcSeconds); assertEquals(120, after.offsetAfterMinutes)
        // a zone without changes: zeros, the start still on; and all zeros with the start off
        val fixed = Morning.block(Morning.switchOn(MorningSetting(), sat, ZoneOffset.UTC), sat, ZoneOffset.UTC)
        assertEquals(true, fixed.on); assertEquals(0L, fixed.changeUtcSeconds); assertEquals(0, fixed.offsetAfterMinutes)
        assertEquals(MorningBlock.OFF, Morning.block(Morning.switchOff(s, sat), sat, paris))
    }

    // TST-data_message: A piece has 02, the file, the offset and 238 bytes at MTU 247, 244 in all, and 176 bytes at MTU 185. Verifies RUL-msg_02_data.
    @Test fun dataMessage() {
        val bytes = ByteArray(500) { it.toByte() }
        val m = Messages.data(Kind.BDS, 238, bytes, 238)
        assertEquals(244, m.size) // MTU 247 - 3
        assertArrayEquals(byteArrayOf(2, 2, 0xEE.toByte(), 0, 0, 0), m.copyOf(6))
        assertEquals(238.toByte(), m[6])
        assertEquals(238, X1.chunkFor(247))
        assertEquals(176, X1.chunkFor(185))
    }

    // TST-place_rounding: Place.round gives whole tenths of a degree, the only form the header takes, and a check under TST-fixed_user_agent shows the forecast's request with no more than the tenths. Verifies RUL-position_rounded_before_leaving.
    @Test fun placeRounding() {
        assertEquals(Place10(123, 49), Place.round(12.34, 4.94))
        assertEquals(Place10(-339, -1812.coerceIn(-1800, 1800)), Place.round(-33.94, -181.2))
        assertEquals(Place10(124, 50), Place.round(12.36, 4.96)) // rounded to the nearest tenth, not cut: away from zero too
        assertEquals(Place10(-340, -51), Place.round(-33.96, -5.06))
    }

    @Test fun timeLeft() {
        assertEquals("2 d 15 h", Format.left((2 * 24 + 15) * 3_600_000L + 59_000))
        assertEquals("3 h 5 min", Format.left(3 * 3_600_000L + 5 * 60_000))
        assertEquals("run out", Format.left(0))
        val base = 1_766_102_400_000L // a Friday 00:00 UTC
        assertEquals("today 06:00", Format.until(base + 6 * 3_600_000, base, ZoneOffset.UTC))
        assertEquals("tomorrow 06:00", Format.until(base + 30 * 3_600_000, base, ZoneOffset.UTC))
    }

    // Within a sentence only "Today" and "Yesterday" lose their capital: a weekday or a month keeps it.
    @Test fun agoWithinASentence() {
        val at = local(21, 34) // Friday 19 December 2025, in Paris
        fun day(n: Int) = local(22, 0, n)
        assertEquals("today 21:34", Format.mid(at, day(0), paris)); assertEquals("yesterday 21:34", Format.mid(at, day(1), paris))
        val kept = java.util.Locale.getDefault()
        try {
            java.util.Locale.setDefault(java.util.Locale.ENGLISH)
            assertEquals("Fri 21:34", Format.mid(at, day(3), paris)); assertEquals("19 Dec 21:34", Format.mid(at, day(7), paris))
            val zone = ZoneId.systemDefault() // the chip and the warning read the phone's own
            val told = ZonedDateTime.of(2025, 12, 19, 21, 34, 0, 0, zone); val later = told.plusDays(3).toInstant().toEpochMilli(); val t = told.toInstant().toEpochMilli()
            assertEquals("62 % · about 36 h of logging · Fri 21:34", X1Battery.chip(X1Battery(3920, 62, 8, 170), t, later))
            assertEquals("Charge the X1: about 11 h of logging left (20 % yesterday 21:34)", X1Battery.warning(X1Battery(3700, 20, 8, 170), null, t, told.plusHours(23).toInstant().toEpochMilli()))
        } finally {
            java.util.Locale.setDefault(kept)
        }
    }

    // TST-radio_not_the_switch: switched off with the low-energy side running, the X1 can still be reached; only with both off it cannot. Verifies RUL-app_goes_by_low_energy_not_switch.
    @Test fun theSwitchOffIsNotTheRadioOff() {
        assertEquals(Radio.ON, Radio.of(switchedOn = true, lowEnergy = true))
        assertEquals(Radio.LOW_ENERGY, Radio.of(switchedOn = false, lowEnergy = true))
        assertEquals(Radio.OFF, Radio.of(switchedOn = false, lowEnergy = false))
        assertTrue(Radio.LOW_ENERGY.reachesX1); assertTrue(Radio.ON.reachesX1); assertFalse(Radio.OFF.reachesX1)
        assertNull(Words.wake("low energy only")) // the app's own scan refused there, Android's watching goes on
        assertEquals("Background wake-up is off: Bluetooth is off", Words.wake("Bluetooth off"))
        assertNotNull(Words.wake("refused by Android"))
    }

    @Test fun pairingStates() {
        assertEquals(Pairing.NONE, Pairing.of(associated = false, nearby = true, bluetoothOn = true, bonded = false))
        assertEquals(Pairing.PAIRED, Pairing.of(true, true, true, true))
        assertEquals(Pairing.UNFINISHED, Pairing.of(true, true, true, false))
        assertEquals(Pairing.UNKNOWN, Pairing.of(true, false, true, false)) // the bond not to be read
        assertEquals(Pairing.UNKNOWN, Pairing.of(true, true, false, false)) // Bluetooth off: Android calls it not bonded
        assertEquals(Words.NOT_FOUND, Words.notPaired(null)); assertEquals(Words.NOT_FOUND, Words.notPaired("discovery_timeout"))
        assertEquals("The pairing was cancelled.", Words.notPaired("user_rejected")); assertEquals("The pairing was cancelled.", Words.notPaired("canceled"))
        assertEquals("The pairing did not work (internal_error). Double-click the X1 on its cable, then try again.", Words.notPaired("internal_error"))
    }

    // TST-wake_and_needs: The needs are Nearby devices, Notifications, approximate location and location all the time, in that order and no other; the card lists every one of them (UiSetUp.kt, SetUpCard()). Verifies RUL-app_setup_needs, RUL-app_setup_state_in_words.
    @Test fun wakeAndNeeds() {
        for (s in listOf("on", "on, every advertisement", "", "off", "not paired")) assertNull(s, Words.wake(s))
        assertEquals("Background wake-up is off: allow Nearby devices", Words.wake("no scan permission"))
        assertEquals("Background wake-up is off: Bluetooth is off", Words.wake("Bluetooth off"))
        assertNotNull(Words.wake("refused by Android"))
        assertEquals("allowed", Words.state(true)); assertEquals("not allowed yet", Words.state(false))
        assertEquals(listOf(Need.NEARBY, Need.NOTIFICATIONS, Need.PLACE, Need.PLACE_ALWAYS), Need.entries.toList())
    }

    // TST-watching_begun_anew: Watch.mustWait says wait while a push runs, even with the X1 never seen, and not once none runs (Watch.again obeying it needs a phone). Verifies RUL-watching_not_during_push, RUL-watching_not_near_x1_seen, RUL-watching_refused_twice_told.
    @Test fun theWatchingBegunAnew() {
        val t = 1_000_000_000L
        assertTrue(Watch.mustWait(t, t, false)); assertTrue(Watch.mustWait(t, t - 74_999, false)); assertFalse(Watch.mustWait(t, t - 75_000, false))
        assertTrue(Watch.mustWait(t, 0, true)); assertFalse(Watch.mustWait(t, 0, false))
        assertFalse(Watch.mustWait(t, t + 60_000, false)) // the phone's clock set back: no endless wait
        assertTrue(Watch.due(t, 0)); assertFalse(Watch.due(t, t - 1)); assertTrue(Watch.due(t, t - Downloads.EVERY_MS)); assertTrue(Watch.due(t, t + 1))
        assertNull(Words.watch(0)); assertNull(Words.watch(1)); assertNotNull(Words.watch(2))
    }

    // TST-morning_change_waits: A change newer than the last sync that worked gives "Reaches the X1 at its next sync", ticked or unticked, and nothing once a later sync has taken it. Verifies RUL-app_morning_change_waits, RUL-app_morning_still_switches_on.
    @Test fun whatAMorningChangeWaitsFor() {
        val had = Morning.switchOn(MorningSetting(days = 5), local(7), paris) // 07:30, Fri to Tue
        val sync = local(7, 5); val at = local(9)
        val off = Morning.switchOff(had, at)
        val reaches = "Reaches the X1 at its next sync"
        fun waits(s: MorningSetting, onX1: MorningSetting?, lastSync: Long, now: Long = at) = Words.morningWaits(s, onX1, lastSync, now, paris)
        assertEquals(emptyList<String>(), waits(had, had, sync)); assertEquals(emptyList<String>(), waits(off, had, at + 1))
        assertEquals(listOf(reaches, "Until then the X1 still switches on at 07:30"), waits(off, had, sync))
        assertEquals(listOf(reaches), waits(Morning.withMinute(had, 360, at, paris), had, sync)) // still ticked
        assertEquals(listOf(reaches), waits(off, null, sync)); assertEquals(listOf(reaches), waits(off, had, 0)) // what the X1 has not known
        assertEquals(listOf(reaches), waits(off, had, sync, local(9, day = 4))) // its last start is past
        assertEquals(listOf(reaches), waits(off, MorningSetting(), sync)) // it has none
    }

    // TST-sync_tiles: The Files tile says how many files the sync sent, that none was needed, or that it is not known or none was sent when the sync failed. Verifies RUL-app_last_push_files_sent.
    @Test fun syncTiles() {
        fun tiles(p: PushRecord) = listOf(Words.time(p), Words.place(p), Words.files(p))
        val ok = PushRecord(0, 5, true, listOf("GPS", "Galileo"), 9, true, true, "")
        assertEquals(listOf("sent", "sent, 0.1°", "2 sent"), tiles(ok))
        assertEquals(listOf("sent", "not sent", "none needed"), tiles(ok.copy(files = emptyList(), placeSent = false)))
        val lost = PushRecord(0, 5, false, emptyList(), 0, false, false, "")
        assertEquals(listOf("not sent", "not sent", "not sent"), tiles(lost)) // the X1 not reached
        assertEquals(listOf("sent", "not known", "not known"), tiles(lost.copy(battery = X1Battery(3920, 62, 8, 170)))) // cut off after its answer
        assertEquals(listOf("sent", "sent, 0.1°", "none needed"), tiles(ok.copy(ok = false, files = emptyList()))) // the log alone cut short
    }

    // TST-failed_look_in_words: A failed look is told by its reason in plain words followed by when it was; that the card then has the line is seen only on the phone (UiSync.kt, OrbitFiles()). Verifies RUL-app_files_look_failed.
    @Test fun downloadWords() {
        val no = "Unable to resolve host \"example.org\": No address associated with hostname"
        assertEquals("No network", Words.downloadProblem("$no; $no; $no"))
        assertEquals("No network", Words.downloadProblem("failed to connect to example.org after 5000ms: isConnected failed: ENETUNREACH (Network is unreachable)"))
        assertEquals("MediaTek's server did not answer; a.DAT: HTTP 500", Words.downloadProblem("timeout; a.DAT: HTTP 500; timeout"))
        assertEquals("No network, 21:34", Words.lastAttempt("$no; $no; $no", "21:34"))
        assertEquals("MediaTek's server did not answer, yesterday 21:34", Words.lastAttempt("timeout", Format.mid(local(21, 34), local(22, 0, 1), paris)))
        assertEquals("No network", Words.lastAttempt(no, null)) // its time not kept
        assertEquals("The orbits could not be checked. No network.", Words.downloaded(false, false, "$no; $no"))
        assertEquals("The orbits on the phone are the newest.", Words.downloaded(true, false, null))
        assertEquals("Newer orbits downloaded. The X1 has them at its next sync.", Words.downloaded(true, true, null))
    }

    // An hour's change in 60 does not fill the chart's height; a large one does.
    @Test fun chartScale() {
        val (lo, hi) = Format.chartRange(listOf(60, 61)); assertEquals(54.45f, lo, 1e-3f); assertEquals(66.55f, hi, 1e-3f)
        assertEquals(40f to 80f, Format.chartRange(listOf(80, 40)))
    }

    // TST-battery_from_want: The bytes 50 0F at the battery's start are read as 3920 mV. Verifies RUL-msg_81_battery_millivolts, RUL-msg_81_battery_percent, RUL-msg_81_battery_drain.
    @Test fun batteryFromWant() {
        assertNull(X1Battery.of(byteArrayOf(0x81.toByte(), 0, 1))) // no battery told
        val b = X1Battery.of(byteArrayOf(0x81.toByte(), 0, 1, 0x50, 0x0F, 62, 8, 0xAA.toByte(), 0))!! // 3920 mV, 62 %, drain learnt, 1.70 %/h
        assertEquals(X1Battery(3920, 62, 8, 170), b)
        assertFalse(b.plugged || b.charging || b.percentKnown)
        assertEquals(36, b.hoursLeft) // 62 / 1.7: to the switch-off
        assertEquals(4, X1Battery(3500, 8, 0, 170).hoursLeft)
        assertEquals(0, X1Battery(3300, 0, 0, 170).hoursLeft)
        assertEquals(0, X1Battery(3300, 50, 0, 0).hoursLeft) // no drain: nothing claimed
    }

    // TST-battery_chip_and_warning_words: The chip's words begin with the percent as told, 62 %. Verifies RUL-app_chip_percent, RUL-app_chip_hours, RUL-app_chip_when_read, RUL-app_chip_on_cable, RUL-app_warning_in_words.
    @Test fun batteryWords() {
        val at = now - 3_600_000
        val when_ = Format.mid(at, now)
        assertEquals("62 % · about 36 h of logging · $when_", X1Battery.chip(X1Battery(3920, 62, 8, 170), at, now))
        assertEquals("62 % · ~36 h of logging, estimate · $when_", X1Battery.chip(X1Battery(3920, 62, 0, 170), at, now))
        assertEquals("~62 % · charging · $when_", X1Battery.chip(X1Battery(3920, 62, 3, 170), at, now))
        assertEquals("62 % · charging · $when_", X1Battery.chip(X1Battery(3920, 62, 7, 170), at, now))
        assertEquals("~62 %", X1Battery(3920, 62, 3, 170).percentWords); assertEquals("62 %", X1Battery(3920, 62, 0, 170).percentWords)
        assertEquals("100 % · charged · $when_", X1Battery.chip(X1Battery(4290, 100, 1, 170), at, now))
        // the warning: under 12 h left to the switch-off, off the cable, read within a day
        assertNull(X1Battery.warning(X1Battery(3920, 21, 8, 170), null, at, now)) // 12 h
        assertEquals("Charge the X1: about 11 h of logging left (20 % $when_)", X1Battery.warning(X1Battery(3700, 20, 8, 170), null, at, now))
        assertEquals("Charge the X1: empty (1 % $when_)", X1Battery.warning(X1Battery(3350, 1, 8, 170), null, at, now))
        assertNull(X1Battery.warning(X1Battery(3700, 20, 3, 170), null, at, now))                       // charging
        assertNull(X1Battery.warning(X1Battery(3700, 20, 8, 170), null, now - 86_400_000, now))         // a day old
    }

    // The warning goes by the battery card's hours: counted down while logging, held still when off.
    // TST-warning_follows_the_card: 14 h read 10 h ago warn of 4 h while logging, as the card has it, and do not warn when off. Verifies RUL-app_warning_by_card_hours.
    @Test fun theWarningFollowsTheCard() {
        val at = now - 10 * 3_600_000; val when_ = Format.mid(at, now)
        val on = X1Battery(3700, 24, 8 or 16, 170); val off = on.copy(flags = 8) // 14 h
        assertNull(X1Battery.warning(on, null, at, at))
        assertEquals("Charge the X1: about 4 h of logging left (24 % $when_)", X1Battery.warning(on, null, at, now))
        assertEquals(4, (Off.now(on, null, at, now) as BatteryNow.Left).hours)
        assertNull(X1Battery.warning(off, null, at, now))
        val switchedOff = X1Charge(X1Charge.CAUSE_SWITCH_OFF, 52, 0, 84, 180, 0, 255, 0, 65535)
        assertNull(X1Battery.warning(on, switchedOff, at, now)); assertNull(X1Battery.warning(on.copy(flags = 1 or 16), null, at, now))
        assertEquals("Charge the X1: about 11 h of logging left at −10 °C today (24 % $when_)", X1Battery.warning(off, null, at, now, -10)) // held, by the cold's
        assertEquals("Charge the X1: about 3 h of logging left at −10 °C today (24 % $when_)", X1Battery.warning(on, null, at, now, -10))
        assertEquals(3, (Off.now(on, null, at, now, -10) as BatteryNow.Left).coldHours)
    }
}
