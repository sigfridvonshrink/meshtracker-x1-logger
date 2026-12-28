// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale

// How times read on the screen: what is left, when it runs out, when something happened.
object Format {
    // The day of a UTC second as the phone's zone has it (RUL-app_dates_local): every date shown is the day here.
    fun localDay(utcSeconds: Long, zone: java.time.ZoneId = java.time.ZoneId.systemDefault()): java.time.LocalDate =
        java.time.Instant.ofEpochSecond(utcSeconds).atZone(zone).toLocalDate()

    fun left(ms: Long): String {
        if (ms <= 0) return "run out"
        val h = ms / 3_600_000
        return when {
            h >= 24 -> "${h / 24} d ${h % 24} h"
            h >= 1 -> "$h h ${ms / 60_000 % 60} min"
            else -> "${maxOf(1, ms / 60_000)} min"
        }
    }

    fun until(atMillis: Long, nowMillis: Long, zone: ZoneId = ZoneId.systemDefault()): String {
        val t = Instant.ofEpochMilli(atMillis).atZone(zone)
        val days = t.toLocalDate().toEpochDay() - Instant.ofEpochMilli(nowMillis).atZone(zone).toLocalDate().toEpochDay()
        val hm = t.format(DateTimeFormatter.ofPattern("HH:mm"))
        return when (days) {
            0L -> "today $hm"
            1L -> "tomorrow $hm"
            in 2..6 -> t.format(DateTimeFormatter.ofPattern("EEE", Locale.getDefault())) + " $hm"
            else -> t.format(DateTimeFormatter.ofPattern("EEE d MMM", Locale.getDefault())) + ", $hm"
        }
    }

    // A morning start: "today, Sun 07:30" / "tomorrow, Mon 07:30" (with `weekday`), "tomorrow, 07:30", else
    // "Fri 25 Dec, 07:30".
    fun start(atMillis: Long, nowMillis: Long, weekday: Boolean, zone: ZoneId = ZoneId.systemDefault()): String {
        val t = Instant.ofEpochMilli(atMillis).atZone(zone)
        val days = t.toLocalDate().toEpochDay() - Instant.ofEpochMilli(nowMillis).atZone(zone).toLocalDate().toEpochDay()
        val hm = t.format(DateTimeFormatter.ofPattern("HH:mm"))
        val wd = if (weekday) t.format(DateTimeFormatter.ofPattern("EEE", Locale.getDefault())) + " " else ""
        return when (days) {
            0L -> "today, $wd$hm"
            1L -> "tomorrow, $wd$hm"
            else -> t.format(DateTimeFormatter.ofPattern("EEE d MMM", Locale.getDefault())) + ", $hm"
        }
    }

    // A day heading in the sync log: Today, Yesterday, else the weekday's name — with the date a week back, where the
    // weekday is today's.
    fun dayHeading(atMillis: Long, nowMillis: Long, zone: ZoneId = ZoneId.systemDefault()): String {
        val d = Instant.ofEpochMilli(atMillis).atZone(zone).toLocalDate()
        val today = Instant.ofEpochMilli(nowMillis).atZone(zone).toLocalDate()
        return when {
            d == today -> "Today"
            d == today.minusDays(1) -> "Yesterday"
            d.isAfter(today.minusDays(7)) -> d.format(DateTimeFormatter.ofPattern("EEEE", Locale.getDefault()))
            else -> d.format(DateTimeFormatter.ofPattern("EEEE d MMM", Locale.getDefault()))
        }
    }

    fun ago(atMillis: Long, nowMillis: Long, zone: ZoneId = ZoneId.systemDefault()): String {
        val t = Instant.ofEpochMilli(atMillis).atZone(zone)
        val today = Instant.ofEpochMilli(nowMillis).atZone(zone).toLocalDate()
        val hm = t.format(DateTimeFormatter.ofPattern("HH:mm"))
        val d: LocalDate = t.toLocalDate()
        return when {
            d == today -> "Today $hm"
            d == today.minusDays(1) -> "Yesterday $hm"
            d.isAfter(today.minusDays(7)) -> t.format(DateTimeFormatter.ofPattern("EEE", Locale.getDefault())) + " $hm"
            else -> t.format(DateTimeFormatter.ofPattern("d MMM", Locale.getDefault())) + " $hm"
        }
    }

    // The same within a sentence: "today 21:34", "yesterday 21:34"; a weekday or a month keeps its capital.
    fun mid(atMillis: Long, nowMillis: Long, zone: ZoneId = ZoneId.systemDefault()): String =
        ago(atMillis, nowMillis, zone).let { if (it.startsWith("Today ") || it.startsWith("Yesterday ")) it.replaceFirstChar { c -> c.lowercase() } else it }

