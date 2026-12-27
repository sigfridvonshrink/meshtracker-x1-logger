// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

// A file's coverage: its first record's hour to the end of its last record's 6 hours (its stop).
data class Coverage(val kind: Kind, val firstHour: Long, val lastHour: Long) {
    val fromMillis get() = GpsTime.millisOf(firstHour)
    val stopMillis get() = GpsTime.millisOf(lastHour + 6)
    val spanMillis get() = stopMillis - fromMillis
}

// One ring of the dial, its angles in degrees clockwise from the top: time runs counterclockwise, the top the latest
// stop, so a ring's stop is at `stopDeg`, its first record at `startDeg` (≥ stopDeg), now at `nowDeg` between them.
// Solid from stopDeg to nowDeg (what is left), faint from nowDeg to startDeg (what is used).
data class Ring(val kind: Kind, val stopDeg: Float, val nowDeg: Float, val startDeg: Float, val stopMillis: Long) {
    val leftSweep get() = nowDeg - stopDeg
    val usedSweep get() = startDeg - nowDeg
}

// The dial of the X1's orbits (RUL-app_dial_arc_per_file, RUL-app_dial_longest_outside, RUL-app_dial_full_circle): one ring per file it holds, the longest coverage outside and the others inside
// it by decreasing span; the full circle the longest span, the top the latest stop.
object Dial {
    const val DAY_MS = 86_400_000L

    fun rings(held: List<Coverage>, nowMillis: Long): List<Ring> {
        if (held.isEmpty()) return emptyList()
        val span = held.maxOf { it.spanMillis }.coerceAtLeast(1)
        val top = held.maxOf { it.stopMillis }
        fun deg(t: Long) = ((top - t).toDouble() / span * 360.0).toFloat()
        return held.sortedWith(compareByDescending<Coverage> { it.spanMillis }.thenBy { it.kind.id }).map { c ->
            val now = nowMillis.coerceIn(c.fromMillis, c.stopMillis)
            Ring(c.kind, deg(c.stopMillis), deg(now), deg(c.fromMillis), c.stopMillis)
        }
    }

    // Where now falls on the dial's scale, in degrees clockwise from the top; null outside the full circle.
    fun nowDeg(held: List<Coverage>, nowMillis: Long): Float? {
        if (held.isEmpty()) return null
        val span = held.maxOf { it.spanMillis }.coerceAtLeast(1)
        val top = held.maxOf { it.stopMillis }
        if (nowMillis > top || nowMillis < top - span) return null
        return ((top - nowMillis).toDouble() / span * 360.0).toFloat()
    }

    // The rings' places by their number: "Outer", "Middle", "Inner"; none for no ring.
    fun places(n: Int): List<String> = when (n) {
        0 -> emptyList() // paired, and no file told of yet (RUL-app_dial_no_files)
        1 -> listOf("Ring")
        2 -> listOf("Outer", "Inner")
        else -> listOf("Outer") + List(n - 2) { "Middle" } + "Inner"
    }

    // When the first file runs out: the soonest stop.
    fun firstStop(held: List<Coverage>) = held.minOfOrNull { it.stopMillis }
}
