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

// TST-charging_curve_from_log: The charging curve worked out from the log. Verifies RUL-log_curve_passed_stretch, RUL-log_curve_average_of_10, RUL-log_curve_above_table.
// The charging curve (RUL-log_curve_passed_stretch, RUL-log_curve_average_of_10, RUL-log_curve_above_table), on a table of 1 % every 10 mV: 3.30 V 0 %, 4.30 V 100 %, a drain of 2 % an hour.
class ChargingCurveTest {
    private val table = Curve(DoubleArray(100) { 0.5 }, 0.0)
    private val seed = 306.0 // a straight curve's stretch
    private val s = ChargingLearning.seedSteps
    private val none = List<Double?>(51) { null } // no voltages to start from, so that a charge's own are seen
    private fun sec(p: Double): Double { val k = (p / 2).toInt().coerceAtMost(49); return s.take(k).sum() + s[k] * (p / 2 - k) } // the seed's seconds from empty
    private fun sec(p: Int) = sec(p.toDouble())
    private val t0 = 1_798_000_000L
    private val day = 86_400L
    private fun mv(percent: Int) = 3300 + 10 * percent

    private fun boot(n: Long, utc: Long = 0) = BattLine(BattLine.BOOT, n, utc)
    private fun off(s: Long, mv: Int, rest: Boolean = false) = BattLine(BattLine.READING, s, 0, mv, rest = rest)
    private fun on(s: Long, mv: Int) = BattLine(BattLine.READING, s, 0, mv, logger = true)
    private fun cable(s: Long, mv: Int, charging: Boolean = true, logger: Boolean = false) = BattLine(BattLine.READING, s, 0, mv, plugged = true, charging = charging, logger = logger)
    private fun segment(l: List<BattLine>) = Segment.of(1, LongArray(l.size) { it.toLong() }, l.map { it.bytes() }.fold(ByteArray(0)) { a, b -> a + b })
    private fun charges(l: List<BattLine>) = ChargingLearning.charges(listOf(segment(l)))
    private fun curve(vararg l: List<BattLine>) = ChargingLearning.curve(charges(l.toList().flatten()), table, none)

    // From one percent to another in so many seconds, the X1 off: the plug wakes it, a reading a minute after ends it. `lift`: the cable's above the table's.
    private fun charge(from: Int, to: Int, seconds: Long, utc: Long = t0, lift: Int = 100) =
        listOf(boot(1), off(1, mv(from)), boot(2, utc), cable(0, mv(from) + lift)) +
            (from + 1 until to).map { cable(Math.round(seconds * (sec(it) - sec(from)) / (sec(to) - sec(from))), mv(it) + lift) } + listOf(off(seconds, mv(to) + 40), off(seconds + 60, mv(to), rest = true))
    private fun seedTime(from: Int, to: Int, times: Double = 1.0) = Math.round((sec(to) - sec(from)) * times)

    @Test fun theSeed() {
        val c = ChargingLearning.curve(emptyList(), table) // a new X1's, metered
        assertArrayEquals(s, c.steps, 0.0); assertEquals(ChargingLearning.seedVolts, c.volts); assertTrue(c.estimated); assertTrue(c.fits(table)); assertEquals(420, c.aboveAtHalf(table))
        assertEquals(11_270, c.seconds().last()); assertEquals(3797, c.seconds()[25]); assertNull(c.volts[0]); assertEquals(4380.0, c.volts[50]!!, 0.0)
        assertEquals(ChargingLearning.seedVolts, ChargingLearning.levelled(ChargingLearning.seedVolts))
    }

