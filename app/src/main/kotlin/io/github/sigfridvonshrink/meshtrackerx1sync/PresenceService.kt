// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.companion.AssociationInfo
import android.companion.CompanionDeviceService
import android.companion.DevicePresenceEvent
import android.os.Build
import androidx.annotation.RequiresApi

// Android binds this when the paired X1 shows itself (RUL-android_starts_app): its first "appeared" starts the push (RUL-push_at_first_wake).
class PresenceService : CompanionDeviceService() {
    @RequiresApi(Build.VERSION_CODES.BAKLAVA)
    override fun onDevicePresenceEvent(event: DevicePresenceEvent) {
        if (event.event == DevicePresenceEvent.EVENT_BLE_APPEARED) appeared(event.associationId)
    }

    // Android 13 to 15 tell it this way (RUL-watching_asked_by_address_before_16); Android 16 by the event above alone.
    @Suppress("OVERRIDE_DEPRECATION")
    override fun onDeviceAppeared(info: AssociationInfo) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.BAKLAVA) appeared(info.id)
    }

    private fun appeared(association: Int) {
        Store.ofPairing(this, association).let { it.lastSeenMillis = System.currentTimeMillis() }
        try {
            PushService.start(this, association, PushService.BY_PRESENCE)
        } catch (e: Exception) {
            val f = Failure.text("the sync could not start: ${e.message}")
            Store.ofPairing(this, association).add(PushRecord(System.currentTimeMillis(), 0, false, emptyList(), 0, false, false,
                f.detail, PushService.BY_PRESENCE))
            Notify.failed(this, f)
        }
        Watch.later(this)
    }
}
