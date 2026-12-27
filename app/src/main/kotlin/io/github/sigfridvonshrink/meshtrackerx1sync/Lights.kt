// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

enum class Lamp(val word: String) { DARK("dark"), RED("red"), GREEN("green"), BLUE("blue"), WHITE("white") }

// The light at a moment: its lamp, and how bright, 0 to 1.
data class Glow(val lamp: Lamp, val level: Float = 1f)

// The X1's light patterns, as its firmware makes them (firmware/src/core/signals.cpp; HowToTest reads
// the times there against these). `spanMs`: what the how-to's picture shows, a whole number of repeats, off the cable.
enum class Pattern(val spanMs: Int) {
    SEARCHING(10_000), LOGGING(10_000), BEST(10_000), BATTERY_LOW(10_000), WRITE_ERROR(2_000),
    CHARGE_1(3_800), CHARGE_2(5_100), CHARGE_3(6_400), CHARGE_4(7_700), CHARGE_5(9_000), NAG(2_000), STEADY(2_000),
    WAITING(4_000), LEAVING(4_000), RECEIVING(2_000), PUSH_ERROR(4_000);

    fun at(tMs: Long): Glow {
        val t = (tMs % spanMs).toInt()
        return when (this) {
            SEARCHING -> on(t < LONG_ON, Lamp.GREEN)
            LOGGING -> flashes(t, 1, Lamp.GREEN)
            BEST -> flashes(t, 2, Lamp.BLUE)
            BATTERY_LOW -> pulse(t) // the charge's shape
            WRITE_ERROR -> on(t % WRITE_ERROR_EVERY < WRITE_ERROR_EVERY / 2, Lamp.RED)
            CHARGE_1, CHARGE_2, CHARGE_3, CHARGE_4, CHARGE_5 -> {
                val p = t % PULSE_EVERY
                if (t >= (ordinal - CHARGE_1.ordinal + 1) * PULSE_EVERY) DARK else pulse(p)
            }
            NAG -> on(t % NAG_EVERY < NAG_EVERY / 2, Lamp.RED)
            STEADY -> Glow(Lamp.GREEN)
            WAITING -> on(t % WAITING_EVERY < WAITING_ON, Lamp.WHITE)
            LEAVING -> on(t % WAITING_EVERY < 3 * WAITING_ON && t % (2 * WAITING_ON) < WAITING_ON, Lamp.WHITE) // two flashes a second
            RECEIVING -> Glow(if (t / HALF_PUSH % 2 == 1) Lamp.BLUE else Lamp.GREEN)
            PUSH_ERROR -> on(t < PUSH_ERROR_MS && t % (2 * HALF_PUSH) < HALF_PUSH, Lamp.RED)
        }
    }

    // The stretches of light within the span, in ms: what the strip draws.
    fun stretches(): List<Stretch> {
        val out = mutableListOf<Stretch>()
        for (t in 0 until spanMs step STEP) {
            val g = at(t.toLong())
            if (g.lamp == Lamp.DARK) continue
            val last = out.lastOrNull()
            if (last != null && last.endMs == t && last.lamp == g.lamp) out[out.size - 1] = last.copy(endMs = t + STEP)
            else out += Stretch(t, t + STEP, g.lamp)
        }
        return out
    }

    private fun pulse(p: Int) = if (p >= PULSE) DARK else Glow(Lamp.RED, (if (p < PULSE / 2) p else PULSE - p) / (PULSE / 2f)) // rises and falls

    val swells get() = this in CHARGE_1..CHARGE_5 || this == BATTERY_LOW

    // The strip's length in words: "10 s", "3.8 s".
    val spanWords get() = (if (spanMs % 1000 == 0) "${spanMs / 1000}" else "%.1f".format(java.util.Locale.ROOT, spanMs / 1000.0)) + " s"

    data class Stretch(val startMs: Int, val endMs: Int, val lamp: Lamp)

    companion object {
        const val FLASH_ON = 60
        const val FLASH_EVERY = 360
        const val LONG_ON = 800
        const val PULSE = 1000
        const val PULSE_EVERY = 1300
        const val GROUP_GAP = 2500
        const val WRITE_ERROR_EVERY = 200
        const val NAG_EVERY = 400
        const val WAITING_EVERY = 1000
        const val WAITING_ON = 100
        const val HALF_PUSH = 125
        const val PUSH_ERROR_MS = 3000
        private const val STEP = 5
        private val DARK = Glow(Lamp.DARK, 0f)
        private fun on(lit: Boolean, lamp: Lamp) = if (lit) Glow(lamp) else DARK
        private fun flashes(t: Int, n: Int, lamp: Lamp) = on(t / FLASH_EVERY < n && t % FLASH_EVERY < FLASH_ON, lamp)
    }
}
