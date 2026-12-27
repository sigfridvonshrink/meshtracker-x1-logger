// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNull
import org.junit.Test

// The charging curve from the log: what ChargingCurveTest leaves out. The table is 1 % every 10 mV, 3.30 V 0 %, 4.30 V 100 %.
class MoreChargingCurveTest {
    private val table = Curve(DoubleArray(100) { 0.5 }, 0.0)
    private val s = ChargingLearning.seedSteps
    private val t0 = 1_798_000_000L
    private val day = 86_400L
    private fun mv(percent: Int) = 3300 + 10 * percent

    private fun boot(n: Long, utc: Long = 0) = BattLine(BattLine.BOOT, n, utc)
    private fun off(s: Long, mv: Int, rest: Boolean = false) = BattLine(BattLine.READING, s, 0, mv, rest = rest)
    private fun on(s: Long, mv: Int) = BattLine(BattLine.READING, s, 0, mv, logger = true)
    private fun busy(s: Long, mv: Int) = BattLine(BattLine.READING, s, 0, mv, plugged = true, charging = true)
    private fun idle(s: Long, mv: Int) = BattLine(BattLine.READING, s, 0, mv, plugged = true)
    private fun segments(l: List<BattLine>) = listOf(Segment.of(1, LongArray(l.size) { it.toLong() }, l.map { it.bytes() }.fold(ByteArray(0)) { a, b -> a + b }))
    // The one charge of a plug after a reading of `before` mV off the cable.
    private fun charge(before: Int, vararg l: BattLine) = ChargingLearning.charges(segments(listOf(boot(1), off(1, before), boot(2, t0)) + l)).single()

    // The seed's seconds from one even percent to another; a charge between them in so many seconds, on a day.
    private fun seedTime(from: Int, to: Int) = (from / 2 until to / 2).sumOf { s[it] }
    private fun charge(from: Int, to: Int, seconds: Double, onDay: Int) = CableCharge(mv(from), mv(to), Math.round(seconds), emptyList(), t0 + onDay * day)

    // TST-curve_again_with_another_table: With a second run in the log that changes the table, the same charge gives the curve on the new table's percents and not the one on the old. Verifies RUL-log_curve_again_with_table.
    @Test fun anotherTableAnotherCurve() {
        // from 4.29 V to the switch-off, 5 mV every 18 min; below 3.80 V `slow` times as long
        fun run(n: Long, utc: Long, slow: Int): List<BattLine> {
            var at = 10L
            val l = (0..200).map { k -> val v = 4290 - 5 * k; on(at, v).also { at += 1080L * if (v <= 3800) slow else 1 } }
            return listOf(boot(n, utc), idle(0, 4343)) + l + off(l.last().a + 10, 3290)
        }
        val charge = listOf(boot(2), off(1, mv(20)), boot(3, t0 + 5 * day), busy(0, 3600), busy(4000, 3850), off(8000, 3940), off(8060, mv(60), rest = true))
        val one = segments(run(1, t0, 1) + charge)
        val two = segments(run(1, t0, 1) + charge + run(4, t0 + 7 * day, 2))
        val f1 = Learning.facts(one)
        val f2 = Learning.facts(two)
        val c = ChargingLearning.charges(two)
        assertEquals(1, c.size); assertEquals(mv(20) to mv(60), c[0].startMv to c[0].endMv)
        val old = f1.table!!.curve
        val new = f2.table!!.curve
        assertEquals(ChargingLearning.curve(c, old).text(), f1.charging!!.text())
        assertEquals(ChargingLearning.curve(c, new).text(), f2.charging!!.text())
        assertNotEquals(ChargingLearning.curve(c, old).text(), f2.charging.text())
    }

