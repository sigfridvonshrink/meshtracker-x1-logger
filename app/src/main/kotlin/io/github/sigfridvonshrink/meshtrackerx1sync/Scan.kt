// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.Manifest
import android.annotation.SuppressLint
import android.app.PendingIntent
import android.bluetooth.BluetoothManager
import android.bluetooth.le.BluetoothLeScanner
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.companion.CompanionDeviceManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.ParcelUuid
import android.os.SystemClock
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.withTimeoutOrNull

// The fallback wake (RUL-fallback_scan, RUL-fallback_scan_filter, RUL-fallback_scan_started_again): a filtered scan that Android runs for the app, the X1's push service its filter, the
// match delivered to ScanReceiver even with the app closed. It runs beside Android's presence; whichever comes first
// starts the push, and PushService takes one at a time. A reboot, or Bluetooth switched off, ends it: it is started
// again at boot, whenever the app opens and in each download job.
object Scan {
    @Volatile private var startedAt = NEVER // SystemClock.elapsedRealtime(): the wall clock may step
    @Volatile private var lastAnswer = ""
    private fun intent(c: Context) = PendingIntent.getBroadcast(
        c, 0, Intent(c, ScanReceiver::class.java), PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_MUTABLE,
    )

    // Returns what happened, for the screen and the tests on the phone: "on", or why not.
    @SuppressLint("MissingPermission")
    fun start(c: Context): String {
        // Android allows an app 5 scan starts in 30 s: an app opened and left quickly re-registers once a minute at most.
        if (lastAnswer.startsWith("on") && SystemClock.elapsedRealtime() - startedAt < 60_000) return lastAnswer
        return startNow(c).also { lastAnswer = it; startedAt = SystemClock.elapsedRealtime() }
    }

    // Bluetooth was switched off and on: the scan it ended is started again, whenever the last start was.
    fun restart(c: Context): String { lastAnswer = ""; return start(c) }

    // Android gives a scanner while the low-energy side runs, the switch on or off, and none otherwise.
    fun radio(c: Context): Radio = try {
        val a = c.getSystemService(BluetoothManager::class.java).adapter
        Radio.of(a?.isEnabled == true, a?.bluetoothLeScanner != null)
    } catch (_: Exception) {
        Radio.OFF
    }

