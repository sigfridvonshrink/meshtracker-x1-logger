// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.Locale
import kotlin.math.max
import kotlin.math.roundToInt

// The cell's curve as the app works it out (RUL-app_table_crossing, RUL-app_health_percent): the hours of logging the voltage takes to fall through each
// 10 mV step, from the switch-off at 3.30 V up; `head`: the hours from full to the curve's top, while it settles.
class Curve(val steps: DoubleArray, val head: Double) {
    val total = steps.sum() + head
    val top get() = mvOf(steps.size)
    val drainHundredths get() = (10_000 / total).roundToInt().coerceIn(1, 65535) // of a percent an hour

    // Hours of logging left from a step's voltage to the switch-off.
    fun left(step: Int) = (0 until step.coerceIn(0, steps.size)).sumOf { steps[it] }

    fun percent(mv: Int): Double {
        if (mv >= top) return if (mv == top) 100 * (total - head) / total else 100.0
        if (mv <= FIRST) return 0.0
        val i = (mv - FIRST) / STEP
        return 100 * (left(i) + steps[i] * ((mv - FIRST) % STEP) / STEP) / total
    }

    // The voltage of a percent: percent()'s inverse, the top for all above it.
    fun mvAt(percent: Double): Double {
        var h = percent / 100 * total
        for (i in steps.indices) {
            if (h <= steps[i]) return mvOf(i) + if (steps[i] > 0) STEP * h / steps[i] else 0.0
            h -= steps[i]
        }
        return top.toDouble()
    }

    // The X1's table: a percent at every step, 100 above the top (RUL-table_percent_every_10_mv, RUL-charge_above_table).
    fun percents(): IntArray {
        val p = IntArray(steps.size + 1) { (100 * left(it) / total).roundToInt() }
        return if (p.last() == 100) p else p + 100
    }

    // `04` (RUL-msg_04_table). The flags: after a full run, to be kept at once; every step measured.
    fun message(fresh: Boolean, measured: Boolean): ByteArray {
        val p = percents()
        val b = ByteBuffer.allocate(7 + p.size + 2).order(ByteOrder.LITTLE_ENDIAN)
        b.put(X1.TABLE.toByte()).put(((if (fresh) 1 else 0) or (if (measured) 2 else 0)).toByte()).putShort(drainHundredths.toShort()).putShort(FIRST.toShort()).put(p.size.toByte())
        for (x in p) b.put(x.toByte())
        return Crc.sealed(b.array())
    }

    companion object {
        const val FIRST = 3300
        const val STEP = 10
        const val MAX_STEPS = 126 // the X1 takes 128 points
        fun mvOf(step: Int) = FIRST + STEP * step

        // A new X1's: the thousandths of an hour of logging left at every step from 3.30 V up, and from full; one run
        // (reference/logging_curve.csv). The firmware's own table is the same (tools/test_charge_curve.py).
        private const val FRESH_FULL = 53718
        private val FRESH_H = intArrayOf(
            0, 17, 69, 86, 136, 169, 186, 236, 253, 319, 353, 403, 453, 503, 536, 586, 669, 736, 806, 856,
            906, 989, 1072, 1156, 1239, 1322, 1406, 1506, 1575, 1708, 1792, 1958, 2042, 2175, 2328, 2444,
            2644, 2944, 3683, 6678, 7331, 8033, 9422, 10392, 11547, 12853, 14275, 15594, 17469, 18725, 20414,
            22222, 23494, 25019, 26158, 27281, 28603, 29406, 30411, 30842, 31952, 32588, 33054, 33341, 33960,
            34393, 34829, 35296, 36068, 36652, 37321, 37657, 38193, 38560, 38963, 39496, 39966, 40685, 40985,
            41704, 42141, 42777, 43263, 43796, 44332, 44935, 45288, 45954, 46424, 46977, 47479, 47946, 48516,
            49018, 49671, 50291, 50724, 51227, 51613, 52282, 52902, 53218,
        )
        val fresh: Curve by lazy { Curve(DoubleArray(FRESH_H.size - 1) { (FRESH_H[it + 1] - FRESH_H[it]) / 1000.0 }, (FRESH_FULL - FRESH_H.last()) / 1000.0) }
    }
}

