// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.json.JSONObject
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale

// The charge as the X1's `81` tells it (protocol version 3, RUL-msg_81_charge): 17 bytes after the battery.
data class X1Charge(
    val cause: Int, // what opened the window: CAUSE_*
    val before: Int, // the charge before the plug, NONE_U8 none
    val flags: Int,
    val minutesOnCable: Int, // of this charge while plugged, of the last one after
    val rateSeconds: Int, // the charging curve's seconds from empty to 80 %, over 80: a percent's on average
    val cyclesHundredths: Long,
    val lastEnd: Int, // the last charge's end, NONE_U8 none
    val lastPast80: Int, // its minutes past 80 %
    val minutesSinceUnplug: Int, // NONE_U16 none or older
    val onRest: Int = NONE_U8, // the charge read at the last switch-on, before the receiver started (RUL-switch_on_charge_at_rest); NONE_U8 none
) {
    val beforeEstimate get() = flags and 0x01 != 0
    val curveFromApp get() = flags and 0x02 != 0 // the curve in use is the app's (RUL-msg_81_charge_flags)
    val lastEndEstimate get() = flags and 0x04 != 0
    val naggingAloud get() = flags and 0x08 != 0
    val nagOff get() = flags and 0x10 != 0
    val lastCounted get() = flags and 0x20 != 0

    fun json(): JSONObject = JSONObject().put("cause", cause).put("before", before).put("flags", flags).put("cable", minutesOnCable)
        .put("rate", rateSeconds).put("cycles", cyclesHundredths).put("end", lastEnd).put("past80", lastPast80).put("since", minutesSinceUnplug).put("onRest", onRest)

    companion object {
        const val CAUSE_BUTTON = 0 // a switch-on or a double click
        const val CAUSE_MORNING = 1
        const val CAUSE_PLUG = 2
        const val CAUSE_UNPLUG = 3
        const val CAUSE_AT_80 = 4
        const val CAUSE_ASK = 5 // an ask past 80 %
        const val CAUSE_SWITCH_OFF = 6 // the window just before it switches itself off (RUL-window_at_every_switch_off)
        const val CAUSE_FULL = 7 // the charging ended, on the cable
        const val NONE_U8 = 255
        const val NONE_U16 = 65535
        const val LENGTH = 26 // `81` whole: 3 + the battery's 6 + these 17

        fun of(o: JSONObject) = X1Charge(
            o.getInt("cause"), o.getInt("before"), o.getInt("flags"), o.getInt("cable"), o.getInt("rate"), o.getLong("cycles"),
            o.getInt("end"), o.getInt("past80"), o.getInt("since"), o.optInt("onRest", NONE_U8),
        )

        // `81`'s bytes 9..25; null when shorter.
        fun of(m: ByteArray): X1Charge? {
            if (m.size < LENGTH) return null
            fun u8(i: Int) = m[i].toInt() and 0xff
            fun u16(i: Int) = u8(i) or (u8(i + 1) shl 8)
            val cycles = u16(16).toLong() or (u16(18).toLong() shl 16)
            return X1Charge(u8(9), u8(10), u8(11), u16(12), u16(14), cycles, u8(20), u16(21), u16(23), u8(25))
        }
    }
}

// One charge, once unplugged: kept two years (RUL-app_charges_two_years).
data class ChargeRecord(
    val unpluggedMillis: Long,
    val before: Int,
    val end: Int,
    val minutesOnCable: Int,
    val minutesPast80: Int,
    val counted: Boolean, // added to the cycles (a gain of 5 % or more)
    val beforeEstimate: Boolean = false,
    val endEstimate: Boolean = false,
) {
    val gain get() = end - before
    val cyclesAdded get() = if (counted) maxOf(0, gain) / 100.0 else 0.0
    val minutesPerPercent: Double? get() = if (gain > 0) minutesOnCable.toDouble() / gain else null

    fun json(): JSONObject = JSONObject().put("at", unpluggedMillis).put("before", before).put("end", end).put("cable", minutesOnCable)
        .put("past80", minutesPast80).put("counted", counted).put("beforeEst", beforeEstimate).put("endEst", endEstimate)

    companion object {
        fun of(o: JSONObject) = ChargeRecord(
            o.getLong("at"), o.getInt("before"), o.getInt("end"), o.getInt("cable"), o.getInt("past80"), o.getBoolean("counted"),
            o.optBoolean("beforeEst"), o.optBoolean("endEst"),
        )
    }
}

