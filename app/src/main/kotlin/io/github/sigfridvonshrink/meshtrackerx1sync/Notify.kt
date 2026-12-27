// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.app.AlarmManager
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.companion.CompanionDeviceManager
import android.os.Bundle
import java.time.Instant
import java.time.ZoneId

// The channels: the push's own while it runs (Android requires one for a foreground service; silent, a few
// seconds), a failed push's, and the X1's charge, heard, shown without a sound, or silent — one notification a charge, updated in place (RUL-app_note_service_silent, RUL-app_note_push_failed, RUL-app_note_one_per_charge).
object Notify {
    const val RUNNING = "running"
    const val FAILED = "failed"
    const val CHARGE = "charge"
    const val CHARGE_SHOWN = "charge shown" // pops up on the screen, neither rings nor vibrates
    const val CHARGE_QUIET = "charge quiet" // in the list only
    const val RUNNING_ID = 1
    private const val FAILED_ID = 2
    private const val CHARGE_ID = 3

    fun channels(c: Context) {
        val nm = c.getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(RUNNING, "Sync running", NotificationManager.IMPORTANCE_MIN))
        nm.createNotificationChannel(NotificationChannel(FAILED, "Sync failed", NotificationManager.IMPORTANCE_DEFAULT))
        nm.createNotificationChannel(NotificationChannel(CHARGE, "The X1's charge", NotificationManager.IMPORTANCE_HIGH))
        nm.createNotificationChannel(NotificationChannel(CHARGE_SHOWN, "The X1's charge, shown without a sound", NotificationManager.IMPORTANCE_HIGH).apply {
            setSound(null, null); enableVibration(false) // of high importance for the pop-up alone
        })
        nm.createNotificationChannel(NotificationChannel(CHARGE_QUIET, "The X1's charge, silent", NotificationManager.IMPORTANCE_LOW))
    }

    private fun open(c: Context) = PendingIntent.getActivity(
        c, 0, Intent(c, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
    )

    fun running(c: Context): Notification = Notification.Builder(c, RUNNING)
        .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
        .setContentTitle("Syncing the X1")
        .setContentIntent(open(c))
        .build()

    fun failed(c: Context, f: Failure) {
        channels(c)
        val n = Notification.Builder(c, FAILED)
            .setSmallIcon(android.R.drawable.stat_notify_error)
            .setContentTitle("The X1 was not synced")
            .setContentText(f.notice)
            .setStyle(Notification.BigTextStyle().bigText(f.notice))
            .setContentIntent(open(c))
            .setAutoCancel(true)
            .build()
        c.getSystemService(NotificationManager::class.java).notify(FAILED_ID, n)
    }

    fun clearFailed(c: Context) = c.getSystemService(NotificationManager::class.java).cancel(FAILED_ID)

    // The phone not in Do Not Disturb: the X1's leave to make a noise (RUL-msg_01_leave_noise), and the 80 % notification's sound.
    fun noiseAllowed(c: Context) =
        c.getSystemService(NotificationManager::class.java).currentInterruptionFilter == NotificationManager.INTERRUPTION_FILTER_ALL

    // The channel each of the charge's notifications takes; the 80 % one is silent while the phone is in Do Not Disturb.
    fun channelOf(n: ChargeNote, noiseAllowed: Boolean) = when (n) {
        ChargeNote.PLUGGED -> CHARGE_SHOWN
        ChargeNote.AT_80 -> if (noiseAllowed) CHARGE else CHARGE_QUIET
        ChargeNote.REMINDER -> CHARGE
        ChargeNote.UNPLUGGED, ChargeNote.NAG_OFF -> CHARGE_QUIET
    }

    // The charge's notification, the one each step replaces; `onCable` marks one that holds only while the X1 charges
    // (clearCharging), `nagOff` adds the button "Nag off".
    fun charge(c: Context, note: ChargeNote, title: String, text: String, onCable: Boolean, nagOff: Boolean) {
        channels(c)
        // Heard or not by its channel: the same id replaces the one before whichever channel either is on.
        val b = Notification.Builder(c, channelOf(note, noiseAllowed(c)))
            .setSmallIcon(android.R.drawable.ic_lock_idle_charging)
            .setContentTitle(title)
            .setContentText(text)
            .setStyle(Notification.BigTextStyle().bigText(text))
            .setContentIntent(open(c))
            .setAutoCancel(true)
            .addExtras(Bundle().apply { putBoolean(ON_CABLE, onCable) })
        if (nagOff) {
            val pi = PendingIntent.getBroadcast(
                c, 1, Intent(c, ChargeReceiver::class.java).setAction(ChargeReceiver.NAG_OFF),
                PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
            )
            b.addAction(Notification.Action.Builder(null, "Nag off", pi).build())
        }
        c.getSystemService(NotificationManager::class.java).notify(CHARGE_ID, b.build())
    }

    private const val ON_CABLE = "x1 on the cable"

    // The X1 is off the cable: what was said of its charging is over. The unplugging's own notification stays.
    fun clearCharging(c: Context) {
        val nm = c.getSystemService(NotificationManager::class.java)
        if (nm.activeNotifications.any { it.id == CHARGE_ID && it.notification.extras.getBoolean(ON_CABLE) }) nm.cancel(CHARGE_ID)
    }

    private fun reminderIntent(c: Context) = PendingIntent.getBroadcast(
        c, 2, Intent(c, ChargeReceiver::class.java).setAction(ChargeReceiver.REMIND),
        PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
    )

    // The phone's own reminder, 10 min after the estimate: inexact, allowed while idle — no exact-alarm permission.
    fun scheduleReminder(c: Context, atMillis: Long) =
        c.getSystemService(AlarmManager::class.java).setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, atMillis, reminderIntent(c))

    fun cancelReminder(c: Context) = c.getSystemService(AlarmManager::class.java).cancel(reminderIntent(c))
}