    fun ofMinute(minute: Int) = "%02d:%02d".format(Locale.ROOT, minute / 60, minute % 60)

    fun seconds(ms: Long) = "%.1f s".format(Locale.ROOT, ms / 1000.0)

    fun size(bytes: Long) = when {
        bytes >= 1024 * 1024 -> "%.1f MB".format(Locale.ROOT, bytes / 1048576.0)
        bytes >= 1024 -> "${(bytes + 512) / 1024} KB"
        else -> "$bytes B"
    }

    // The hours a chart's height runs over: the values, and never less than 10 % on either side of their middle, so that a
    // change of an hour in many reads as one.
    fun chartRange(values: List<Int>): Pair<Float, Float> {
        val mid = (values.min() + values.max()) / 2f
        return minOf(values.min().toFloat(), mid * 0.9f) to maxOf(values.max().toFloat(), mid * 1.1f)
    }
}

// The X1 and this phone (RUL-app_x1_pairing_state, RUL-app_pairing_not_finished): associated is not yet bonded — a PIN refused or never typed, or the bond removed in
// Android's own settings. UNKNOWN: associated, the bond not to be read, for want of "Nearby devices" or with Bluetooth all off,
// when Android calls every device not bonded.
// What the phone's Bluetooth can do, which its switch alone does not tell (RUL-app_goes_by_low_energy_not_switch): switched off, Android may
// keep the low-energy side running for its own scanning, and the X1 is then seen and synced as with it on.
enum class Radio {
    OFF, LOW_ENERGY, ON;

    val reachesX1 get() = this != OFF

    companion object {
        fun of(switchedOn: Boolean, lowEnergy: Boolean) = when {
            switchedOn -> ON
            lowEnergy -> LOW_ENERGY
            else -> OFF
        }
    }
}

enum class Pairing {
    NONE, UNFINISHED, PAIRED, UNKNOWN;

    companion object {
        fun of(associated: Boolean, nearby: Boolean, bluetoothOn: Boolean, bonded: Boolean) = when {
            !associated -> NONE
            !nearby || !bluetoothOn -> UNKNOWN
            bonded -> PAIRED
            else -> UNFINISHED
        }
    }
}

// What the app needs of Android, in the order asked (RUL-fallback_scan, RUL-battery_setting_not_asked, RUL-position_from_coarse_location, RUL-location_not_always_time_alone, RUL-app_note_push_failed, RUL-app_note_one_per_charge), each with what it is for.
enum class Need(val title: String, val why: String) {
    NEARBY("Nearby devices", "Without it the app cannot reach the X1 at all."),
    NOTIFICATIONS("Notifications", "A failed sync and the X1's charge are told there."),
    PLACE("Approximate location", "For the X1's fast start and the forecast, which tells the hours left in the cold. Rounded to about 10 km; never the precise one."),
    PLACE_ALWAYS("Location all the time", "The sync runs with the app closed: Android then gives the location only if it is allowed all the time."),
}

// The words the screen shows, apart from Android.
object Words {
    fun state(allowed: Boolean) = if (allowed) "allowed" else "not allowed yet"

    // The X1's card beside the dial (RUL-app_dial_no_files, RUL-app_dial_synced_no_files): `first`, when the first file on the X1 runs out, null with none
    // known there; `left`, the time to it; `lastSync`, the last push that worked, 0 none.
    fun orbitsTitle(first: Long?, left: Long, lastSync: Long) = when {
        first == null && lastSync > 0 -> "No orbits on the X1"
        first == null -> "Not synced yet"
        left <= 0 -> "Orbits run out"
        left < 12 * 3_600_000 -> "Orbits running out"
        else -> "Orbits fresh"
    }

    fun orbitsText(first: Long?, left: Long, lastSync: Long, now: Long) = when {
        first == null && lastSync > 0 -> "The phone had none to give. It fetches them when it has the internet, and gives them at the next sync"
        first == null -> "Double-click the X1 near the phone to sync"
        left <= 0 -> "It starts slowly until synced. Double-click the X1 near the phone to sync"
        else -> "Fast starts until ${Format.until(first, now)} — when the first file runs out"
    }

    // Under the nag's checkbox while it is unticked (RUL-app_nag_unticked_line): which charge it is off for, and when it comes
    // back (RUL-app_nag_ticks_itself). `onCable`: the X1 on the cable at its last push.
    fun nagOff(nagOn: Boolean, onCable: Boolean): String? = when {
        nagOn -> null
        onCable -> "Off for this charge. It ticks itself again when the X1 is full or unplugged."
        else -> "Off for the next charge. It ticks itself again when that charge ends."
    }

