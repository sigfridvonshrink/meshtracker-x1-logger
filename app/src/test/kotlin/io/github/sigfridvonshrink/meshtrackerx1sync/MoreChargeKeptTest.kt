// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Test

// A charge's words with parts left out, its flags bit by bit, and how long the drain's days are kept.
class MoreChargeKeptTest {
    private val t0 = 1_798_000_000_000L

    // TST-chargekept_summary_parts: Under a charge's line the rate, the time past 80 % and the cycles each stand only when there are any. Verifies RUL-app_synclog_charge_opens.
    @Test fun theLineUnderACharge() {
        val r = ChargeRecord(t0, 52, 81, 89, 5, true)
        assertEquals("52 → 81 % in 1 h 29 · 3.1 min/% · 5 min past 80 % · +0.29 cycles", Charge.summary(r, withRate = true))
        assertEquals("80 → 80 % in 10 min", Charge.summary(ChargeRecord(t0, 80, 80, 10, 0, false), withRate = true)) // no gain, so no rate
        assertEquals("80 → 80 % in 10 min · 7 min past 80 %", Charge.summary(ChargeRecord(t0, 80, 80, 10, 7, false), withRate = true))
        assertEquals("52 → 81 % in 1 h 29 · 3.1 min/% · +0.29 cycles", Charge.summary(r.copy(minutesPast80 = 0), withRate = true))
        assertEquals("52 → 81 % in 1 h 29 · 3.1 min/% · 5 min past 80 %", Charge.summary(r.copy(counted = false), withRate = true))
    }

    // TST-chargekept_unplugged_words: The unplugging's title gives the percent and the hours of logging, "empty" under an hour, and its text leaves out the time past 80 % and the cycles when there are none; when none is given only a phone shows. Verifies RUL-app_note_unplugged.
    @Test fun theUnpluggingsWords() {
        val r = ChargeRecord(t0, 52, 81, 89, 5, true)
        assertEquals("X1 unplugged at 81 % · about 49 h of logging", Charge.unplugTitle(r, 164))
        assertEquals("52 → 81 % in 1 h 29 · 5 min past 80 % · +0.29 cycles", Charge.summary(r, withRate = false))
        val low = ChargeRecord(t0, 0, 1, 3, 0, false)
        assertEquals("X1 unplugged at 1 % · empty", Charge.unplugTitle(low, 170))
        assertEquals("X1 unplugged at 2 % · about 1 h of logging", Charge.unplugTitle(low.copy(end = 2), 170))
        assertEquals("0 → 1 % in 3 min", Charge.summary(low, withRate = false))
    }

    // TST-chargekept_flag_bits: Each of the six bits of the charge's flags in 81, set alone, is read as its own meaning and no other. Verifies RUL-msg_81_charge_flags.
    @Test fun theFlagsBitByBit() {
        fun read(flags: Int): List<Boolean> {
            val c = X1Charge.of(ByteArray(X1Charge.LENGTH).also { it[0] = 0x81.toByte(); it[11] = flags.toByte() })!!
            return listOf(c.beforeEstimate, c.curveFromApp, c.lastEndEstimate, c.naggingAloud, c.nagOff, c.lastCounted)
        }
        for (bit in 0..5) assertEquals("bit $bit", List(6) { it == bit }, read(1 shl bit))
        assertEquals(List(6) { false }, read(0)); assertEquals(List(6) { true }, read(0x3F))
    }

    // TST-chargekept_drain_two_years: A day's drain is still kept 729 days later and is gone at 730. Verifies RUL-app_drain_days_two_years.
    @Test fun theDrainsDaysTwoYears() {
        val d = Charge.addDrain(emptyList(), 10, 164)
        assertEquals(listOf(DrainDay(10, 164), DrainDay(739, 150)), Charge.addDrain(d, 739, 150))
        assertEquals(listOf(DrainDay(740, 150)), Charge.addDrain(d, 740, 150))
    }

    // TST-charge_over_off_the_cable: A push off the cable ends the charge the phone held as under way, so a nag unticked afterwards, for the next charge, is not ticked again by the next push off the cable; unticked during that charge, it was. Verifies RUL-app_charge_over_off_cable, RUL-app_nag_ticks_itself.
    @Test fun aChargeIsOverOffTheCable() {
        val plug = t0; val held = ChargeState(plug, plug + 3_600_000)
        val offCable = X1Battery(3900, 70, 8, 170) // not plugged, the logger off
        val told = X1Charge(X1Charge.CAUSE_BUTTON, 255, 0, 0, 180, 0, 255, 0, 65535) // no last charge told: its unplugging was missed
        // unticked during the charge: the push off the cable ticks it again, and ends the charge
        assertEquals(true, Charge.reticks(false, plug + 60_000, offCable, told, plug + 7_200_000, held.plugMillis))
        val after = ChargeFlow.afterPush(held, offCable)
        assertEquals(ChargeState(), after)
        // unticked a day later for the next charge: with the charge ended it stays unticked; with the old state kept it would not
        val later = plug + 86_400_000
        assertEquals(false, Charge.reticks(false, later, offCable, told, later + 60_000, after.plugMillis))
        assertEquals(true, Charge.reticks(false, later, offCable, told, later + 60_000, held.plugMillis))
        // on the cable the charge stays under way
        assertEquals(held, ChargeFlow.afterPush(held, X1Battery(3900, 55, 1 or 2, 179)))
    }
}
