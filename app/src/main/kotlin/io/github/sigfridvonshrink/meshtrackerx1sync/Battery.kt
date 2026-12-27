// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.json.JSONObject

// The X1's battery as its `81` told it (RUL-msg_81_battery, RUL-app_chip_percent, RUL-app_chip_hours): millivolts, the percent, its flags, and the drain while
// logging in hundredths of a percent an hour.
data class X1Battery(val mv: Int, val percent: Int, val flags: Int, val drainHundredths: Int) {
    val plugged get() = flags and 1 != 0
    val charging get() = flags and 2 != 0
    val percentKnown get() = flags and 4 != 0 // while charging: counted from a charge before the plug that is no estimate
    val drainLearnt get() = flags and 8 != 0 // the table in use has every step measured (RUL-app_table_hours_tilde); else an estimate
    val logger get() = flags and 16 != 0 // the logger on
    val full get() = flags and 32 != 0 // by the X1's own mark: on the cable, the charger idle, above 4.25 V

    // "62 %"; `~` while charging when the count began from an estimate, wherever the percent is shown (RUL-app_estimate_tilde).
    val percentWords get() = "${if (charging && !percentKnown) "~" else ""}$percent %"

    // Hours of logging left until it switches off (0 % of the X1's table): the percent over the drain.
    val hoursLeft: Int get() = Hours.of(percent, drainHundredths)

    fun json(): JSONObject = JSONObject().put("mv", mv).put("pct", percent).put("flags", flags).put("drain", drainHundredths)

    companion object {
        const val DRAIN_DEFAULT = 186 // hundredths of a percent an hour, a new X1's: the X1's own until it is sent one
        const val LOW_HOURS = 12 // the warning below this: a long day's logging
        const val FRESH_MS = 86_400_000L // an older reading is not shown as a warning

        fun of(o: JSONObject) = X1Battery(o.getInt("mv"), o.getInt("pct"), o.getInt("flags"), o.getInt("drain"))

        // `81`'s bytes 3..8; null from a firmware that does not send them.
        fun of(m: ByteArray): X1Battery? {
            if (m.size < 9) return null
            fun u8(i: Int) = m[i].toInt() and 0xff
            return X1Battery(u8(3) or (u8(4) shl 8), u8(5), u8(6), u8(7) or (u8(8) shl 8))
        }

        // The chip: "81 % · about 49 h of logging · today 07:31". `~` marks an estimate.
        fun chip(b: X1Battery, atMillis: Long, now: Long): String {
            val at = Format.mid(atMillis, now)
            return when {
                b.charging -> "${b.percentWords} · charging · $at"
                b.plugged -> "${b.percent} % · charged · $at"
                b.hoursLeft == 0 -> "${b.percent} % · empty · $at"
                b.drainLearnt -> "${b.percent} % · about ${b.hoursLeft} h of logging · $at"
                else -> "${b.percent} % · ~${b.hoursLeft} h of logging, estimate · $at"
            }
        }

        // The warning's words, or null: under LOW_HOURS left, off the cable, read within a day. By the battery card's hours
        // now, the cold's when there is a forecast, `cold` its lowest of the next 12 h.
        fun warning(b: X1Battery, c: X1Charge?, atMillis: Long, now: Long, cold: Int? = null): String? {
            val hours = Off.hours(b, c, atMillis, now, cold)
            if (b.plugged || now - atMillis >= FRESH_MS || hours >= LOW_HOURS) return null
            val at = Format.mid(atMillis, now)
            val left = if (hours == 0) "empty" else "about $hours h of logging left"
            if (cold != null && cold < 20) return "Charge the X1: $left at ${Cold.words(cold)} today (${b.percent} % $at)"
            return "Charge the X1: $left (${b.percent} % $at)"
        }
    }
}

// Every hours figure counts to the switch-off (RUL-app_hours_percent_over_drain, RUL-app_chip_empty): the percent over the drain. Under an hour it is "empty"
//: nothing can be promised there.
object Hours {
    // "about 49 h" (with `est` before the number), or "empty" under an hour.
    fun words(hours: Int, est: String = "about ") = if (hours < 1) "empty" else "$est$hours h"

    fun of(percent: Int, drainHundredths: Int): Int = if (drainHundredths <= 0) 0 else maxOf(0, percent * 100 / drainHundredths)

    // From full: 100 % at the drain.
    fun fromFull(drainHundredths: Int) = of(100, drainHundredths)

    // Now, in hours: the hours at the reading less the time since — the worst case, as if it has been logging since —
    // times the cold's factor (RUL-cold_factor_table).
    fun now(percent: Int, drainHundredths: Int, atMillis: Long, nowMillis: Long, factor: Double = 1.0): Int {
        if (drainHundredths <= 0) return 0
        val leftMs = percent * 100L * 3_600_000L / drainHundredths - maxOf(0L, nowMillis - atMillis)
        return (maxOf(0L, leftMs) * factor / 3_600_000 + 1e-6).toInt() // a millisecond lost above is no hour
    }

    // Now, in percent (RUL-app_card_percent_now): the percent at the reading less the drain over the time since, as if it has been
    // logging since; the cold changes the hours, not the charge held.
    fun percentNow(percent: Int, drainHundredths: Int, atMillis: Long, nowMillis: Long): Int =
        maxOf(0L, percent * 100L - maxOf(0L, nowMillis - atMillis) * drainHundredths / 3_600_000L).toInt() / 100
}