    // The fallback wake (RUL-fallback_scan) by Scan.start's answer: null while it runs, with no X1 to look for, or not known yet.
    fun wake(scan: String): String? = when {
        scan.startsWith("on") || scan in listOf("", "off", "not paired", "low energy only") -> null
        scan == "no scan permission" -> "Background wake-up is off: allow Nearby devices"
        scan == "Bluetooth off" -> "Background wake-up is off: Bluetooth is off"
        else -> "Background wake-up is off: Android refused it. Close the app and open it again"
    }

    // Android's own watching (RUL-watching_refused_twice_told): null unless it was refused a few times in a row.
    fun watch(fails: Int): String? = if (fails < Watch.TELL_AT) null else "Android refuses to watch for the X1: only the app's scan notices it"

    // Android 16 lets the app remove Android's bond with the X1; before it only the phone's Bluetooth settings can (RUL-app_unpairing_bond_before_16).
    val REMOVES_BOND = android.os.Build.VERSION.SDK_INT >= 36
    fun unpairBond(removes: Boolean) = if (removes) "The pairing goes from the phone's Bluetooth settings too." else UNPAIR_FORGET
    const val UNPAIR_FORGET = "The X1 stays in the phone's Bluetooth settings: forget it there too."
    const val UNPAIR_NEEDS = "Switch Bluetooth on and allow Nearby devices, then unpair: only then can the pairing go from the phone's Bluetooth settings too."

    // Why Android's chooser gave no X1: its own reason, some of them codes such as "discovery_timeout".
    const val NOT_FOUND = "No X1 was found: double-click it on its cable, then try again."
    fun notPaired(reason: String?): String = when {
        reason.isNullOrBlank() || "timeout" in reason.lowercase() -> NOT_FOUND
        "reject" in reason.lowercase() || "cancel" in reason.lowercase() -> "The pairing was cancelled."
        else -> "The pairing did not work ($reason). Double-click the X1 on its cable, then try again."
    }

    // What a change to the morning start waits for (RUL-app_morning_change_waits, RUL-app_morning_still_switches_on): `onX1`, the setting as the X1 last took it, null when not known.
    fun morningWaits(s: MorningSetting, onX1: MorningSetting?, lastOkSync: Long, nowMillis: Long, zone: ZoneId): List<String> {
        if (s.changedMillis <= lastOkSync) return emptyList()
        val still = onX1?.takeIf { lastOkSync > 0 && !Morning.active(s, nowMillis, zone) && Morning.active(it, nowMillis, zone) }
        return listOfNotNull("Reaches the X1 at its next sync", still?.let { "Until then the X1 still switches on at ${Format.ofMinute(it.startMinute)}" })
    }

    // A sync's tiles. The record says whether the time and the place were sent, also of a sync that failed. One kept by version 1
    // says "not sent" of every failed sync: with the X1's battery, which comes in its answer to the header, the time was sent all
    // the same, and the place is not known. The files of a sync cut off after that answer are not known; before it none are sent.
    private fun answered(p: PushRecord) = p.battery != null || p.charge != null
    fun time(p: PushRecord) = if (p.timeSent || answered(p)) "sent" else "not sent"
    fun place(p: PushRecord) = when { p.placeSent -> "sent, 0.1°"; !p.timeSent && answered(p) -> "not known"; else -> "not sent" }
    fun files(p: PushRecord) = when {
        p.files.isNotEmpty() -> "${p.files.size} sent"
        p.ok || (p.timeSent && !p.cut) -> "none needed"
        answered(p) -> "not known"
        else -> "not sent"
    }

    // What the last look at MediaTek's server failed by, one for each of its three files: said once, in plain words.
    fun downloadProblem(kept: String): String = kept.split("; ").map { m ->
        val l = m.lowercase()
        when {
            "unable to resolve host" in l || "unreachable" in l || "enetunreach" in l || "enetdown" in l -> "No network"
            "timeout" in l || "timed out" in l || "failed to connect" in l -> "MediaTek's server did not answer"
            else -> m
        }
    }.distinct().joinToString("; ")

    // The last look that failed, with when it was; `whenText` null: not kept.
    fun lastAttempt(kept: String, whenText: String?) = "${downloadProblem(kept)}" + (whenText?.let { ", $it" } ?: "")

    fun downloaded(ok: Boolean, newer: Boolean, problem: String?) = when {
        ok && newer -> "Newer orbits downloaded. The X1 has them at its next sync."
        ok -> "The orbits on the phone are the newest."
        else -> "The orbits could not be checked. ${downloadProblem(problem ?: "Try again later")}."
    }
}
