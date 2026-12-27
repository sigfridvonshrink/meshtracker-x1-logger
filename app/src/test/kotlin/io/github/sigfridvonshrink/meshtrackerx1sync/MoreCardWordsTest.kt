// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.ZoneId
import java.time.ZonedDateTime
import java.util.Locale

// Words of the battery card, of its warning and of the sync log, as they are made apart from the screen.
class MoreCardWordsTest {
    // TST-day_headings: The opened sync log's day headings are Today, Yesterday, the weekday up to 6 days back, and with its date the day 7 days back (the tap on the title and the lines shown are seen on the phone only). Verifies RUL-app_synclog_opens.
    @Test fun dayHeadings() {
        val paris = ZoneId.of("Europe/Paris"); val kept = Locale.getDefault()
        fun at(day: Int, h: Int, m: Int = 0) = ZonedDateTime.of(2025, 12, day, h, m, 0, 0, paris).toInstant().toEpochMilli()
        fun heading(day: Int, h: Int, m: Int = 0) = Format.dayHeading(at(day, h, m), at(19, 22), paris) // now a Friday, 22:00
        try {
            Locale.setDefault(Locale.ENGLISH)
            assertEquals("Today", heading(19, 21)); assertEquals("Today", heading(19, 0))
            assertEquals("Yesterday", heading(18, 23, 59)); assertEquals("Yesterday", heading(18, 0))
            assertEquals("Wednesday", heading(17, 23, 59)); assertEquals("Saturday", heading(13, 0))
            assertEquals("Friday 12 Dec", heading(12, 23)) // today's weekday, a week back
        } finally {
            Locale.setDefault(kept)
        }
    }

    // TST-warning_says_about: With the drain not learnt the chip has "~" before the hours and the warning says "about", with no "~". Verifies RUL-app_estimate_tilde.
    @Test fun theWarningSaysAbout() {
        val now = 1_798_000_000_000L; val at = now - 3_600_000; val b = X1Battery(3700, 20, 0, 170)
        assertFalse(b.drainLearnt)
        val w = X1Battery.warning(b, null, at, now)!!
        assertTrue(w, w.startsWith("Charge the X1: about 11 h of logging left (20 % ")); assertFalse(w, "~" in w)
        assertTrue(X1Battery.chip(b, at, now).startsWith("20 % · ~11 h of logging, estimate · "))
    }

    // A new X1's curve with some of its steps never crossed.
    private fun table(vararg gaps: Int, top: Boolean = true) =
        BatteryTable(Curve.fresh, BooleanArray(Curve.fresh.steps.size) { it !in gaps }, top, 0, false, 0, false)
    private fun lines(t: BatteryTable) = TableWords.lines(t, 0, emptySet(), false)

    // TST-health_partly_estimated: The health's line ends in "partly estimated" when a step or the top was never measured, and does not when all were. Verifies RUL-app_health_partly_estimated.
    @Test fun partlyEstimated() {
        val whole = "Health: about 100 % of a new cell's 1100 mAh" // 53.7 h at 20.4 mA
        assertEquals(whole, lines(table())[0])
        for (t in listOf(table(0), table(50), table(top = false))) assertEquals("$whole, partly estimated", lines(t)[0])
    }

    // TST-voltages_still_estimated: Of six ranges estimated the line names the first four and says 2 more, of four it names all, and with none there is no line. Verifies RUL-app_health_voltages_estimated.
    @Test fun voltagesStillEstimated() {
        fun line(t: BatteryTable) = lines(t).filter { it.startsWith("Estimated") }
        val four = "Estimated: 3.30–3.31 V, 3.40–3.41 V, 3.50–3.51 V, 3.60–3.61 V"
        assertEquals(listOf("$four and 2 more"), line(table(0, 10, 20, 30, 40, top = false))) // the fifth step and the top
        assertEquals(listOf("$four and 1 more"), line(table(0, 10, 20, 30, 40)))
        assertEquals(listOf(four), line(table(0, 10, 20, 30)))
        assertEquals(listOf("Estimated: 3.30–3.33 V"), line(table(0, 1, 2))) // steps side by side are one range
        assertEquals(emptyList<String>(), line(table()))
    }

    // TST-dial_with_no_files: With no file held the dial has no ring, no place name and no hand, and no first stop. Verifies RUL-app_dial_no_files.
    @Test fun dialWithNoFiles() {
        assertTrue(Dial.rings(emptyList(), 1_000_000L).isEmpty())
        assertEquals(emptyList<String>(), Dial.places(0))
        assertNull(Dial.nowDeg(emptyList(), 1_000_000L))
        assertNull(Dial.firstStop(emptyList()))
        assertEquals(listOf("Ring"), Dial.places(1))
    }

    // TST-nag_unticked_says_which_charge: Unticked, the line under the nag's checkbox names this charge on the cable and the next one off it, and says when the box comes back; ticked, there is no line. Verifies RUL-app_nag_unticked_line.
    @Test fun theNagUntickedSaysWhichCharge() {
        assertNull(Words.nagOff(nagOn = true, onCable = true)); assertNull(Words.nagOff(nagOn = true, onCable = false))
        assertEquals("Off for this charge. It ticks itself again when the X1 is full or unplugged.", Words.nagOff(nagOn = false, onCable = true))
        assertEquals("Off for the next charge. It ticks itself again when that charge ends.", Words.nagOff(nagOn = false, onCable = false))
    }

    // TST-card_synced_with_no_files: After a sync that worked with no orbit file on the X1 the card says there are none and why, not "Not synced yet"; before any sync it says to sync. Verifies RUL-app_dial_synced_no_files, RUL-app_dial_no_files.
    @Test fun syncedWithNoFiles() {
        assertEquals("Not synced yet", Words.orbitsTitle(null, 0, 0))
        assertEquals("Double-click the X1 near the phone to sync", Words.orbitsText(null, 0, 0, 1_000))
        assertEquals("No orbits on the X1", Words.orbitsTitle(null, 0, 5_000))
        assertTrue(Words.orbitsText(null, 0, 5_000, 6_000).startsWith("The phone had none to give"))
        assertEquals("Orbits fresh", Words.orbitsTitle(100_000_000, 99_000_000, 5_000))
        assertEquals("Orbits running out", Words.orbitsTitle(100_000_000, 3_600_000, 5_000))
        assertEquals("Orbits run out", Words.orbitsTitle(100_000_000, 0, 5_000))
    }

    // TST-dates_are_the_day_here: A UTC second late in the evening is the next day east of Greenwich and the same day west of it. Verifies RUL-app_dates_local.
    @Test fun datesAreTheDayHere() {
        val utc = 1_798_414_200L // 2026-12-27 23:30 UTC
        assertEquals(java.time.LocalDate.of(2026, 12, 28), Format.localDay(utc, ZoneId.of("Europe/Paris")))
        assertEquals(java.time.LocalDate.of(2026, 12, 27), Format.localDay(utc, ZoneId.of("America/Los_Angeles")))
        assertEquals(java.time.LocalDate.of(2026, 12, 27), Format.localDay(utc, ZoneId.of("UTC")))
    }
}
