// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.Locale
import kotlin.math.roundToInt

// The charging curve (RUL-log_curve_empty_to_done, RUL-log_curve_point_every_2; spec/firmware.md RUL-curve_empty_to_done, RUL-curve_51_points): a point every 2 % of the battery table, from empty to the
// charger's "done", the logger off. `steps`: the seconds of charging through each 2 %; `volts`: the cable's millivolts at each
// point, null not known; `passed`: the stretches a charge went through, the others worked out from the seed.
class ChargingCurve(val steps: DoubleArray, val volts: List<Double?>, val passed: BooleanArray) {
    val total = steps.sum()
    val estimated get() = passed.any { !it }

    // The points as they are sent: seconds from empty, and 10 mV steps from 3.30 V.
    fun seconds(): IntArray { var s = 0.0; return IntArray(POINTS) { k -> if (k > 0) s += steps[k - 1]; s.roundToInt() } }
    private fun sent(k: Int) = volts[k]?.let { ((it - Curve.FIRST) / Curve.STEP).roundToInt().coerceIn(0, UNKNOWN - 1) }

    // Whether the X1 may have it, as it would be sent: the seconds rise and fit their field, and every voltage known is above
    // the table's for the same percent. That the voltage never falls is the levelling's.
    fun fits(table: Curve): Boolean {
        val s = seconds()
        if (s.last() > 65535 || (1 until POINTS).any { s[it] <= s[it - 1] }) return false
        return (0 until POINTS).all { k -> sent(k)?.let { Curve.mvOf(it) > table.mvAt(k * WIDE) } ?: true }
    }

    // How far above the table at 50 %, in millivolts; null when not known.
    fun aboveAtHalf(table: Curve): Int? = volts[STRETCHES / 2]?.let { (it - table.mvAt(50.0)).roundToInt() }

    // `06` (RUL-msg_06_curve).
    fun message(): ByteArray {
        val s = seconds()
        val b = ByteBuffer.allocate(2 + 3 * POINTS + 2).order(ByteOrder.LITTLE_ENDIAN).put(X1.CURVE.toByte()).put(0)
        for (k in 0 until POINTS) b.putShort(s[k].toShort()).put((sent(k) ?: UNKNOWN).toByte())
        return Crc.sealed(b.array())
    }

    fun text() = listOf(steps.joinToString(","), volts.joinToString(",") { it?.toString() ?: "" }, passed.joinToString("") { if (it) "1" else "0" }).joinToString(" ")

    companion object {
        const val STRETCHES = 50
        const val POINTS = STRETCHES + 1
        const val WIDE = 100.0 / STRETCHES // percent
        const val UNKNOWN = 255

        fun of(text: String): ChargingCurve = text.split(" ").let { (s, v, p) ->
            ChargingCurve(s.split(",").map { it.toDouble() }.toDoubleArray(), v.split(",").map { it.toDoubleOrNull() }, BooleanArray(p.length) { p[it] == '1' })
        }
    }
}

// A charge with the logger off and both its ends in the log. `endMv` null: the charger said done, 100 %. `busy`: the seconds
// the charger was busy, to that end; `volts`: the cable's voltages by those seconds. `utc`: its end's, 0 not known.
class CableCharge(val startMv: Int, val endMv: Int?, val busy: Long, val volts: List<Pair<Long, Int>>, val utc: Long)

object ChargingLearning {
    const val SETTLE_S = 120L // the cable's voltage is not used before
    const val REST_S = 60L // off the cable the charger's voltage is gone by then (RUL-log_line_after_unplugging's reading a minute after)
    const val LEAST_GAIN = 5.0 // %

    // The seed: a new X1's curve, metered from empty to the charger's stop (reference/charging_curve.csv),
    // the seconds and the cable's 10 mV steps from 3.30 V at every point. The firmware's battery.h has the same (tools/test_charge_curve.py).
    private val NEW_S = intArrayOf(
        0, 145, 289, 434, 578, 722, 868, 1014, 1162, 1311, 1462, 1613, 1766, 1919, 2073, 2227, 2382, 2537,
        2692, 2848, 3005, 3162, 3319, 3478, 3637, 3797, 3959, 4121, 4285, 4451, 4618, 4786, 4956, 5129, 5303,
        5479, 5659, 5841, 6026, 6216, 6418, 6637, 6876, 7141, 7439, 7781, 8183, 8668, 9277, 10090, 11270,
    )
    private val NEW_V = intArrayOf(
        255, 67, 77, 80, 81, 81, 82, 83, 84, 85, 86, 87, 87, 88, 88, 88, 88, 89, 89, 89, 90, 90, 90, 91, 92,
        92, 93, 94, 94, 95, 96, 97, 98, 99, 100, 102, 103, 105, 106, 107, 107, 107, 107, 107, 107, 107, 108,
        108, 108, 108, 108,
    )
    val seedSteps = DoubleArray(ChargingCurve.STRETCHES) { (NEW_S[it + 1] - NEW_S[it]).toDouble() }
    val seedVolts: List<Double?> = NEW_V.map { if (it == ChargingCurve.UNKNOWN) null else Curve.mvOf(it).toDouble() }