// What a notification of the charge tells: at the plug, at 80 %, the phone's own reminder, at the unplugging, after "Nag off".
enum class ChargeNote { PLUGGED, AT_80, REMINDER, UNPLUGGED, NAG_OFF }

// The charge, as each push tells it (RUL-app_note_one_per_charge, RUL-app_reminder, RUL-app_nag_ticks_itself): the notification's next step, the phone's reminder, the charges
// and the drain kept, and the nag ticking itself again.
object ChargeFlow {
    // The estimate the phone's reminder goes by, null when none is to be given: with the logger on the X1 asks for nothing at
    // 80 % (`spec/firmware.md` RUL-nag_until_unplugging, RUL-ask_at_80), so its silence says nothing.
    fun toRemind(etaMillis: Long?, b: X1Battery?): Long? = etaMillis.takeIf { b?.logger != true }

    // The charge's state once a push told `b`: on the cable with the logger on, the reminder is owed no more, for the same reason.
    // For good: the logger off again brings nothing back, the estimate from the plug being stale by then. Off the cable no
    // charge is under way, whether or not its unplugging was heard of (RUL-app_charge_over_off_cable): kept, it would tick
    // the nag again when it is next unticked for the charge to come.
    fun afterPush(s: ChargeState, b: X1Battery?): ChargeState = when {
        b?.plugged == false -> ChargeState()
        b?.plugged == true && b.logger -> s.copy(etaMillis = 0)
        else -> s
    }

    // When a reminder not yet given is due; null when none is owed.
    fun owed(s: ChargeState): Long? =
        if (s.plugMillis == 0L || s.etaMillis == 0L || s.word || s.reminded) null else s.etaMillis + Charge.REMIND_AFTER_MS

    // Android drops its alarms at a reboot; one whose time passed meanwhile is given at once.
    fun booted(c: Context) {
        if (c.getSystemService(CompanionDeviceManager::class.java).myAssociations.isEmpty()) return
        owed(Store(c).chargeState)?.let { Notify.scheduleReminder(c, it) }
    }

    // At the unpairing: nothing more will be heard of the charge under way.
    fun unpaired(c: Context, store: Store) {
        Notify.cancelReminder(c)
        Notify.clearCharging(c)
        store.chargeState = ChargeState()
    }