    // Where no charge gave a voltage the seed's stands; a stretch never passed is as much slower as the passed ones, but for the flat end.
    // TST-seed_around_a_charge: After a charge 1.1 times as long from 20 to 60 % the stretches from 76 % up are still the seed's own seconds. Verifies RUL-log_curve_never_passed_top, RUL-log_curve_voltage_of_seed.
    @Test fun theSeedAroundACharge() {
        val volts = (22..60 step 2).map { p -> Math.round((sec(p) - sec(20)) * 1.1) to ChargingLearning.seedVolts[p / 2]!!.toInt() + 5 }
        val c = ChargingLearning.curve(listOf(CableCharge(mv(20), mv(60), seedTime(20, 60, 1.1), volts, t0)), table)
        for (k in 1..10) assertEquals("$k", ChargingLearning.seedVolts[k]!!, c.volts[k]!!, 1e-9); for (k in 11..29) assertEquals("$k", ChargingLearning.seedVolts[k]!! + 5, c.volts[k]!!, 0.5); assertEquals(4380.0, c.volts[50]!!, 1e-9)
        for (k in 0 until 50) assertEquals("$k", if (k < 38) 1.1 * s[k] else s[k], c.steps[k], 0.2); assertTrue(c.estimated); assertTrue(c.fits(table))
    }

    @Test fun theTablesVoltageOfAPercent() {
        for (p in listOf(0.0, 0.5, 33.3, 50.0, 99.0, 100.0)) assertEquals(3300 + 10 * p, table.mvAt(p), 1e-6)
        for (mv in 3300..4289) assertEquals("$mv", mv.toDouble(), Curve.fresh.mvAt(Curve.fresh.percent(mv)), 1e-6)
        assertEquals(3310.0, Curve(DoubleArray(1) { 0.98 }, 0.02).mvAt(100.0), 1e-9) // above the top, the top
    }

    // TST-slower_charge_lengthens_what_it_passed: A charge from 20 to 60 % passes exactly the stretches 10 to 29 of 50, which are 2 % each. Verifies RUL-log_curve_point_every_2, RUL-log_curve_voltages_laid.
    @Test fun aSlowerChargeLengthensWhatItPassed() {
        val c = curve(charge(20, 60, seedTime(20, 60, 1.2)))
        for (k in 0 until 50) assertEquals("$k", if (k < 38) 1.2 * s[k] else s[k], c.steps[k], 0.2)
        assertEquals((10..29).toList(), (0 until 50).filter { c.passed[it] })
        // its voltages: 100 mV above the table at every point from 120 s on, the last one held to the end
        assertNull(c.volts[9]); assertNull(c.volts[10]); assertNull(c.volts[31]); for (k in 11..29) assertEquals("$k", mv(2 * k) + 100.0, c.volts[k]!!, 0.2)
        assertEquals(mv(59) + 100.0, c.volts[30]!!, 1e-6); assertEquals(100, c.aboveAtHalf(table)); assertTrue(c.fits(table))
    }

    // TST-stretches_passed_in_part: A second charge begins at the 20 % read just before its plug and not at the 40 % the charge before it ended with, as the stretch from 20 % counts it. Verifies RUL-log_curve_charge_start, RUL-log_curve_passed_stretch.
    @Test fun stretchesPassedInPart() {
        val c = curve(charge(21, 59, seedTime(21, 59, 1.5)))
        assertEquals((10..29).toList(), (0 until 50).filter { c.passed[it] }); for (k in 10..29) assertEquals(1.5 * s[k], c.steps[k], 0.2)
        assertNull(c.volts[10]); assertNotNull(c.volts[29]); assertNull(c.volts[30])
        // laid on the curve as it stood: 1.2 long all along, what was never passed too
        val first = 1.2; val d = curve(charge(20, 40, seedTime(20, 40, first)), charge(20, 60, seedTime(20, 60, 1.1) * 2, t0 + day))
        assertEquals(s[10] * (first + 2.2) / 2, d.steps[10], 0.3); assertEquals(s[25] * 2.2, d.steps[25], 0.3)
    }

