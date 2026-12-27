// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test

// The battery table worked out from the log, and the charge lost while off: what LearningTest leaves out.
class MoreTableTest {
    private val t0 = 1_798_000_000L
    private val day = 86_400L

    private fun boot(n: Long, utc: Long = 0) = BattLine(BattLine.BOOT, n, utc)
    private fun on(s: Long, mv: Int) = BattLine(BattLine.READING, s, 0, mv, 200, logger = true)
    private fun off(s: Long, mv: Int) = BattLine(BattLine.READING, s, 0, mv)
    private fun cable(s: Long, mv: Int, charging: Boolean) = BattLine(BattLine.READING, s, 0, mv, plugged = true, charging = charging)
    // The lines at positions from 0; from the line `jumpAt` on, 500 further.
    private fun segment(l: List<BattLine>, jumpAt: Int = l.size) = Segment.of(1, LongArray(l.size) { if (it < jumpAt) it.toLong() else it + 500L }, l.map { it.bytes() }.fold(ByteArray(0)) { a, b -> a + b })

    // A made-up cell: from 4.30 V a straight fall to 3.60 V at nine tenths of its `total` hours, then a knee to 3.30 V.
    private fun volt(h: Double, total: Double): Int { val f = 1 - h / total; return (if (f > 0.1) 3600 + (f - 0.1) / 0.9 * 700 else 3300 + f / 0.1 * 300).toInt() }
    // The hours of logging from full to a voltage above the knee.
    private fun hoursTo(mv: Int, total: Double) = (4300 - mv) / 700.0 * 0.9 * total

    // Logging from `from` to `to` hours of the cell: a line at each 10 mV, the first 30 min 30 mV high.
    private fun run(start: Long, from: Double, to: Double, total: Double): List<BattLine> {
        val out = mutableListOf<BattLine>()
        var last = 99_999
        for (s in 0..((to - from) * 3600).toLong() step 10) {
            val v = volt(from + s / 3600.0, total) + if (s < 1800) 30 else 0
            if (last - v >= 10) { out += on(start + s, v); last = v }
        }
        return out
    }
    private fun full(total: Double, utc: Long = t0) = listOf(boot(1, utc), cable(0, 4343, false)) + run(10, 0.0, total, total).let { it + off(it.last().a + 10, 3295) }
    // A day's use, from 80 to 40 % of the cell's hours: 0.4 of `total` hours.
    private fun daily(total: Double, utc: Long) = listOf(boot(2, utc), cable(0, 4100, true)) + run(10, total * 0.2, total * 0.6, total)
    private fun table(vararg l: List<BattLine>) = Learning.facts(listOf(segment(l.toList().flatten()))).table!!

    // The hours from 4.00 to 3.84 V, which a day's use crosses too, as those of a cell of so many hours in all.
    private fun mid(t: BatteryTable) = t.curve.left(70) - t.curve.left(54)
    private val mid60 = mid(table(full(60.0)))
    private fun middle(expected: Double, t: BatteryTable) = assertEquals(expected, 60 * mid(t) / mid60, 0.7)

    // TST-while_off_gap_and_two_years: A switch-off and the next switch-on with a gap between them give nothing, and of two pairs the one that ended over two years before the newest is left out. Verifies RUL-app_while_off_reckoned.
    @Test fun whileOffNotAcrossAGapAndTwoYearsAlone() {
        val c = Curve.fresh
        val one = listOf(boot(1, t0), on(10, 3790), off(3600, 3790), off(3660, 3800), boot(2, t0 + 20 * day), off(1, 3790), on(1, 3790), on(60, 3780))
        assertEquals(1, Learning.off(listOf(segment(one)), c).times)
        for (jump in 4..6) { // before the next start's boot line, after it, and before the switch-on itself
            val o = Learning.off(listOf(segment(one, jump)), c)
            assertEquals("$jump", 0, o.times); assertEquals(0.0, o.lost, 0.0); assertEquals(0.0, o.days, 0.0)
        }
        // a second pair, ten days off, that ends on the day `end`
        fun two(end: Long) = Learning.off(listOf(segment(one + listOf(boot(3, t0 + (end - 10) * day), on(10, 3790), off(3660, 3800), boot(4, t0 + end * day), off(1, 3770), on(1, 3770)))), c)
        val first = c.percent(3800) - c.percent(3790)
        val second = c.percent(3800) - c.percent(3770)
        val both = two(20 + 729)
        assertEquals(2, both.times); assertEquals(first + second, both.lost, 1e-9); assertEquals(30.0, both.days, 0.1)
        val newer = two(20 + 731)
        assertEquals(1, newer.times); assertEquals(second, newer.lost, 1e-9); assertEquals(10.0, newer.days, 0.05)
    }