    // TST-curve_done_only_after_busy: The charger idle above 4.25 V before it was busy ends nothing, and after it was busy it is done at 4251 mV but not at 4250. Verifies RUL-log_curve_done_mark.
    @Test fun doneIsAfterBusyAndAbove4250() {
        val c = charge(4000, idle(0, 4300), busy(10, 4100), busy(3010, 4200), off(3100, 4180), off(3160, 4150, rest = true))
        assertEquals(4150, c.endMv); assertEquals(3090L, c.busy)
        fun idleAt(mv: Int) = charge(4000, busy(0, 4100), idle(3000, mv), off(4000, 4220), off(4060, 4200, rest = true))
        assertEquals(4200, idleAt(4250).endMv)
        assertNull(idleAt(4251).endMv) // done: 100 %
    }

    // TST-curve_no_voltage_while_idle: A charge's voltages are those read with the charger busy, without the one read in a pause between them. Verifies RUL-log_curve_busy_voltages.
    @Test fun voltagesOnlyWhileBusy() {
        val c = charge(4100, busy(0, 4200), busy(3000, 4300), idle(4000, 4100), busy(5000, 4310), off(7000, 4250), off(7060, 4200, rest = true))
        assertEquals(listOf(3000L to 4300, 4000L to 4310), c.volts)
    }

    // TST-curve_laid_on_curve_as_it_stood: A charge over two parts that earlier charges stretched unequally is measured against the curve they left and not against the seed. Verifies RUL-log_curve_stretch_of_charge.
    @Test fun laidOnTheCurveAsItStood() {
        val a = seedTime(20, 40)
        val b = 2 * seedTime(40, 60)
        val c = ChargingLearning.curve(listOf(charge(20, 40, a, 0), charge(40, 60, b, 1), charge(20, 60, 1.5 * (a + b), 2)), table)
        for (k in 10..19) assertEquals("$k", (1 + 1.5) / 2 * s[k], c.steps[k], 0.2)
        for (k in 20..29) assertEquals("$k", (2 + 2 * 1.5) / 2 * s[k], c.steps[k], 0.2)
    }

    // TST-curve_90_days_from_one_that_teaches: The 90 days run back from the newest charge that teaches, so a later one that gained under 5 % puts no older charge out. Verifies RUL-log_curve_average_of_10.
    @Test fun theDaysRunFromOneThatTeaches() {
        // each charge at one voltage of the cable from end to end, between the seed's on either side, so that nothing is levelled
        fun CableCharge.at(mv: Int) = CableCharge(startMv, endMv, busy, listOf(0L to mv, busy to mv), utc)
        fun curve(last: Int) = ChargingLearning.curve(listOf(charge(20, 60, 2 * seedTime(20, 60), 0).at(4180), charge(20, 60, seedTime(20, 60), 5).at(4240), charge(20, last, seedTime(20, last), 100).at(4200)), table)
        // 4 %: it teaches nothing, and both the others count, in the times and in the voltages
        val both = curve(24)
        assertEquals(1.5 * s[20], both.steps[20], 0.2); assertEquals("the voltage at 40 %", (4180 + 4240) / 2.0, both.volts[20]!!, 0.01)
        // 6 %: both are over 90 days before it, and the latest alone counts
        val latest = curve(26)
        assertEquals(1.0 * s[20], latest.steps[20], 0.2); assertEquals("the voltage at 40 %", 4240.0, latest.volts[20]!!, 0.01)
    }

    // The facts with no charge in the log: the seed on this table.
    private val seeded = BatteryFacts(BatteryTable(table, BooleanArray(100) { true }, true, 0, false, 0, false), emptyList(), BatteryFacts.NONE.off, ChargingLearning.curve(emptyList(), table))

    // TST-curve_seed_goes_too: With no charge in the log the seed's curve is sent to an X1 on the app's table that tells no curve. Verifies RUL-log_curve_seed_sent.
    @Test fun theSeedIsSent() {
        assertArrayEquals(seeded.charging!!.message(), CurveChoice.toSend(seeded, 0, TableChoice.crcOf(seeded.table!!.message)))
    }

    // TST-curve_tilde_on_time_alone: On the battery card the seed's curve has a tilde before its time and none before its millivolts. Verifies RUL-log_curve_shown_estimate.
    @Test fun theTimeAloneIsMarked() {
        assertEquals("Charging from empty to full: ~3 h 08 · above the table at 50 %: 420 mV", CurveWords.line(seeded, 0))
    }
}