// One discharge: from an unplugging to the next plug, through any switch-offs, its time the hours of logging.
class Discharge(val full: Boolean) {
    class Point(val hours: Double, val mv: Int, val temp: Int?, val utc: Long)

    val points = mutableListOf<Point>() // settled, or of the stretch that ended in the switch-off; each lower than all before
    var hours = 0.0

    fun add(p: Point) { if (points.isEmpty() || p.mv < points.last().mv) points += p }

    // When the voltage first reached `mv`, its temperature then with it; null when it began below it or never came down to it.
    fun reached(mv: Int): Point? {
        val k = points.indexOfFirst { it.mv <= mv }
        if (k < 0) return null
        val b = points[k]
        if (b.mv == mv) return b
        if (k == 0) return null
        val a = points[k - 1]
        return Point(a.hours + (b.hours - a.hours) * (a.mv - mv) / (a.mv - b.mv), mv, b.temp ?: a.temp, b.utc)
    }
}

// The table worked out from the log (RUL-app_table_from_whole_log, RUL-app_table_step_estimated): its curve, which steps were ever crossed, and what the battery card tells.
class BatteryTable(
    val curve: Curve, val measured: BooleanArray, val topMeasured: Boolean,
    val lastUtc: Long,    // the end of the newest discharge that crossed anything; 0 its date not known
    val fullRun: Boolean, // there was a run from full to the switch-off
    val fullRunUtc: Long, // the end of the last one; 0 its date not known, or none
    val fresh: Boolean,   // that run is the newest discharge: the X1 keeps the table at once
) {
    val estimated get() = !topMeasured || measured.any { !it }
    val message get() = curve.message(fresh, measured = !estimated)

    // The ranges never crossed, in volts: "3.30–3.60 V".
    fun gaps(): List<String> {
        val r = mutableListOf<String>()
        var i = 0
        while (i < measured.size) {
            if (measured[i]) { i++; continue }
            var j = i
            while (j < measured.size && !measured[j]) j++
            r += "${volts(Curve.mvOf(i))}–${volts(Curve.mvOf(j))} V"
            i = j
        }
        if (!topMeasured) r += "above ${volts(curve.top)} V"
        return r
    }

    private fun volts(mv: Int) = "%.2f".format(Locale.ROOT, mv / 1000.0)
}

// All that is worked out from one X1's log (RUL-load_facts_from_log_alone, CON-load_same_logs_same_facts): the table; the drain by day; what was lost while off; the charging curve (RUL-log_curve_worked_out). The same lines give the
// same on any phone, whenever they came. Kept as text, only so as not to be worked out at every look.
data class OffTime(val lost: Double, val days: Double, val times: Int)

class BatteryFacts(val table: BatteryTable?, val days: List<DrainDay>, val off: OffTime, val charging: ChargingCurve? = null) {
    fun text(): String = listOf(
        table?.let { t ->
            listOf(t.curve.head, t.curve.steps.joinToString(","), t.measured.joinToString("") { if (it) "1" else "0" }, t.topMeasured, t.lastUtc, t.fullRun, t.fullRunUtc, t.fresh).joinToString(" ")
        } ?: "",
        days.joinToString(" ") { "${it.epochDay}:${it.drainHundredths}" },
        "${off.lost} ${off.days} ${off.times}",
        charging?.text() ?: "",
    ).joinToString("\n")

