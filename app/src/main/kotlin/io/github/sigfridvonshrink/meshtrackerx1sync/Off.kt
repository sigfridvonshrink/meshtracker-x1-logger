// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

// What the battery card leads with (RUL-app_card_leads_with_now, RUL-app_card_off_since, RUL-app_card_hours_left): off since a switch-off's push, on the cable, or the hours counted down.
sealed class BatteryNow {
    data class Off(val sinceMillis: Long, val percent: Int) : BatteryNow()
    data class OnCable(val charging: Boolean) : BatteryNow()
    data class Left(val hours: Int, val percent: Int, val cold: Int? = null, val coldHours: Int = hours) : BatteryNow() {
        // "about 49 h", then "41 h at −5 °C today" on the line under it (RUL-app_card_cold_hours, RUL-app_card_plain_hours_alone); null at 20 °C or above, or with no forecast.
        fun coldWords() = cold?.takeIf { it < 20 && hours > 0 }?.let { (if (coldHours < 1) "empty" else "$coldHours h") + " at ${Cold.words(it)} today" }
    }
}

object Off {
    const val SHOWN_AFTER_DAYS = 14.0 // the self-discharge shown once this many days off have been seen
    const val MONTH_DAYS = 30.0

    // Switched off, or unplugged while off: nothing is used, and nothing counted down.
    private fun still(b: X1Battery, c: X1Charge?) = !b.logger || c?.cause == X1Charge.CAUSE_SWITCH_OFF

    // The hours of logging left now, the one count the battery card and its warning go by: less the time since the reading
    // only while logging, times the factor of `cold` when there is a forecast (RUL-cold_factor_table).
    fun hours(b: X1Battery, c: X1Charge?, atMillis: Long, nowMillis: Long, cold: Int? = null) =
        Hours.now(b.percent, b.drainHundredths, atMillis, if (still(b, c)) atMillis else nowMillis, Cold.factor((cold ?: 20).toDouble()))

    // The battery card's now.
    fun now(b: X1Battery, c: X1Charge?, atMillis: Long, nowMillis: Long, cold: Int? = null): BatteryNow = when {
        b.plugged -> BatteryNow.OnCable(b.charging)
        still(b, c) -> BatteryNow.Off(atMillis, b.percent)
        else -> BatteryNow.Left(hours(b, c, atMillis, nowMillis), Hours.percentNow(b.percent, b.drainHundredths, atMillis, nowMillis), cold, hours(b, c, atMillis, nowMillis, cold))
    }

    // "While off: about 1.2 % lost a month (31 days off, 4 times)".
    fun words(perMonth: Double, days: Double, times: Int) =
        "While off: about ${"%.1f".format(java.util.Locale.ROOT, perMonth)} % lost a month (${days.toInt()} days off, " +
            (if (times == 1) "once" else "$times times") + ")"

    // The whole loss over the whole time (Learning.off).
    fun perMonth(o: OffTime): Double? = if (o.days < SHOWN_AFTER_DAYS) null else o.lost / o.days * MONTH_DAYS
}