    // From here up the cable's voltage is flat and the current falls: 76 %, on the seed.
    const val FLAT = 38

    // The stretches with what the charges gave each. One never passed: below the flat part the seed's, scaled as the passed ones there
    // differ from theirs; in it the seed's own time, since with age the cell holds less but its resistance grows, which
    // shortens the middle and lengthens the end.
    private fun steps(now: List<Double?>): DoubleArray {
        val seen = (0 until FLAT).filter { now[it] != null }
        val scale = if (seen.isEmpty()) 1.0 else seen.sumOf { now[it]!! } / seen.sumOf { seedSteps[it] }
        return DoubleArray(now.size) { now[it] ?: if (it < FLAT) seedSteps[it] * scale else seedSteps[it] }
    }

    // A charge as it is read, from its plug to the switch-on after it.
    private class Open(val startMv: Int?, val plug: Long) {
        var spoilt = false // the logger on before the charge's end
        var done = false
        var out = false // unplugged
        var on = false // the logger switched on within the first minute off the cable: its end is the rest's reading alone
        var busy = 0L
        var utc = 0L
        var prev: BattLine? = null
        val volts = mutableListOf<Pair<Long, Int>>()
        var rest: Int? = null // the reading a minute after the unplugging
        var before: Int? = null // the last with the logger off, of this boot

        fun reach(l: BattLine, at: Long) {
            prev?.let { if (it.charging) busy += l.a - it.a }
            prev = l
            if (at != 0L) utc = at
        }

        fun ended(endMv: Int?) = if (startMv == null || spoilt || busy <= 0) null else CableCharge(startMv, endMv, busy, volts, utc)
    }

    // One X1's charges, oldest first. A gap, a line the X1 could not read, a restart on the cable, or the step from loaded
    // lines to its own cuts a charge: what happened there is not known.
    fun charges(all: List<Segment>): List<CableCharge> {
        val out = mutableListOf<CableCharge>()
        for (s in all) {
            val zeros = Dating.zeros(s)
            var start: Int? = null // the last reading off the cable
            var cur: Open? = null
            var since: Long? = null // the unplugging's second, while less than a minute ago
            var loaded: Boolean? = null
            var next = -1L
            fun close(endMv: Int?) { cur?.let { c -> if (endMv != null && !c.done) c.ended(endMv)?.let { out += it } }; cur = null }
            fun cut() { close(cur?.rest); start = null; since = null }
            s.lines.forEachIndexed { i, l ->
                if (l.kind == BattLine.NONE || (next >= 0 && s.positions[i] != next)) cut()
                next = s.positions[i] + 1
                if (l.kind == BattLine.BOOT) {
                    if (cur?.out == false) cut()
                    cur?.before = null
                    since = null
                }
                if (l.kind != BattLine.READING) return@forEachIndexed
                if (loaded != null && loaded != l.loaded) cut()
                loaded = l.loaded
                val at = if (zeros[i] != 0L) zeros[i] + l.a else 0
                if (l.plugged) {
                    if (cur?.out == true) close(cur?.rest)
                    val c = cur ?: Open(start, l.a).also { cur = it; start = null }
                    if (c.done) return@forEachIndexed
                    c.reach(l, at)
                    if (l.logger) c.spoilt = true
                    if (!l.charging && l.mv > Learning.FULL_MV && c.busy > 0) { c.done = true; c.ended(null)?.let { out += it } }
                    else if (l.charging && l.a - c.plug >= SETTLE_S) c.volts += c.busy to l.mv
                    return@forEachIndexed
                }
                val c = cur
                if (c != null && !c.out) { if (!c.done) c.reach(l, at); c.out = true; since = l.a }
                if (l.rest || since?.let { l.a - it >= REST_S } == true) since = null
                if (c != null) {
                    if (l.rest) c.rest = l.mv
                    if (l.logger && !c.on) { if (since == null) close(c.before ?: l.mv) else c.on = true } // the switch-on
                    else if (!l.logger && since == null) c.before = l.mv
                }
                if (since == null) start = l.mv
            }
            close(cur?.rest)
        }
        return out
    }

    private class Given(val value: Double, val utc: Long)

    // The average of the newest 10, none older than 90 days before `at`; with none of those, the latest alone; null: none at all.
    private fun average(g: List<Given>, at: Long): Double? =
        g.takeLast(Learning.CROSSINGS).filter { it.utc >= at - Learning.AGE_S }.ifEmpty { g.takeLast(1) }.let { if (it.isEmpty()) null else it.map { x -> x.value }.average() }