    companion object {
        val NONE = BatteryFacts(null, emptyList(), OffTime(0.0, 0.0, 0))

        fun of(text: String?): BatteryFacts = try {
            val (t, d, o, c) = text!!.split("\n")
            val p = t.split(" ")
            BatteryFacts(
                if (t.isEmpty()) null else BatteryTable(
                    Curve(p[1].split(",").map { it.toDouble() }.toDoubleArray(), p[0].toDouble()), BooleanArray(p[2].length) { i -> p[2][i] == '1' },
                    p[3].toBoolean(), p[4].toLong(), p[5].toBoolean(), p[6].toLong(), p[7].toBoolean(),
                ),
                if (d.isEmpty()) emptyList() else d.split(" ").map { x -> x.split(":").let { DrainDay(it[0].toLong(), it[1].toInt()) } },
                o.split(" ").let { OffTime(it[0].toDouble(), it[1].toDouble(), it[2].toInt()) },
                if (c.isEmpty()) null else ChargingCurve.of(c),
            )
        } catch (_: Exception) {
            NONE
        }
    }
}

object Learning {
    const val SETTLE_S = 1800L // measured on the first full run: steady by then
    const val TOP_HOURS = 1.0 // of logging from full, at most, to the settled voltage that gives the table's top (the settling is 0.5, and a line comes only every 10 mV, some 20 min apart near full)
    const val FULL_MV = 4250 // the X1's own mark of full, the charger idle
    const val CELL_MAH = 1100 // declared
    const val DRAW_MA = 20.4 // metered: the 1098 mAh of a new cell's charge over its 53.7 h
    const val CROSSINGS = 10 // averaged, the newest
    const val AGE_S = 90 * 86_400L // and none older, while there is a newer: the ageing within it is small
    const val LEAST = 0.10 // of a new X1's charge: with less measured, nothing is worked out from it
    private const val DAY_S = 86_400L
    private const val YEARS_S = 730 * DAY_S // the drain by day and the times off: two years

    // One X1's discharges, oldest first.
    fun discharges(all: List<Segment>): List<Discharge> {
        val out = mutableListOf<Discharge>()
        for (s in all) {
            val zeros = Dating.zeros(s)
            var cur: Discharge? = null
            var prev: BattLine? = null // the last reading of this boot
            var cable: BattLine? = null // the last on the cable, before anything else came
            var settle = 0L // seconds of this boot from which the voltage settles
            var early: MutableList<Discharge.Point>? = null // the readings not settled since the switch-on; null after an unplugging while on
            var next = -1L
            s.lines.forEachIndexed { i, l ->
                val p = s.positions[i]
                // A gap, or a place the X1 could not read, which may have been a start or a plug: what happened in it is not known.
                if (l.kind == BattLine.NONE || (next >= 0 && p != next)) { cur = null; prev = null; cable = null }
                next = p + 1
                when (l.kind) {
                    BattLine.BOOT -> prev = null
                    BattLine.READING -> {
                        val before = prev
                        prev = l
                        if (l.plugged) { cable = l; cur = null; return@forEachIndexed }
                        val d = cur ?: Discharge(cable?.let { !it.charging && it.mv > FULL_MV } ?: false).also { cur = it; out += it }
                        val ran = before != null && before.logger && !before.plugged // logging since the line before
                        if (ran) d.hours += (l.a - before.a) / 3600.0
                        if (l.logger && !ran) { settle = l.a; early = if (before?.logger == true) null else mutableListOf() } // unplugged while on, or switched on
                        if (!l.logger && !ran) return@forEachIndexed
                        // the switch-off's own line is still the voltage under load
                        val point = Discharge.Point(d.hours, l.mv, l.temp, if (zeros[i] != 0L) zeros[i] + l.a else 0)
                        if (l.a - settle >= SETTLE_S) d.add(point)
                        else early?.let { e ->
                            e += point
                            if (!l.logger && l.mv < Curve.FIRST) e.forEach(d::add) // switched itself off, empty: the run's end, settled or not
                        }
                    }
                }
            }
        }
        return out
    }

    private class Crossing(val hours: Double, val utc: Long)
    private class End(val utc: Long, val ownUtc: Long, val fullRun: Boolean) // `ownUtc`: 0 when no line of its own dates it