    // TST-newest_ten_within_90_days: Of twelve charges in the log's order the last ten count and of several old ones the latest, which a reversed order would turn round. Verifies RUL-log_curve_oldest_first, RUL-log_curve_latest_alone, RUL-log_curve_never_passed_scaled.
    @Test fun theNewestTenWithin90Days() {
        fun at(d: Int, times: Double, from: Int = 20, to: Int = 60) = charge(from, to, seedTime(from, to, times), t0 + d * day)
        // twelve, each on the curve the ones before left: the stretch's length is always the charge's own
        val x = (0 until 12).map { 1.0 + it * 0.1 }; val c = curve(*x.mapIndexed { i, t -> at(i, t) }.toTypedArray())
        assertEquals(s[20] * x.takeLast(10).average(), c.steps[20], 0.2)
        // the first is over 90 days before the newest: out where there is a newer, alone where there is none
        val d = curve(at(0, 2.0, 20, 80), at(91, 1.2)); assertEquals(1.2 * s[20], d.steps[20], 0.2); assertEquals(2.0 * s[35], d.steps[35], 0.2)
        assertEquals(s[45], d.steps[45], 1e-9) // never passed, in the flat end: a new one's
        assertEquals(s[5] * (1.2 * (sec(60) - sec(20)) + 2.0 * (sec(76) - sec(60))) / (sec(76) - sec(20)), d.steps[5], 0.3) // below it: as the passed ones together
        assertEquals(1.6 * s[20], curve(at(0, 2.0, 20, 80), at(89, 1.2)).steps[20], 0.2)
        // of several, all too old, the latest alone
        assertEquals(1.4 * s[35], curve(at(0, 2.0, 60, 80), at(5, 1.4, 60, 80), at(200, 1.0, 20, 40)).steps[35], 0.2)
        // its voltages likewise
        val v = curve(charge(20, 80, seedTime(20, 80), t0, 60), charge(20, 60, seedTime(20, 60), t0 + 91 * day, 90)); assertEquals(mv(50) + 90.0, v.volts[25]!!, 0.2); assertEquals(mv(70) + 60.0, v.volts[35]!!, 0.2)
        // undated, it takes the time of the one before it
        assertEquals(1.5 * s[20], curve(at(0, 1.0), charge(20, 60, seedTime(20, 60, 2.0), 0)).steps[20], 0.2)
    }

    // TST-what_teaches_nothing: A charge with the logger on at one reading in its middle gives no charge at all. Verifies RUL-log_curve_logger_off, RUL-log_curve_least_gain, RUL-log_curve_charge_cut, RUL-log_curve_early_reading.
    @Test fun whatTeachesNothing() {
        val whole = charge(20, 60, 6000); assertEquals(1, charges(whole).size)
        fun taught(l: List<BattLine>) = curve(l).passed.any { it }
        assertTrue(taught(whole)); assertFalse(taught(charge(20, 24, 700))); assertTrue(taught(charge(20, 25, 900)))
        val none = BattLine(BattLine.NONE, 0); val mid = 10
        assertTrue(charges(whole.mapIndexed { i, l -> if (i == mid) l.copy(logger = true) else l }).isEmpty()) // the logger on for a while
        assertTrue(charges(whole.drop(2)).isEmpty()) // no reading off the cable before it
        assertTrue(charges(whole.dropLast(1)).isEmpty()) // unplugged, and nothing since
        assertTrue(charges(whole.dropLast(1) + boot(3) + cable(1, 4100)).isEmpty()) // plugged in again before any reading
        assertTrue(charges(whole.dropLast(2)).isEmpty()) // still on the cable
        assertTrue(charges(whole.take(mid) + none + whole.drop(mid)).isEmpty()) // what happened there is not known
        assertTrue(charges(whole.take(mid) + boot(3) + whole.drop(mid)).isEmpty()) // restarted on the cable
        assertTrue(charges(whole.take(2).map { it.copy(loaded = it.kind == BattLine.READING) } + whole.drop(2)).isEmpty()) // the reading before it came from another run
        val gap = segment(whole).let { s -> Segment.of(1, LongArray(whole.size) { if (it < mid) it.toLong() else it + 9L }, s.raw) }; assertTrue(ChargingLearning.charges(listOf(gap)).isEmpty())
        // plugged in again 20 s after an unplugging: that voltage is the charger's still
        assertEquals(1, charges(whole + boot(3) + cable(1, 4000) + off(500, 4050) + cable(520, 4100) + off(2000, 4150) + off(2060, 4100, true)).size)
    }

