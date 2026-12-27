// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.Manifest
import android.annotation.SuppressLint
import android.app.Service
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.companion.CompanionDeviceManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.os.IBinder
import android.os.PowerManager
import android.os.SystemClock
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.async
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.joinAll
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeout
import kotlinx.coroutines.withTimeoutOrNull
import java.time.ZoneId
import java.util.concurrent.atomic.AtomicReference

// The push, in a short foreground service of its own (RUL-push_in_foreground_service): Android's presence comes and goes within the X1's
// window, and the work must outlast it. Started only through start(), which sees to the permission it needs.
class PushService : Service() {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)
    private val me = Any() // this service's hold on `turn`, and the lock of the two below
    private var active = 0 // pushes and what they left to do still going: the service stops at none
    private var lastStart = 0
    // A foreground service does not keep the processor awake: with the phone locked every wait would stretch past the X1's 60 s.
    private val awake by lazy {
        getSystemService(PowerManager::class.java).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "X1Sync:push").apply { setReferenceCounted(false) }
    }

    override fun onBind(i: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        Notify.channels(this)
        startForeground(Notify.RUNNING_ID, Notify.running(this), ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        val id = intent?.getIntExtra(EXTRA_ASSOCIATION, -1) ?: -1
        val by = intent?.getStringExtra(EXTRA_BY) ?: ""
        synchronized(me) {
            lastStart = startId
            if (!turn.compareAndSet(null, me)) return START_NOT_STICKY // the push under way stops the service for this start too
            active++
        }
        awake.acquire(AWAKE_MS)
        scope.launch {
            val rest = mutableListOf<Job>()
            try {
                pushes(id, by, rest)
            } finally {
                sleep()
                turn.compareAndSet(me, null)
                Watch.later(this@PushService)
            }
            // Outside the push's turn, so that a double-click meanwhile is not held up.
            rest.joinAll()
            // By the last start's id: one Android has yet to hand over keeps the service up.
            synchronized(me) { if (--active == 0) stopSelf(lastStart) }
        }
        return START_NOT_STICKY
    }

    private fun sleep() {
        try { if (awake.isHeld) awake.release() } catch (_: RuntimeException) {} // its own timeout came between
    }

    // A push, and one more for each window the X1 opens right after one that worked (Scan.windowAfter). `rest`: what is
    // left to be done once their turn is over.
    private suspend fun pushes(id: Int, first: String, rest: MutableList<Job>) {
        var by = first
        for (n in 1..CHAIN) {
            awake.acquire(AWAKE_MS) // from here again
            val p = pushTo(id, by, follows = n > 1, rest) ?: return
            // What the push brought of the battery log learnt from, whatever became of the push; the X1 has it at the next.
            val work = scope.launch { try { BatteryKeeper(p.store).work() } catch (_: Exception) {} }
            if (p.reached) rest += scope.launch { try { Cold.refresh(p.store, p.place, System.currentTimeMillis()) } catch (_: Exception) {} } // the forecast (RUL-cold_forecast_after_push)
            val again = p.worked && n < CHAIN && Scan.windowAfter(this, p.address, p.hungUpAt)
            work.join()
            if (!again) return
            p.store.lastSeenMillis = System.currentTimeMillis()
            by = BY_WINDOW_AFTER
        }
    }

    // A push tried, and what came of it.
    private class Tried(val store: Store, val address: String, val place: Place10?) {
        var reached = false // the X1 was connected to
        var worked = false
        var hungUpAt = 0L // SystemClock.elapsedRealtime()
    }

    private fun device(id: Int): BluetoothDevice? {
        val info = getSystemService(CompanionDeviceManager::class.java).myAssociations.firstOrNull { it.id == id } ?: return null
        val mac = info.deviceMacAddress?.toString()?.uppercase() ?: return null
        return getSystemService(BluetoothManager::class.java).adapter?.getRemoteDevice(mac)
    }

    // Null when nothing was tried. `follows`: the X1 was just seen in a window after the push before.
    @SuppressLint("MissingPermission") // start() sees to it
    private suspend fun pushTo(id: Int, by: String, follows: Boolean, rest: MutableList<Job>): Tried? {
        val store = Store.ofPairing(this, id)
        val t0 = System.currentTimeMillis()
        // After a push that worked the X1 is gone within a second, and the other wake of that same window may still
        // come: within 10 s nothing is tried; up to 90 s a push is tried — a double-click again is meant — but an X1
        // that is not there is then no failure, and is looked for only 6 s, once.
        val since = SystemClock.elapsedRealtime() - lastOk
        if (since < 10_000 && !follows) return null
        val quiet = since < 90_000 && !follows
        val dev = device(id) ?: run {
            val f = Failure.text("the pairing was not found")
            store.add(PushRecord(t0, 0, false, emptyList(), 0, false, false, f.detail, by))
            Notify.failed(this, f)
            return null
        }
        // Associated but the PIN not typed yet: the X1 would refuse. Paired, the app pushes at once (RUL-app_unbonded_no_push, RUL-app_paired_pushes_at_once).
        if (dev.bondState != BluetoothDevice.BOND_BONDED) return null
        // Newer orbits looked for while the X1 is being connected to (RUL-app_connects_during_check, RUL-looking_10_s_at_most, RUL-late_download_finishes). A blocking fetch cannot be cut short: past
        // its 10 s it goes on by itself, for the next window, and this push sends the set held.
        val looking = scope.async { try { Downloads.now(this@PushService); Unit } catch (_: Exception) {} }
        rest += looking
        val place = Place.rounded(this, t0)
        val tried = Tried(store, dev.address, place)
        var gatt: Gatt? = null
        var header = false // written: the time went, and the place with it
        var told: Pair<X1Battery?, X1Charge?> = null to null
        try {
            gatt = if (quiet) Gatt.connect(this, dev, 6_000)
            else Attempts.run({ SystemClock.elapsedRealtime() }, { delay(it) }) { Gatt.connect(this, dev, 20_000) }
            gatt.setUp()
            tried.reached = true
            withTimeoutOrNull(t0 + LOOK_MS - System.currentTimeMillis()) { looking.await() }
            val files = store.epo.all().filter { it.validUntilMillis > System.currentTimeMillis() }
            // The morning start as set now, in the phone's zone now, with that zone's next clock change: the X1 takes it with the header; and the leave to
            // make a noise past 80 % as it stands now (RUL-msg_01_morning_start, RUL-msg_01_leave_noise, RUL-msg_01_leave_nag_off).
            val morning = Morning.block(store.morning, System.currentTimeMillis(), ZoneId.systemDefault())
            val leave = Leave.byte(Notify.noiseAllowed(this), store.nagOn)
            val out = withTimeout(60_000) {
                Push.run(gatt, files, place, morning, leave, t0, BatteryKeeper(store), { System.currentTimeMillis() }, { header = true }) { b, c ->
                    told = b to c
                    store.morningTakenMillis = t0 // the X1 answered the header: it has the morning start that header carried
                    try { ChargeFlow.told(this@PushService, store, b, c, System.currentTimeMillis()) } catch (_: Exception) {}
                }
            }
            store.add(out.record.copy(by = if (out.byMorning) BY_MORNING else by))
            out.held?.let { store.held = it } // the files taken, also when the log after them was cut short
            if (out.record.ok) {
                tried.worked = true
                lastOk = SystemClock.elapsedRealtime()
                store.lastOkPushMillis = t0 // a change to the morning start after t0 may have missed this push
                Notify.clearFailed(this)
            } else Notify.failed(this, Failure.text(out.record.detail))
        } catch (e: Exception) {
            if (quiet && gatt == null) return tried // not there: that window's other wake, late
            val f = Failure.of(e)
            store.add(Push.failed(t0, System.currentTimeMillis(), f, by, header, place, told))
            Notify.failed(this, f)
        } finally {
            gatt?.close()
            tried.hungUpAt = SystemClock.elapsedRealtime()
        }
        return tried
    }

    // A push cut off here may not get to give back what it holds: given back for it.
    override fun onDestroy() {
        scope.cancel()
        sleep()
        turn.compareAndSet(me, null)
        super.onDestroy()
    }

    companion object {
        const val EXTRA_ASSOCIATION = "association"
        const val EXTRA_BY = "by"
        private const val LOOK_MS = 10_000L // the longest a push waits for newer orbits
        private const val CHAIN = 3 // pushes in a row, each in the window right after the one before
        private const val AWAKE_MS = 120_000L // the backstop: given back well before, at the end of the push
        private const val BLOCKED_AGAIN_MS = 3_600_000L
        const val BY_PRESENCE = "presence"
        const val BY_SCAN = "scan"
        const val BY_OPEN_APP = "open app"
        const val BY_PAIRING = "pairing"
        const val BY_MORNING = "morning" // the X1's own morning start opened the window (`81`'s flags)
        const val BY_WINDOW_AFTER = "window after" // seen by the push's own service after the push before
        private val turn = AtomicReference<Any?>(null) // whose push is under way: one at a time
        val pushing get() = turn.get() != null
        @Volatile private var lastOk = Long.MIN_VALUE / 2 // SystemClock.elapsedRealtime() of the last push that worked

        // Without "Nearby devices" Android refuses the service its foreground, and ends the app for one started so and stopped
        // without it; Android's presence wakes the app all the same. So it is not started at all, and that is told, once an hour
        // at most.
        fun start(c: Context, associationId: Int, by: String) {
            if (c.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) {
                val store = Store.ofPairing(c, associationId)
                val now = System.currentTimeMillis()
                if (now - store.blockedMillis in 0 until BLOCKED_AGAIN_MS) return
                store.blockedMillis = now
                store.add(PushRecord(now, 0, false, emptyList(), 0, false, false, Failure.NOT_ALLOWED.detail, by))
                Notify.failed(c, Failure.NOT_ALLOWED)
                return
            }
            c.startForegroundService(Intent(c, PushService::class.java).putExtra(EXTRA_ASSOCIATION, associationId).putExtra(EXTRA_BY, by))
        }
    }
}