    // From one voltage down to another, brought to 20 °C by the cold's factors, at the temperature the X1 logged (CON-cold_not_counted_twice, RUL-cold_factor_table).
    private fun hours(a: Discharge.Point, b: Discharge.Point): Double {
        val t = listOfNotNull(a.temp, b.temp)
        return (b.hours - a.hours) / (if (t.isEmpty()) 1.0 else maxOf(0.1, Cold.factor(t.average() / 10)))
    }

    // Every step's crossings, oldest first, and the discharges from full, for a table as it stood at any time.
    private class Crossings(ds: List<Discharge>) {
        val steps = List(Curve.MAX_STEPS) { mutableListOf<Crossing>() }
        val fulls = mutableListOf<Pair<Discharge, Long>>() // those that settled near full
        val ends = mutableListOf<End>() // each discharge's that crossed anything

        init {
            // Every crossing is dated by its discharge's end, so that the steps one run crossed are always compared as one.
            // An undated discharge takes the time of the one before it; the first ones, of the first dated.
            var clock = ds.firstNotNullOfOrNull { d -> d.points.lastOrNull { it.utc != 0L } }?.utc ?: 0L
            for (d in ds) {
                val own = d.points.lastOrNull { it.utc != 0L }?.utc ?: 0L
                if (own != 0L) clock = own
                var any = false
                for (i in steps.indices) {
                    val a = d.reached(Curve.mvOf(i + 1)) ?: continue
                    val b = d.reached(Curve.mvOf(i)) ?: continue
                    if (b.hours <= a.hours) continue
                    steps[i] += Crossing(hours(a, b), clock)
                    any = true
                }
                if (!any) continue
                ends += End(clock, own, d.full && d.reached(Curve.FIRST) != null)
                // One that settled late, after sessions too short to settle, says nothing of the voltage near full.
                if (d.full && d.points[0].hours <= TOP_HOURS) fulls += d to clock
            }
        }

        // The average of the last 10 up to `at`, none older than 90 days before it; null: none.
        private fun average(c: List<Crossing>, at: Long): Double? =
            c.filter { it.utc <= at }.takeLast(CROSSINGS).filter { it.utc >= at - AGE_S }.let { if (it.isEmpty()) null else it.map { x -> x.hours }.average() }

        fun table(at: Long): BatteryTable? {
            // The top: where the newest discharge from full had settled; the hours from full to it are a step of their own.
            var top = -1
            for ((d, utc) in fulls.asReversed()) {
                if (utc > at) continue
                val step = Math.floorDiv(d.points[0].mv - Curve.FIRST, Curve.STEP)
                if (step !in 1..Curve.MAX_STEPS || d.reached(Curve.mvOf(step)) == null) continue
                top = step
                break
            }
            val head = if (top < 0) emptyList() else fulls.mapNotNull { (d, utc) -> d.reached(Curve.mvOf(top))?.let { p -> Crossing(hours(Discharge.Point(0.0, p.mv, p.temp, 0), p), utc) } }
            val lists = (if (top > 0) steps.take(top) else steps) + listOf(head)
            val now = lists.map { average(it, at) }
            // Only older crossings: the newest, scaled by how the steps crossed since have changed (the ends age with the middle).
            val least = LEAST * Curve.fresh.total
            val scales = mutableMapOf<Long, Double>()
            fun since(t: Long) = scales.getOrPut(t) {
                val both = lists.indices.mapNotNull { j -> now[j]?.let { n -> average(lists[j], t)?.let { n to it } } }
                if (both.sumOf { it.second } < least) 1.0 else both.sumOf { it.first } / both.sumOf { it.second }
            }
            val value = lists.mapIndexed { i, c -> now[i] ?: c.lastOrNull { it.utc <= at }?.let { it.hours * since(it.utc) } }
            // Never crossed: a new X1's, scaled to the steps measured.
            val high = value.dropLast(1).indexOfLast { it != null }
            if (high < 0) return null
            val new = Curve.fresh.steps
            val n = if (top > 0) top else max(new.size, high + 1)
            fun was(i: Int) = new[i.coerceAtMost(new.size - 1)]
            val seen = (0 until n).filter { value[it] != null }
            val share = seen.sumOf { was(it) }
            if (share < least) return null
            val scale = seen.sumOf { value[it]!! } / share
            val run = ends.lastOrNull { it.utc <= at && it.fullRun }
            val last = ends.last { it.utc <= at }
            return BatteryTable(
                Curve(DoubleArray(n) { value[it] ?: (was(it) * scale) }, if (top > 0) value.last() ?: 0.0 else Curve.fresh.head * scale),
                BooleanArray(n) { value[it] != null }, top > 0, last.ownUtc, run != null, run?.ownUtc ?: 0L, fresh = last.fullRun,
            )
        }
    }