    // TST-end_of_a_charge: The end is the first reading at the next switch-on, else the one a minute after the unplugging, and that one too when the switch-on came within the minute. Verifies RUL-log_curve_charge_end.
    @Test fun itsEnd() {
        val whole = charge(20, 60, 6000); fun end(vararg l: BattLine) = charges(whole + l).single().endMv
        assertEquals(mv(60), end()) // the reading a minute after
        assertEquals(3890, end(boot(3), off(1, 3890), on(2, 3880), on(4000, 3850))) // the next switch-on's, before the receiver starts
        assertEquals(3880, end(boot(3), on(2, 3880)))
        assertEquals(3885, end(boot(3), off(1, 3890), boot(4), off(1, 3885), on(1, 3870))) // looked at in between
        assertEquals(mv(60), end(boot(3), off(1, 3890), boot(4), cable(1, 4000))) // never switched on
        // switched on within the minute: the minute's reading, and no later switch-on
        assertEquals(3895, charges(whole.dropLast(1) + on(6020, 3930) + BattLine(BattLine.READING, 6060, 0, 3895, logger = true, rest = true) + boot(3) + off(1, 3700) + on(1, 3700)).single().endMv)
    }

    // TST-done_is_the_end: A charge from 80 % to the charger's "done" sets the curve's stretches up to 100 % by its seconds of charging, and the time after "done" adds nothing. Verifies RUL-log_curve_empty_to_done, RUL-log_curve_charge_end_done, RUL-log_curve_idle_is_pause.
    @Test fun doneIsTheEnd() {
        val head = listOf(boot(1), off(1, mv(80)), boot(2, t0), cable(0, 4200), cable(3000, 4300))
        val c = charges(head + cable(6000, 4340, charging = false) + cable(9600, 4335, charging = false) + cable(10_000, 4340) + cable(10_600, 4342, charging = false, logger = true) + on(50_000, 4200)).single()
        assertNull(c.endMv); assertEquals(6000L, c.busy); assertEquals(t0 + 6000, c.utc)
        val k = ChargingLearning.curve(listOf(c), table, none); for (i in 40..49) assertEquals(s[i] * 6000 / (sec(100) - sec(80)), k.steps[i], 1e-6); assertEquals(s[39], k.steps[39], 0.0); assertEquals(s[5], k.steps[5], 0.0) // the end alone passed says nothing of the rest
        assertEquals(4300.0, k.volts[50]!!, 1e-9)
        // idle below the mark of full is no end, and its time is not the charger's
        assertEquals(6000L, charges(head + cable(4000, 4200, charging = false) + cable(5000, 4200) + off(7000, 4250) + off(7060, 4240, true)).single().busy)
    }

    @Test fun theFirst120SecondsVoltagesAreNotUsed() {
        val l = listOf(boot(1), off(1, mv(40)), boot(2, t0), cable(0, 3000), cable(60, 3100), cable(119, 3200), cable(120, 3850), cable(1500, 3950), off(seedTime(40, 60), 3950), off(seedTime(40, 60) + 60, mv(60), true))
        assertEquals(listOf(120L to 3850, 1500L to 3950), charges(l).single().volts)
        val c = curve(l); assertNull(c.volts[20]); assertTrue(c.volts.filterNotNull().all { it >= 3850 }); assertNotNull(c.volts[21])
    }

    private fun with(volts: (Int) -> Double?, steps: (Int) -> Double = { seed }) = ChargingCurve(DoubleArray(50, steps), List(51, volts), BooleanArray(50) { true })

