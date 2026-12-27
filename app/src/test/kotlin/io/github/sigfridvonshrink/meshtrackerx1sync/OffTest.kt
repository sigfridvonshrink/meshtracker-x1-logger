// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

// The charge lost a month while off (its times: LearningTest), and the battery card's count-down paused while off.
class OffTest {
    private val t0 = 1_766_102_400_000L
    private val day = 86_400_000L
    private val hour = 3_600_000L
    private val onBattery = X1Battery(3800, 64, 8 or 16, 164)
    private fun told(cause: Int, onRest: Int = X1Charge.NONE_U8, lastEnd: Int = X1Charge.NONE_U8, since: Int = X1Charge.NONE_U16) =
        X1Charge(cause, 52, 0, 89, 180, 4160, lastEnd, 0, since, onRest)

    // TST-while_off_per_month: The line's words are "While off" with the percent lost a month, the days off and how many times. Verifies RUL-app_card_while_off, RUL-app_while_off_after_14_days.
    @Test fun perMonthAndThreshold() {
        assertNull(Off.perMonth(OffTime(1.0, 10.0, 1))) // 10 days off seen: not yet
        assertNull(Off.perMonth(BatteryFacts.NONE.off))
        assertEquals(30.0 / 14, Off.perMonth(OffTime(1.0, 14.0, 1))!!, 1e-9) // 14 days: shown, 30 days a month
        assertEquals("While off: about 1.7 % lost a month (70 days off, 2 times)", Off.words(Off.perMonth(OffTime(4.0, 70.0, 2))!!, 70.0, 2))
        assertEquals("While off: about 2.1 % lost a month (14 days off, once)", Off.words(30.0 / 14, 14.0, 1))
    }

    // After a push at the switch-off, no count-down while off: "Off since 22:10 at 64 %".
    // TST-count_down_pause: The hours fall by 3 in 3 h of logging, and after a switch-off's push there is no count, 3 or 300 days later (with the logger off likewise: a check under TST-card_hours_in_the_cold). Verifies RUL-app_card_counts_while_logging.
    @Test fun countDownPause() {
        val at = t0
        assertEquals(BatteryNow.Off(at, 64), Off.now(onBattery, told(X1Charge.CAUSE_SWITCH_OFF), at, at + 3 * day))
        assertEquals(BatteryNow.Off(at, 64), Off.now(onBattery, told(X1Charge.CAUSE_SWITCH_OFF), at, at + 300 * day))
        assertEquals(BatteryNow.Left(39 - 3, 59), Off.now(onBattery, told(X1Charge.CAUSE_BUTTON), at, at + 3 * hour)) // 64 / 1.64 = 39
        assertEquals(BatteryNow.Left(39, 64), Off.now(onBattery, null, at, at))
        assertEquals(BatteryNow.OnCable(true), Off.now(onBattery.copy(flags = 3), told(X1Charge.CAUSE_SWITCH_OFF), at, at))
        assertEquals(BatteryNow.OnCable(false), Off.now(onBattery.copy(flags = 1), told(X1Charge.CAUSE_PLUG), at, at))
    }
}
