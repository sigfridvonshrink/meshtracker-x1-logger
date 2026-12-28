// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.app.AlarmManager
import android.app.PendingIntent
import android.companion.AssociationInfo
import android.companion.CompanionDeviceManager
import android.companion.ObservingDevicePresenceRequest
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Build

// Android's watching for the X1, begun at the pairing, begun anew (RUL-watching_again_after_90_s, RUL-watching_again_in_download_job, RUL-watching_again_at_app_open): 90 s after each window, in each download job, and
// when the app opens if none worked for 6 h. Android then starts its own scan again, which may have ended without a word.
object Watch {
    const val AFTER_MS = 90_000L // the X1 shows itself 60 s at most
    const val GONE_MS = 75_000L // not seen for this long, its window is over
    const val TELL_AT = 2 // failures in a row before the screen says so

    // Never while the X1 may be showing itself: Android's scan, begun anew then, would miss its going.
    fun mustWait(nowMillis: Long, seenMillis: Long, pushing: Boolean) = pushing || nowMillis - seenMillis in 0 until GONE_MS

    fun due(nowMillis: Long, watchedMillis: Long) = nowMillis - watchedMillis !in 0 until Downloads.EVERY_MS

    private fun intent(c: Context) = PendingIntent.getBroadcast(
        c, 3, Intent(c, WatchReceiver::class.java), PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
    )

    // An alarm, since Android may end the app before: inexact, allowed while idle. A later one takes its place.
    fun later(c: Context) = c.getSystemService(AlarmManager::class.java)
        .setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, System.currentTimeMillis() + AFTER_MS, intent(c))

    fun stop(c: Context) {
        c.getSystemService(AlarmManager::class.java).cancel(intent(c))
        Store(c).watched(0, 0)
    }

    // Android 16 is asked by the pairing, Android 13 to 15 by the X1's address (RUL-watching_asked_by_address_before_16).
    fun observe(cdm: CompanionDeviceManager, a: AssociationInfo) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.BAKLAVA) {
            cdm.startObservingDevicePresence(ObservingDevicePresenceRequest.Builder().setAssociationId(a.id).build())
        } else {
            @Suppress("DEPRECATION")
            cdm.startObservingDevicePresence(address(a))
        }
    }

    fun unobserve(cdm: CompanionDeviceManager, a: AssociationInfo) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.BAKLAVA) {
            cdm.stopObservingDevicePresence(ObservingDevicePresenceRequest.Builder().setAssociationId(a.id).build())
        } else {
            @Suppress("DEPRECATION")
            cdm.stopObservingDevicePresence(address(a))
        }
    }

    private fun address(a: AssociationInfo) = a.deviceMacAddress?.toString()?.uppercase() ?: throw IllegalStateException("a pairing without an address")

    @Synchronized
    fun again(c: Context) {
        val cdm = c.getSystemService(CompanionDeviceManager::class.java)
        val all = cdm.myAssociations
        if (all.isEmpty()) return
        val now = System.currentTimeMillis()
        if (all.any { mustWait(now, Store.ofPairing(c, it.id).lastSeenMillis, PushService.pushing) }) return later(c)
        var ok = true
        for (a in all) {
            try { unobserve(cdm, a) } catch (_: Exception) {}
            // Whatever became of the stop: watching already, Android does nothing.
            try { observe(cdm, a) } catch (_: Exception) { ok = false }
        }
        val store = Store(c)
        if (ok) return store.watched(now, 0)
        val fails = store.watchFails + 1
        store.watched(0, fails)
        if (fails <= TELL_AT) later(c) // then with the next push, job or opening
    }
}

class WatchReceiver : BroadcastReceiver() {
    override fun onReceive(c: Context, i: Intent) = Watch.again(c)
}