    // TST-checks_before_sending: A curve with one known voltage on the table's or below it does not pass, and unknown voltages do not count. Verifies RUL-log_curve_above_table, RUL-log_curve_bad_seconds_not_sent.
    @Test fun theChecks() {
        fun above(k: Int) = mv(2 * k) + 50.0
        assertTrue(with(::above).fits(table)); assertTrue(with({ null }).fits(table)); assertTrue(with({ if (it == 9 || it == 30) above(it) else null }).fits(table))
        assertFalse(with({ if (it == 25) mv(50).toDouble() else null }).fits(table)); assertFalse(with({ if (it == 25) mv(50) - 20.0 else above(it) }).fits(table)) // on the table's, and below it
        assertFalse(with(::above) { if (it == 7) 0.2 else seed }.fits(table)); assertFalse(with(::above) { 1400.0 }.fits(table)) // no second in a stretch; more than the field holds
    }

    // Ten charges from 40 %, their first minutes low, after one from 20 % that is already high there.
    @Test fun aDipIsLevelledAndTheCurveIsSent() {
        fun rising(from: Int, d: Int): List<BattLine> { // the cable's voltage climbs to 100 mV above the table's, 15 min its time constant
            val n = seedTime(from, 80); val parts = 4 * (80 - from)
            return listOf(boot(1), off(1, mv(from)), boot(2, t0 + d * day), cable(0, mv(from) + 30)) +
                (1 until parts).map { val at = Math.round(sec(from + it / 4.0) - sec(from)); cable(at, (mv(from) + 2.5 * it + 30 + 70 * (1 - Math.exp(-at / 900.0))).toInt()) } + listOf(off(n, mv(80) + 40), off(n + 60, mv(80), true))
        }
        val low = rising(40, 1); val alone = curve(rising(20, 0)); val c = curve(rising(20, 0), *(1..10).map { rising(40, it) }.toTypedArray())
        assertTrue(alone.volts[20]!! > curve(low).volts[21]!! + 10) // the dip there is
        val v = c.volts.filterNotNull(); assertTrue(v.zipWithNext().all { (a, b) -> b >= a }); assertEquals(c.volts[20]!!, c.volts[21]!!, 1e-9); assertTrue(c.volts[20]!! < alone.volts[20]!!)
        assertEquals(alone.volts[15]!!, c.volts[15]!!, 1e-9) // far from it, as it was
        val f = facts(c); val m = CurveChoice.toSend(f, 0, TableChoice.crcOf(f.table!!.message))!!
        assertTrue((0..50).map { m[4 + 3 * it].toInt() and 0xff }.filter { it != 255 }.zipWithNext().all { (a, b) -> b >= a })
    }

    // TST-levelling: A run of voltages that falls becomes its average, a rising or flat one stays as it is, and unknown points stay unknown. Verifies RUL-log_curve_never_falls.
    @Test fun levelling() {
        val rising = List<Double?>(51) { 3500.0 + it * it / 7.0 }; assertEquals(rising, ChargingLearning.levelled(rising))
        val flat = List<Double?>(51) { 4100.0 }; assertEquals(flat, ChargingLearning.levelled(flat))
        // points not known stay so, inside a run too; a run takes in the ones before it while they are higher
        assertEquals(listOf(null, 3700.0, null, 3810.0, null, 3810.0, 3900.0, null), ChargingLearning.levelled(listOf(null, 3700.0, null, 3820.0, null, 3800.0, 3900.0, null)))
        assertEquals(listOf(3700.0, 3780.0, 3780.0, 3780.0, 3900.0), ChargingLearning.levelled(listOf(3700.0, 3800.0, 3810.0, 3730.0, 3900.0)))
        assertEquals(List(51) { null }, ChargingLearning.levelled(List(51) { null }))
        // levelled, and still below the table's: refused
        val c = with(ChargingLearning.levelled(List(51) { if (it == 24) 3790.0 else if (it == 25) 3770.0 else null })::get)
        assertEquals(3780.0, c.volts[25]!!, 1e-9); assertFalse(c.fits(table)); assertTrue(with({ if (it == 24) 3790.0 else null }).fits(table))
    }

    private fun facts(c: ChargingCurve?) = BatteryFacts(BatteryTable(table, BooleanArray(100) { true }, true, 0, false, 0, false), emptyList(), BatteryFacts.NONE.off, c)