// The 7 days' charging (RUL-app_week_charging_card): charges and the cycles they added, the median rate, the unplugging's range (`estimate`: an end
// in it is one), the charges that went past 80 %.
data class ChargeWeek(val charges: Int, val cycles: Double, val medianMinutesPerPercent: Double?, val lowEnd: Int?, val highEnd: Int?, val past80: Int, val estimate: Boolean = false) {
    val endWords get() = if (lowEnd == null) "—" else (if (estimate) "~" else "") + (if (lowEnd == highEnd) "$lowEnd %" else "$lowEnd–$highEnd %")
    val past80Words get() = if (past80 == 1) "1 charge" else "$past80 charges"
}

// The day the drain was learnt, as a local date (epoch day), and the drain (RUL-app_drain_days_two_years, RUL-app_card_hours_over_years): one value a day, kept two years.
data class DrainDay(val epochDay: Long, val drainHundredths: Int)

object Charge {
    const val NAG_PERCENT = 80
    const val REMIND_AFTER_MS = 10 * 60_000L // the reminder, 10 min after the estimate (RUL-app_reminder)
    const val KEEP_MS = 730 * 86_400_000L // two years
    const val SAME_CHARGE_MS = 5 * 60_000L // two reports of one unplugging, from the X1's minutes

    // When the cable went in: the push less the minutes on the cable.
    fun plugMillis(c: X1Charge, pushMillis: Long) = pushMillis - c.minutesOnCable * 60_000L

    // When it should reach 80 %: the plug, then (80 − the charge before it) at the charging curve's average up to there. Null with no charge
    // known before the plug, or one already at 80.
    fun etaMillis(plugMillis: Long, before: Int, rateSeconds: Int): Long? {
        if (before == X1Charge.NONE_U8 || before >= NAG_PERCENT || rateSeconds <= 0) return null
        return plugMillis + (NAG_PERCENT - before) * rateSeconds * 1000L
    }

    // The last charge, as a push after its unplugging tells it; null while plugged or with none told.
    fun lastCharge(c: X1Charge, b: X1Battery?, pushMillis: Long): ChargeRecord? {
        if (b?.plugged == true || c.lastEnd == X1Charge.NONE_U8 || c.minutesSinceUnplug == X1Charge.NONE_U16 || c.before == X1Charge.NONE_U8) return null
        return ChargeRecord(
            pushMillis - c.minutesSinceUnplug * 60_000L, c.before, c.lastEnd, c.minutesOnCable, c.lastPast80, c.lastCounted,
            c.beforeEstimate, c.lastEndEstimate,
        )
    }

    // A charge not yet kept: none kept within a few minutes of its unplugging.
    fun isNew(r: ChargeRecord, kept: List<ChargeRecord>) = kept.none { kotlin.math.abs(it.unpluggedMillis - r.unpluggedMillis) < SAME_CHARGE_MS }

    // The nag ticks itself again when a push tells the X1 is full, or that it was unplugged after it was unticked
    // (RUL-app_nag_ticks_itself): as the X1 drops its own nag off (RUL-nag_off_to_unplugging). `chargingSince`: the plug of
    // the charge the phone holds as under way, 0 none; unticked in it and now off the cable, that charge is over, though
    // the X1 no longer says when (the unplugging's push missed, and the X1 asleep since).
    fun reticks(nagOn: Boolean, nagChangedMillis: Long, b: X1Battery?, c: X1Charge?, pushMillis: Long, chargingSince: Long = 0): Boolean {
        if (nagOn) return false
        if (b?.full == true) return true
        if (c == null) return false
        if (c.cause == X1Charge.CAUSE_UNPLUG) return true
        if (b?.plugged == false && chargingSince != 0L && nagChangedMillis >= chargingSince) return true
        val last = lastCharge(c, b, pushMillis) ?: return false
        return last.unpluggedMillis >= nagChangedMillis
    }

    // Whether a push is word of 80 % or of the unplugging: the phone's own reminder is then not needed.
    fun isWord(c: X1Charge?, b: X1Battery?) = c != null &&
        (c.cause == X1Charge.CAUSE_AT_80 || c.cause == X1Charge.CAUSE_ASK || c.cause == X1Charge.CAUSE_UNPLUG || b?.plugged == false || b?.full == true)

    fun week(charges: List<ChargeRecord>, nowMillis: Long): ChargeWeek {
        val w = charges.filter { nowMillis - it.unpluggedMillis < Store.WEEK_MS }
        val rates = w.filter { it.gain >= 5 }.mapNotNull { it.minutesPerPercent }.sorted()
        val median = when {
            rates.isEmpty() -> null
            rates.size % 2 == 1 -> rates[rates.size / 2]
            else -> (rates[rates.size / 2 - 1] + rates[rates.size / 2]) / 2
        }
        return ChargeWeek(w.size, w.sumOf { it.cyclesAdded }, median, w.minOfOrNull { it.end }, w.maxOfOrNull { it.end }, w.count { it.minutesPast80 > 0 }, w.any { it.endEstimate })
    }