    fun told(c: Context, store: Store, b: X1Battery?, ch: X1Charge?, pushMillis: Long) {
        val zone = ZoneId.systemDefault()
        if (ch == null) return
        if (store.cyclesSinceMillis == 0L) store.cyclesSinceMillis = pushMillis
        if (Charge.reticks(store.nagOn, store.nagChangedMillis, b, ch, pushMillis, store.chargeState.plugMillis)) store.setNag(true, pushMillis)
        val nagOn = store.nagOn
        val drain = b?.drainHundredths ?: 0

        if (Charge.isWord(ch, b)) {
            val s = store.chargeState
            if (s.plugMillis != 0L && !s.word) store.chargeState = s.copy(word = true)
            Notify.cancelReminder(c)
        }
        val s = store.chargeState
        val after = afterPush(s, b)
        if (after != s) { store.chargeState = after; Notify.cancelReminder(c) }
        when {
            ch.cause == X1Charge.CAUSE_PLUG && b?.plugged != false -> {
                val plug = Charge.plugMillis(ch, pushMillis)
                val eta = Charge.etaMillis(plug, ch.before, ch.rateSeconds)
                val remind = toRemind(eta, b)
                store.chargeState = ChargeState(plug, remind ?: 0L)
                Notify.charge(c, ChargeNote.PLUGGED, Charge.plugTitle(eta, b?.percentWords ?: "${ch.before} %", zone), Charge.plugText(ch, eta, pushMillis), onCable = true, nagOff = nagOn)
                if (remind != null) Notify.scheduleReminder(c, remind + Charge.REMIND_AFTER_MS) else Notify.cancelReminder(c)
            }
            ch.cause == X1Charge.CAUSE_AT_80 ->
                Notify.charge(c, ChargeNote.AT_80, "X1 at 80 % — unplug it", Charge.at80Text(ch, Notify.noiseAllowed(c), nagOn), onCable = true, nagOff = nagOn)
        }
        var unplugTold = false
        Charge.lastCharge(ch, b, pushMillis)?.let { r ->
            // Told at the unplugging and at every push after it until the next plug: kept once, notified once; a push
            // at the switch-off notifies nothing.
            if (store.addCharge(r) && pushMillis - r.unpluggedMillis < 12 * 3_600_000L && ch.cause != X1Charge.CAUSE_SWITCH_OFF) {
                store.chargeState = ChargeState()
                Notify.charge(c, ChargeNote.UNPLUGGED, Charge.unplugTitle(r, drain), Charge.summary(r, withRate = false), onCable = false, nagOff = false)
                unplugTold = true
            }
        }
        if (b?.plugged == false && !unplugTold) Notify.clearCharging(c)
    }
}

// "Nag off" on the charge's notification, and the phone's own reminder past the estimate.
class ChargeReceiver : BroadcastReceiver() {
    override fun onReceive(c: Context, i: Intent) {
        val store = Store(c)
        when (i.action) {
            NAG_OFF -> {
                store.setNag(false, System.currentTimeMillis())
                Notify.charge(
                    c, ChargeNote.NAG_OFF, "No nag this charge",
                    Charge.NAG_OFF_TEXT,
                    onCable = true, nagOff = false,
                )
            }
            REMIND -> {
                val s = store.chargeState
                // Only one still owed: once, with no word of 80 % or of the unplugging, no logging on the cable; and not while the nag is unticked.
                if (ChargeFlow.owed(s) == null || !store.nagOn) return
                store.chargeState = s.copy(reminded = true)
                Notify.charge(c, ChargeNote.REMINDER, "Unplug the X1?", "It should be past 80 % (estimate from the plug; the X1 is out of reach).", onCable = true, nagOff = false)
            }
        }
    }

    companion object {
        const val NAG_OFF = "io.github.sigfridvonshrink.meshtrackerx1sync.NAG_OFF"
        const val REMIND = "io.github.sigfridvonshrink.meshtrackerx1sync.REMIND"
    }
}