    fun facts(all: List<Segment>): BatteryFacts {
        val c = Crossings(discharges(all))
        val end = c.ends.lastOrNull()?.utc ?: return BatteryFacts(null, emptyList(), off(all, Curve.fresh))
        val table = c.table(end)
        var days = emptyList<DrainDay>()
        c.ends.map { it.utc }.filter { it != 0L && it > end - YEARS_S }.groupBy { it / DAY_S }.forEach { (day, at) -> c.table(at.last())?.let { days = Charge.addDrain(days, day, it.curve.drainHundredths) } }
        return BatteryFacts(table, days, off(all, table?.curve ?: Curve.fresh), table?.let { ChargingLearning.curve(ChargingLearning.charges(all), it.curve) })
    }

    // The health (RUL-app_health_percent, RUL-app_health_draw): the cell's capacity in percent of a new one's declared, by the logging's draw.
    fun health(curve: Curve) = (curve.total * DRAW_MA / CELL_MAH * 100).roundToInt()

    // The charge lost while switched off (RUL-app_while_off_reckoned): the last reading after a switch-off against the last before the logger's
    // next start, the receiver off at both, with no cable, no gap and no line the X1 could not read between, both dated.
    fun off(all: List<Segment>, curve: Curve): OffTime {
        class Rest(val mv: Int, val utc: Long)
        val found = mutableListOf<Triple<Long, Double, Double>>() // when it ended, percent lost, days
        for (s in all) {
            val zeros = Dating.zeros(s)
            var wasOn = false     // the logger, at the last reading
            var off: Rest? = null // since the switch-off: its boot's last reading
            var settled = false   // that boot is over: `off` stands
            var last: Rest? = null // the last reading with the logger off
            var next = -1L
            s.lines.forEachIndexed { i, l ->
                // As in `discharges`: what happened in a gap or in a place the X1 could not read is not known.
                if (l.kind == BattLine.NONE || (next >= 0 && s.positions[i] != next)) { wasOn = false; off = null; last = null }
                next = s.positions[i] + 1
                if (l.kind == BattLine.BOOT) { if (off != null) settled = true; if (wasOn) { wasOn = false; off = null }; last = null }
                if (l.kind != BattLine.READING) return@forEachIndexed
                if (l.plugged) { wasOn = false; off = null; last = null; return@forEachIndexed }
                val r = Rest(l.mv, if (zeros[i] != 0L) zeros[i] + l.a else 0)
                if (l.logger) {
                    val a = off
                    val b = last
                    if (!wasOn && a != null && b != null && settled && a.utc != 0L && b.utc > a.utc) found += Triple(b.utc, curve.percent(a.mv) - curve.percent(b.mv), (b.utc - a.utc) / DAY_S.toDouble())
                    wasOn = true; off = null; last = null
                } else {
                    if (wasOn || (off != null && !settled)) { off = r; settled = false }
                    wasOn = false
                    last = r
                }
            }
        }
        val newest = found.maxOfOrNull { it.first } ?: 0L
        val kept = found.filter { it.first > newest - YEARS_S }
        return OffTime(kept.sumOf { it.second }, kept.sumOf { it.third }, kept.size)
    }
}