    // One drain a day learnt: a value that differs from the last kept is that day's, the day's last; two years kept.
    fun addDrain(days: List<DrainDay>, epochDay: Long, drainHundredths: Int): List<DrainDay> {
        val last = days.lastOrNull()
        val kept = when {
            last != null && last.drainHundredths == drainHundredths -> days
            last != null && last.epochDay == epochDay -> days.dropLast(1) + DrainDay(epochDay, drainHundredths)
            else -> days + DrainDay(epochDay, drainHundredths)
        }
        return kept.filter { it.epochDay > epochDay - 730 }
    }

    // ---- words ----

    private fun hm(atMillis: Long, zone: ZoneId) = Instant.ofEpochMilli(atMillis).atZone(zone).format(DateTimeFormatter.ofPattern("HH:mm"))

    // "1 h 29", "45 min".
    fun duration(minutes: Int) = if (minutes >= 60) "${minutes / 60} h ${"%02d".format(Locale.ROOT, minutes % 60)}" else "$minutes min"

    fun cycles(c: Double) = "%.2f".format(Locale.ROOT, c)

    private fun before(r: ChargeRecord) = (if (r.beforeEstimate) "~" else "") + r.before
    private fun end(r: ChargeRecord) = (if (r.endEstimate) "~" else "") + r.end

    // At the plug: "X1 charging: 80 % at about 21:29" — "52 % at the plug · in 1 h 24".
    // `percentNow` in words, with its `~` (X1Battery.percentWords).
    fun plugTitle(etaMillis: Long?, percentNow: String, zone: ZoneId) =
        if (etaMillis != null) "X1 charging: 80 % at about ${hm(etaMillis, zone)}" else "X1 charging, at $percentNow"

    fun plugText(c: X1Charge, etaMillis: Long?, nowMillis: Long): String {
        val b = if (c.before == X1Charge.NONE_U8) "" else (if (c.beforeEstimate) "~" else "") + "${c.before} % at the plug"
        val inT = etaMillis?.let { "in " + duration(maxOf(0L, (it - nowMillis) / 60_000L).toInt()) }
        return listOfNotNull(b.ifEmpty { null }, inT).joinToString(" · ")
    }

    // At 80 %, told by the X1: "52 → 80 % in 1 h 24", and what the X1 does now.
    fun at80Text(c: X1Charge, noiseAllowed: Boolean, nagOn: Boolean): String {
        val gain = if (c.before == X1Charge.NONE_U8) "" else "${if (c.beforeEstimate) "~" else ""}${c.before} → 80 % in ${duration(c.minutesOnCable)}. "
        val now = when {
            !nagOn -> "It only flashes: the nag is off for this charge."
            !noiseAllowed -> "It only flashes (Do Not Disturb on), and asks again in 10 min."
            else -> "It nags from now."
        }
        return gain + now
    }

    // After "Nag off": the step first, since a collapsed notification shows one line.
    const val NAG_OFF_TEXT = "Past 80 % already: double-click the X1.\nOtherwise it hears of it at its next sync. The nag is on again once the X1 is full or unplugged."

    // At the unplugging: "X1 unplugged at 81 % · about 49 h of logging".
    fun unplugTitle(r: ChargeRecord, drainHundredths: Int) = "X1 unplugged at ${end(r)} % · " + Hours.of(r.end, drainHundredths).let { if (it < 1) "empty" else "about $it h of logging" }

    // "52 → 81 % in 1 h 29 · 5 min past 80 % · +0.29 cycles"; the sync log's line with the rate too.
    fun summary(r: ChargeRecord, withRate: Boolean): String = listOfNotNull(
        "${before(r)} → ${end(r)} % in ${duration(r.minutesOnCable)}",
        if (withRate) r.minutesPerPercent?.let { "%.1f min/%%".format(Locale.ROOT, it) } else null,
        if (r.minutesPast80 > 0) "${duration(r.minutesPast80)} past 80 %" else null,
        if (r.counted) "+${cycles(r.cyclesAdded)} cycles" else null,
    ).joinToString(" · ")

    // The sync log's ⚡ line: "⚡ 21:34 · unplugged at 81 %".
    fun logTitle(r: ChargeRecord, whenText: String) = "⚡ $whenText · unplugged at ${end(r)} %"

    // "7 months ago", "3 days ago", "today".
    fun age(fromEpochDay: Long, todayEpochDay: Long): String {
        val d = todayEpochDay - fromEpochDay
        return when {
            d <= 0 -> "today"
            d == 1L -> "yesterday"
            d < 14 -> "$d days ago"
            d < 61 -> "${d / 7} weeks ago"
            d < 730 -> "${d / 30} months ago"
            else -> "${d / 365} years ago"
        }
    }
}