    @SuppressLint("MissingPermission")
    private fun startNow(c: Context): String {
        if (c.getSystemService(CompanionDeviceManager::class.java).myAssociations.isEmpty()) return "not paired"
        if (c.checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) != PackageManager.PERMISSION_GRANTED) return "no scan permission"
        val scanner = c.getSystemService(BluetoothManager::class.java).adapter?.bluetoothLeScanner
            ?: return "Bluetooth off"
        val filters = listOf(ScanFilter.Builder().setServiceUuid(ParcelUuid(X1.SERVICE)).build())
        val pi = intent(c)
        try { scanner.stopScan(pi) } catch (_: Exception) {}
        // Once on the X1's first advertisement and once when it goes; every advertisement only where the Bluetooth chip
        // cannot filter on its own (PushService takes one push at a time either way).
        for (type in listOf(ScanSettings.CALLBACK_TYPE_FIRST_MATCH or ScanSettings.CALLBACK_TYPE_MATCH_LOST, ScanSettings.CALLBACK_TYPE_ALL_MATCHES)) {
            val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_POWER).setCallbackType(type).build()
            val r = try { scanner.startScan(filters, settings, pi) } catch (e: Exception) { -1 }
            if (r == 0) return if (type == ScanSettings.CALLBACK_TYPE_ALL_MATCHES) "on, every advertisement" else "on"
        }
        // With the switch off Android may refuse an app's scan and still watch for the X1 itself (RUL-app_goes_by_low_energy_not_switch).
        return if (radio(c) == Radio.LOW_ENERGY) "low energy only" else "refused by Android"
    }

    @SuppressLint("MissingPermission")
    fun stop(c: Context) {
        try { c.getSystemService(BluetoothManager::class.java).adapter?.bluetoothLeScanner?.stopScan(intent(c)) } catch (_: Exception) {}
        lastAnswer = ""
    }

    // While the app is open, a scan of its own, balanced: listening 1 s in 4, the X1 found within a few seconds.
    private var fast: ScanCallback? = null

    @SuppressLint("MissingPermission")
    fun startFast(c: Context) {
        stopFast(c)
        if (c.checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) != PackageManager.PERMISSION_GRANTED) return
        val scanner = c.getSystemService(BluetoothManager::class.java).adapter?.bluetoothLeScanner ?: return
        val app = c.applicationContext
        val cb = object : ScanCallback() {
            override fun onScanResult(type: Int, r: ScanResult) = found(app, listOf(r), PushService.BY_OPEN_APP)
        }
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_BALANCED).build()
        try {
            scanner.startScan(listOf(ScanFilter.Builder().setServiceUuid(ParcelUuid(X1.SERVICE)).build()), settings, cb)
            fast = cb
        } catch (_: Exception) {}
    }

    @SuppressLint("MissingPermission")
    fun stopFast(c: Context) {
        val cb = fast ?: return
        fast = null
        try { c.getSystemService(BluetoothManager::class.java).adapter?.bluetoothLeScanner?.stopScan(cb) } catch (_: Exception) {}
    }

    // After a push that worked (RUL-service_listens_15_s, RUL-later_advertisement_new_window): whether the X1 opens another window, a cause having come during the push or just after
    // it. Android tells one "appeared" and one first match an appearance, so the push's service listens for itself, all the
    // time. An advertisement a while after the hang-up is a new window's; an earlier one may be the last of the old. The X1's
    // address is compared here, not in the chip's filter, which takes an address given alone for a public one.
    private const val AFTER_MS = 1_500L
    private const val LISTEN_MS = 15_000L

    @SuppressLint("MissingPermission")
    suspend fun windowAfter(c: Context, address: String, hungUpAt: Long): Boolean {
        if (c.checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) != PackageManager.PERMISSION_GRANTED) return false
        val scanner = c.getSystemService(BluetoothManager::class.java).adapter?.bluetoothLeScanner ?: return false
        val seen = CompletableDeferred<Boolean>()
        val cb = object : ScanCallback() {
            override fun onScanResult(type: Int, r: ScanResult) {
                if (r.device.address.equals(address, ignoreCase = true) && r.timestampNanos / 1_000_000 - hungUpAt >= AFTER_MS) seen.complete(true)
            }
            override fun onScanFailed(code: Int) { seen.complete(false) }
        }
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        return try {
            scanner.startScan(listOf(ScanFilter.Builder().setServiceUuid(ParcelUuid(X1.SERVICE)).build()), settings, cb)
            withTimeoutOrNull(hungUpAt + LISTEN_MS - SystemClock.elapsedRealtime()) { seen.await() } ?: false
        } catch (e: IllegalStateException) { // Bluetooth switched off meanwhile, or the push's service ended
            if (e is kotlinx.coroutines.CancellationException) throw e
            false
        } catch (_: SecurityException) {
            false
        } finally {
            try { scanner.stopScan(cb) } catch (_: Exception) {}
        }
    }

    // A match from either scan: only the paired X1 (another X1 carries the same service) starts the push.
    @Volatile private var foundAt = NEVER
    private const val NEVER = Long.MIN_VALUE / 2

    fun found(c: Context, results: List<ScanResult>, by: String) {
        // The open app's scan reports every advertisement, 10 a second: one start in 10 s, a retry if a push failed.
        val now = SystemClock.elapsedRealtime()
        if (now - foundAt < 10_000) return
        val seen = results.map { it.device.address.uppercase() }.toSet()
        val a = c.getSystemService(CompanionDeviceManager::class.java).myAssociations
            .firstOrNull { it.deviceMacAddress?.toString()?.uppercase() in seen } ?: return
        val store = Store.ofPairing(c, a.id)
        foundAt = now
        store.lastSeenMillis = System.currentTimeMillis()
        try {
            PushService.start(c, a.id, by)
        } catch (e: Exception) {
            val f = Failure.text("the sync could not start: ${e.message}")
            store.add(PushRecord(System.currentTimeMillis(), 0, false, emptyList(), 0, false, false, f.detail, by))
            Notify.failed(c, f)
        }
    }
}

class ScanReceiver : BroadcastReceiver() {
    override fun onReceive(c: Context, i: Intent) {
        if (i.getIntExtra(BluetoothLeScanner.EXTRA_CALLBACK_TYPE, 0) == ScanSettings.CALLBACK_TYPE_MATCH_LOST) return
        val results = i.getParcelableArrayListExtra(BluetoothLeScanner.EXTRA_LIST_SCAN_RESULT, ScanResult::class.java) ?: return
        Scan.found(c, results, PushService.BY_SCAN)
    }
}

// A reboot ends the scan and drops the charge's reminder: both started again here.
class BootReceiver : BroadcastReceiver() {
    override fun onReceive(c: Context, i: Intent) {
        if (i.action != Intent.ACTION_BOOT_COMPLETED) return
        Scan.start(c)
        ChargeFlow.booted(c)
    }
}
