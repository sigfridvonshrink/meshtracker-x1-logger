// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.time.Instant
import java.time.LocalDate
import java.time.LocalTime
import java.time.ZoneId
import java.time.ZonedDateTime

// The morning start as the user set it. `days`: the last count of starts chosen, used again when it is switched on.
// `lastDay`: the local date of the last start, in days since 2000-01-01. `changedMillis`: when it last changed.
data class MorningSetting(
    val on: Boolean = false,
    val startMinute: Int = Morning.DEFAULT_MINUTE,
    val lastDay: Int = 0,
    val days: Int = Morning.DEFAULT_DAYS,
    val changedMillis: Long = 0,
)

// What the header carries of it: all zero when off. `changeUtcSeconds`: the zone's next clock change, 0 with none known, and
// `offsetAfterMinutes` the UTC offset after it: the X1 keeps the start at the same local time through it.
data class MorningBlock(
    val on: Boolean, val startMinute: Int, val utcOffsetMinutes: Int, val lastDay: Int,
    val changeUtcSeconds: Long = 0, val offsetAfterMinutes: Int = 0,
) {
    companion object {
        val OFF = MorningBlock(false, 0, 0, 0)
    }
}

// The morning start's dates, in the phone's local time. "For the next N days" is N starts in total: the first at the
// next time the start time comes (today if not yet passed, else tomorrow), the last N - 1 days after it.
object Morning {
    const val DEFAULT_MINUTE = 7 * 60 + 30
    const val DEFAULT_DAYS = 5
    const val MIN_DAYS = 1
    const val MAX_DAYS = 60
    private const val EPOCH_DAY_2000 = 10_957L // LocalDate.of(2000, 1, 1).toEpochDay()

    fun day2000(d: LocalDate) = (d.toEpochDay() - EPOCH_DAY_2000).toInt()
    fun dateOf(day2000: Int): LocalDate = LocalDate.ofEpochDay(day2000 + EPOCH_DAY_2000)

    private fun at(d: LocalDate, minute: Int, zone: ZoneId): ZonedDateTime = d.atTime(LocalTime.of(minute / 60, minute % 60)).atZone(zone)

    // The next start: today when its time is still ahead, else tomorrow.
    fun next(startMinute: Int, nowMillis: Long, zone: ZoneId): ZonedDateTime {
        val today = Instant.ofEpochMilli(nowMillis).atZone(zone).toLocalDate()
        val t = at(today, startMinute, zone)
        return if (t.toInstant().toEpochMilli() > nowMillis) t else at(today.plusDays(1), startMinute, zone)
    }

    fun lastDayFor(startMinute: Int, days: Int, nowMillis: Long, zone: ZoneId) =
        day2000(next(startMinute, nowMillis, zone).toLocalDate()) + days - 1

    // The starts still to come, the next one included; 0 when off or when the last start has passed.
    fun remaining(s: MorningSetting, nowMillis: Long, zone: ZoneId): Int =
        if (!s.on) 0 else maxOf(0, s.lastDay - day2000(next(s.startMinute, nowMillis, zone).toLocalDate()) + 1)

    fun active(s: MorningSetting, nowMillis: Long, zone: ZoneId) = remaining(s, nowMillis, zone) >= 1

    fun lastStart(s: MorningSetting, zone: ZoneId): ZonedDateTime = at(dateOf(s.lastDay), s.startMinute, zone)

    // Switched on: the last count chosen, from the next start.
    fun switchOn(s: MorningSetting, nowMillis: Long, zone: ZoneId) =
        s.copy(on = true, lastDay = lastDayFor(s.startMinute, s.days, nowMillis, zone), changedMillis = nowMillis)

    fun switchOff(s: MorningSetting, nowMillis: Long) = s.copy(on = false, changedMillis = nowMillis)

    // A new count of starts, from the next start.
    fun withDays(s: MorningSetting, days: Int, nowMillis: Long, zone: ZoneId): MorningSetting {
        val n = days.coerceIn(MIN_DAYS, MAX_DAYS)
        return s.copy(days = n, lastDay = lastDayFor(s.startMinute, n, nowMillis, zone), changedMillis = nowMillis)
    }

    // A new start time keeps the count of starts still to come, counted from the new time's next start.
    fun withMinute(s: MorningSetting, minute: Int, nowMillis: Long, zone: ZoneId): MorningSetting {
        val n = remaining(s, nowMillis, zone).takeIf { it >= 1 } ?: s.days
        return s.copy(startMinute = minute, lastDay = lastDayFor(minute, n, nowMillis, zone), changedMillis = nowMillis)
    }

    // The header's block at `nowMillis`: the phone's UTC offset at that moment (local minus UTC, in minutes), and
    // the zone's next change after it, none for a zone without one.
    fun block(s: MorningSetting, nowMillis: Long, zone: ZoneId): MorningBlock {
        if (!active(s, nowMillis, zone)) return MorningBlock.OFF
        val now = Instant.ofEpochMilli(nowMillis)
        val change = zone.rules.nextTransition(now)
        return MorningBlock(
            true, s.startMinute, zone.rules.getOffset(now).totalSeconds / 60, s.lastDay,
            change?.toEpochSecond() ?: 0L, (change?.offsetAfter?.totalSeconds ?: 0) / 60,
        )
    }
}