    // The voltages levelled so that they never fall along the curve: a run that falls takes its points' average, until none
    // does. A charge's first minutes are lower than the voltage there of one that began further down. A point not known stays so.
    fun levelled(volts: List<Double?>): List<Double?> {
        class Run(val sum: Double, val points: Int) { val mean = sum / points }
        val runs = mutableListOf<Run>()
        for (v in volts.filterNotNull()) {
            var r = Run(v, 1)
            while (runs.isNotEmpty() && runs.last().mean > r.mean) r = runs.removeAt(runs.size - 1).let { Run(it.sum + r.sum, it.points + r.points) }
            runs += r
        }
        val level = runs.flatMap { r -> List(r.points) { r.mean } }.iterator()
        return volts.map { if (it == null) null else level.next() }
    }

    // The curve on this table's percents: each charge, oldest first, laid on the curve as the ones before it left it, from the seed.
    // `start`: the voltages where no charge gave any.
    fun curve(charges: List<CableCharge>, table: Curve, start: List<Double?> = seedVolts): ChargingCurve {
        val n = ChargingCurve.STRETCHES
        val wide = ChargingCurve.WIDE
        val lengths = List(n) { mutableListOf<Given>() }
        val volts = List(n + 1) { mutableListOf<Given>() }
        var steps = seedSteps
        var clock = charges.firstOrNull { it.utc != 0L }?.utc ?: 0L // an undated charge takes the time of the one before it
        var newest = clock
        for (c in charges) {
            if (c.utc != 0L) clock = c.utc
            val from = table.percent(c.startMv)
            val to = c.endMv?.let { table.percent(it) } ?: 100.0
            if (to - from < LEAST_GAIN) continue
            newest = clock
            val upTo = DoubleArray(n + 1).also { u -> for (k in 0 until n) u[k + 1] = u[k] + steps[k] }
            fun second(p: Double): Double { val k = (p / wide).toInt().coerceAtMost(n - 1); return upTo[k] + steps[k] * (p / wide - k) }
            val first = second(from)
            val last = second(to)
            val stretch = c.busy / (last - first)
            for (k in 0 until n) if (to > k * wide + EPS && from < (k + 1) * wide - EPS) lengths[k] += Given(steps[k] * stretch, clock)
            // The voltages by their place on it; the last holds to the end, as no line since says less than 10 mV more.
            val places = c.volts.map { (t, mv) -> first + t / stretch to mv }.let { v -> if (v.isEmpty()) v else v + (last to v.last().second) }
            for (k in 0..n) {
                val j = places.indexOfFirst { it.first >= upTo[k] - EPS }
                if (j < 0 || (j == 0 && places[0].first > upTo[k] + EPS)) continue
                val b = places[j]
                val a = places[maxOf(0, j - 1)]
                val part = if (b.first - a.first < EPS) 1.0 else ((upTo[k] - a.first) / (b.first - a.first)).coerceIn(0.0, 1.0)
                volts[k] += Given(a.second + (b.second - a.second) * part, clock)
            }
            steps = steps(lengths.map { average(it, newest) })
        }
        return ChargingCurve(steps, levelled(volts.mapIndexed { k, v -> average(v, newest) ?: start[k] }), BooleanArray(n) { lengths[it].isNotEmpty() })
    }

    private const val EPS = 1e-6
}

// Whether the X1 is to have the curve (RUL-msg_06_when_sent, RUL-log_curve_only_with_own_table): null, leave it the one it uses. Its percents are the app's table's, so it goes
// only to an X1 that uses that table.
object CurveChoice {
    fun toSend(f: BatteryFacts, told: Int, x1Table: Int): ByteArray? {
        val t = f.table ?: return null
        val c = f.charging ?: return null
        if (TableChoice.crcOf(t.message) != x1Table || !c.fits(t.curve)) return null
        return c.message().takeIf { TableChoice.crcOf(it) != told }
    }
}

// The battery card's line on it (RUL-log_curve_shown_time, RUL-log_curve_shown_above_table, RUL-log_curve_shown_estimate).
object CurveWords {
    fun line(f: BatteryFacts, x1Curve: Int): String? {
        val t = f.table?.curve ?: return null
        val c = f.charging ?: return null
        val above = c.aboveAtHalf(t)?.let { "%d mV".format(Locale.ROOT, it) } ?: "—"
        return "Charging from empty to full: ${if (c.estimated) "~" else "about "}${Charge.duration((c.total / 60).roundToInt())} · above the table at 50 %: $above" +
            if (c.fits(t)) "" else " · not sent, as it does not pass its checks; the X1 " + if (x1Curve == 0) "follows a new one's" else "keeps the one before"
    }
}