    // TST-crossing_dated_by_discharge_end: Within the 90 days a crossing counts by the end of its discharge, not by when it was crossed or its discharge began, and an undated discharge by the date of the one before it or of the first dated. Verifies RUL-app_table_crossing_dated.
    @Test fun aCrossingIsDatedByItsDischargesEnd() {
        // the run ends on day 2.5 and the day's use on day 92.1; the run began, and crossed the middle, over 90 days before that
        middle((60 + 66) / 2.0, table(full(60.0), daily(66.0, t0 + 91 * day)))
        middle(66.0, table(full(60.0), daily(66.0, t0 + 93 * day))) // its end too
        // undated, after a dated one: as that one, so the run of 100 days before is out
        middle((50 + 54) / 2.0, table(full(60.0), daily(50.0, t0 + 100 * day), daily(54.0, 0)))
        // the first ones undated: as the first dated, so in with it and out with it
        middle((66 + 54) / 2.0, table(daily(66.0, 0), daily(54.0, t0)))
        middle(48.0, table(daily(66.0, 0), daily(54.0, t0), daily(48.0, t0 + 100 * day)))
    }

    // TST-table_top_of_newest_from_full: Of two runs from full the newest gives the table's top, its first settled voltage down to a 10 mV step. Verifies RUL-app_table_top.
    @Test fun theNewestRunFromFullGivesTheTop() {
        // after the half hour of settling the cell of 60 h is at 4293 mV and that of 20 h at 4280
        assertEquals(4293, volt(0.5, 60.0)); assertEquals(4280, volt(0.5, 20.0))
        assertEquals(4280, table(full(60.0), full(20.0, t0 + 5 * day)).curve.top)
        assertEquals(4290, table(full(20.0), full(60.0, t0 + 5 * day)).curve.top)
    }

    // TST-table_full_to_top_like_a_step: The hours from full to the top are the average of the runs' within 90 days, and an older run's are left out. Verifies RUL-app_table_full_to_top.
    @Test fun theHoursFromFullToTheTopAreAStep() {
        val long = hoursTo(4280, 60.0) // 1.54
        val short = hoursTo(4280, 20.0) // 0.51
        assertEquals((long + short) / 2, table(full(60.0), full(20.0, t0 + 5 * day)).curve.head, 0.08)
        assertEquals(short, table(full(60.0), full(20.0, t0 + 100 * day)).curve.head, 0.03)
    }

    // TST-table_older_not_scaled_on_little: The steps with only older crossings stay exactly as they were while the steps crossed since held under a tenth of a new X1's hours, and are scaled once these hold more. Verifies RUL-app_table_older_scaled.
    @Test fun olderStepsAreNotScaledByLittle() {
        val was = table(full(60.0)).curve
        // 100 days on, the cell gives 48 h: used from its hour 20 for so many hours
        fun since(hours: Double) = table(full(60.0), listOf(boot(2, t0 + 100 * day), cable(0, 4100, true)) + run(10, 20.0, 20 + hours, 48.0)).curve
        val little = since(4.0)
        assertTrue(little.total < was.total - 0.5) // what was crossed is the newer's
        assertEquals(was.left(20), little.left(20), 0.0)
        assertEquals(48.0 / 60 * was.left(20), since(10.0).left(20), 0.02 * was.left(20))
    }

    // TST-table_no_limit_on_hours: A cell of 5 h and one of 200 h give tables of those hours and their drains, whole in the message and sent to the X1. Verifies RUL-table_no_limits.
    @Test fun noLimitOnTheHoursOrTheDrain() {
        for ((hours, drain) in listOf(5.0 to 2000, 200.0 to 50)) {
            val t = table(full(hours))
            assertEquals(hours, t.curve.total, 0.02 * hours)
            assertEquals(drain.toDouble(), t.curve.drainHundredths.toDouble(), 0.02 * drain)
            val m = TableChoice.toSend(t, 0, emptySet(), false)
            assertNotNull(m)
            assertEquals(t.curve.drainHundredths, (m!![2].toInt() and 0xff) or ((m[3].toInt() and 0xff) shl 8))
        }
    }

    // TST-full_run_not_over_a_cable: From full to the switch-off is a full run in one go, and none when the cable was in between. Verifies RUL-app_full_run.
    @Test fun aCableBetweenIsNoFullRun() {
        fun halves(between: List<BattLine>): BatteryTable {
            val half = 10 + 30 * 3600L
            val rest = run(half + 600, 30.0, 60.0, 60.0)
            return table(listOf(boot(1, t0), cable(0, 4343, false)) + run(10, 0.0, 30.0, 60.0) + between + rest + off(rest.last().a + 10, 3295))
        }
        assertTrue(halves(emptyList()).fullRun)
        val t = halves(listOf(cable(10 + 30 * 3600L + 300, 4000, true)))
        assertFalse(t.fullRun); assertFalse(t.fresh); assertEquals(0L, t.fullRunUtc)
    }
}
