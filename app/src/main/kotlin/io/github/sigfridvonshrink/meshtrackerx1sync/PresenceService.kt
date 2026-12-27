// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.companion.CompanionDeviceService
import android.companion.DevicePresenceEvent

// Android binds this when the paired X1 shows itself (RUL-android_starts_app): its first "appeared" starts the push (RUL-push_at_first_wake).
class PresenceService : CompanionDeviceService() {
    override fun onDevicePresenceEvent(event: DevicePresenceEvent) {
        when (event.event) {
            DevicePresenceEvent.EVENT_BLE_APPEARED -> {
                Store.ofPairing(this, event.associationId).let { it.lastSeenMillis = System.currentTimeMillis() }
                try {
                    PushService.start(this, event.associationId, PushService.BY_PRESENCE)
                } catch (e: Exception) {
                    val f = Failure.text("the sync could not start: ${e.message}")
                    Store.ofPairing(this, event.associationId).add(PushRecord(System.currentTimeMillis(), 0, false, emptyList(), 0, false, false,
                        f.detail, PushService.BY_PRESENCE))
                    Notify.failed(this, f)
                }
                Watch.later(this)
            }
        }
    }
}