    // TST-when_the_curve_is_sent: The curve goes when the CRC-16 told is another, not when it is the same, nor to an X1 on another table. Verifies RUL-msg_06_when_sent, RUL-log_curve_below_table_not_sent, CON-log_curve_last_sent_stays, RUL-log_curve_only_with_own_table, RUL-log_curve_shown_time, RUL-log_curve_shown_above_table.
    @Test fun whenItIsSent() {
        val good = with({ mv(2 * it) + 50.0 }); val f = facts(good); val ours = TableChoice.crcOf(f.table!!.message); val crc = TableChoice.crcOf(good.message())
        assertArrayEquals(good.message(), CurveChoice.toSend(f, 0, ours)); assertArrayEquals(good.message(), CurveChoice.toSend(f, 77, ours)); assertNull(CurveChoice.toSend(f, crc, ours))
        assertNull(CurveChoice.toSend(f, 0, 0)) // the X1 on another table: these are not its percents
        val bad = facts(with({ mv(2 * it) - 10.0 })); assertNull(CurveChoice.toSend(bad, crc, ours)); assertNull(CurveChoice.toSend(bad, 0, ours)) // the one sent last stays
        assertNull(CurveChoice.toSend(facts(null), 0, ours)); assertNull(CurveChoice.toSend(BatteryFacts.NONE, 0, 0))
        assertEquals("Charging from empty to full: about 4 h 15 · above the table at 50 %: 50 mV", CurveWords.line(f, crc))
        assertEquals("Charging from empty to full: ~3 h 08 · above the table at 50 %: —", CurveWords.line(facts(curve()), 0))
        assertTrue(CurveWords.line(bad, crc)!!.endsWith("-10 mV · not sent, as it does not pass its checks; the X1 keeps the one before")); assertTrue(CurveWords.line(bad, 0)!!.endsWith("the X1 follows a new one's"))
        assertNull(CurveWords.line(BatteryFacts.NONE, 0))
    }

    // TST-curve_message: The curve's message is 157 bytes with 06, flags 0, seconds and 10 mV steps for each point, 255 for a voltage not known, and its CRC-16. Verifies RUL-msg_06_curve.
    @Test fun theMessage() {
        val c = with({ if (it == 0) null else 3500.0 + it * 10 }) { 300.0 }; val m = c.message()
        assertEquals(157, m.size); assertEquals(6, m[0].toInt()); assertEquals(0, m[1].toInt())
        fun u8(i: Int) = m[i].toInt() and 0xff
        assertEquals(listOf(0, 0, 255), (2..4).map(::u8)); assertEquals(listOf(300 and 0xff, 300 shr 8, 21), (5..7).map(::u8))
        assertEquals(listOf(15_000 and 0xff, 15_000 shr 8, 70), (152..154).map(::u8))
        assertEquals(Crc.crc16(m, 155), u8(155) or (u8(156) shl 8)); assertTrue(Crc.isSealed(m))
        println("  a curve for the firmware: " + m.joinToString("") { "%02X".format(it) })
    }

    // From the log to the facts, with the table, and through what is kept of them.
    // TST-curve_with_the_table: One call on one log gives the table and the charging curve together, and both come back from what is kept of them. Verifies RUL-log_curve_worked_out, RUL-log_curve_none_without_table.
    @Test fun withTheTable() {
        val run = listOf(boot(1, t0), cable(0, 4343, false)) + (0..200).map { on(10L + it * 1080, 4290 - it * 5) } + off(10 + 200 * 1080 + 10, 3290)
        val f = Learning.facts(listOf(segment(run + charge(20, 60, 9000, t0 + 5 * day)))); val c = f.charging!!
        assertTrue(c.passed.count { it } in 18..22); assertTrue(c.total > 0); assertEquals(f.text(), BatteryFacts.of(f.text()).text()); assertEquals(c.message().toList(), BatteryFacts.of(f.text()).charging!!.message().toList())
        assertNull(Learning.facts(listOf(segment(charge(20, 60, 9000)))).charging) // no table, no percents
    }
}
