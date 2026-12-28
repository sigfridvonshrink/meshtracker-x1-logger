// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.Manifest
import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanFilter
import android.companion.AssociationInfo
import android.companion.AssociationRequest
import android.companion.BluetoothLeDeviceFilter
import android.companion.CompanionDeviceManager
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.IntentSender
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.ParcelUuid
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.enableEdgeToEdge
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.GlobalScope
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

// The one screen (RUL-app_one_screen), and pairing once through Android's own chooser and the PIN (RUL-app_pairing_chooser_pin).
class MainActivity : ComponentActivity() {
    private lateinit var cdm: CompanionDeviceManager
    private var tick by mutableIntStateOf(0) // bumped to re-read the stored state
    private var scan by mutableStateOf("") // the fallback wake's state (RUL-fallback_scan), "" until it is known

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        cdm = getSystemService(CompanionDeviceManager::class.java)
        registerReceiver(bonded, IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED), Context.RECEIVER_EXPORTED)
        Notify.channels(this)
        Downloads.schedule(this)
        cdm.myAssociations.firstOrNull()?.let { Store.ofPairing(this, it.id) } // an X1 paired before the app told them apart (RUL-own_known_by_address)
        if (Downloads.due(this)) downloadNow(told = false)
        workOut()
        setContent {
            Screen(
                tick = tick,
                store = Store(this),
                pairing = pairing().also { tick },
                access = access().also { tick },
                scan = scan,
                pairNote = Session.pairNote,
                morningOnX1 = morningOnX1.also { tick },
                onPair = { withNearby(PAIR, ::pair) },
                onTypePin = { withNearby(TYPE_PIN, ::typePin) },
                onUnpair = ::unpair,
                onAllow = ::allow,
                onSettings = ::openSettings,
                onDownload = { downloadNow(told = true) },
                onExport = ::exportLog,
                onPickLogs = { picker.launch(arrayOf("*/*")) },
                onMorning = ::setMorning,
                load = Session.load,
                onLoad = ::loadLogs,
                onLoadClosed = { Session.load = null },
                says = Session.says,
                onSaid = { if (Session.says == it) Session.says = null },
                refresh = {
                    // Bluetooth switched off or on may end both scans, whatever was started before: while the X1 can still be reached, both are
                    // started again (RUL-open_app_scans, RUL-fallback_scan_started_again, RUL-app_goes_by_low_energy_not_switch).
                    val radio = Scan.radio(this)
                    if (radio != radioWas) {
                        radioWas = radio
                        if (radio.reachesX1) { scan = Scan.restart(this); Scan.startFast(this) } else scan = "Bluetooth off"
                    } else if (scan == "Bluetooth off") scan = Scan.start(this)
                    tick++
                },
            )
        }
    }

    // Paired with the PIN: the first push at once, while the X1's window is still open — it then ends, and its light
    // with it (the X1 shows itself again when the pairing's connection ends). A pairing that ends with no bond is told on
    // the pairing's card.
    private val bonded = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            val dev = i.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java) ?: return
            val a = cdm.myAssociations.firstOrNull { it.deviceMacAddress?.toString()?.uppercase() == dev.address.uppercase() } ?: return
            val state = i.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE)
            if (state == BluetoothDevice.BOND_BONDED) {
                Session.pairNote = null
                try { PushService.start(this@MainActivity, a.id, PushService.BY_PAIRING) } catch (_: Exception) {}
            } else if (state == BluetoothDevice.BOND_NONE && i.getIntExtra(BluetoothDevice.EXTRA_PREVIOUS_BOND_STATE, BluetoothDevice.BOND_NONE) == BluetoothDevice.BOND_BONDING) {
                Session.pairNote = "The PIN was not accepted, or the X1 was out of reach."
            }
            tick++
        }
    }

    override fun onDestroy() {
        try { unregisterReceiver(bonded) } catch (_: Exception) {}
        super.onDestroy()
    }

    private var radioWas = Radio.OFF

    override fun onResume() {
        super.onResume()
        radioWas = Scan.radio(this)
        scan = Scan.start(this) // ended by a reboot or Bluetooth switched off: started again whenever the app opens
        Scan.startFast(this)
        if (Watch.due(System.currentTimeMillis(), Store(this).watchedMillis)) Watch.again(this)
        tick++
    }

    override fun onPause() {
        Scan.stopFast(this)
        super.onPause()
    }

    // What was asked of Android has been answered, for the Set-up card (ALLOW), a pairing (PAIR) or the PIN (TYPE_PIN).
    private fun asked(requestCode: Int) = registerForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) { answered(requestCode) }
    private val askAllow = asked(ALLOW)
    private val askPair = asked(PAIR)
    private val askPin = asked(TYPE_PIN)
    private val chooser = registerForActivityResult(ActivityResultContracts.StartIntentSenderForResult()) {} // Android's chooser of the X1: its answer comes by the association's callback

    private fun answered(requestCode: Int) {
        scan = Scan.start(this)
        Scan.startFast(this)
        if (granted(Manifest.permission.BLUETOOTH_CONNECT) && Session.pairNote?.startsWith("Nearby devices is not allowed") == true) Session.pairNote = null
        if (requestCode == PAIR || requestCode == TYPE_PIN) {
            if (!granted(Manifest.permission.BLUETOOTH_CONNECT)) Session.pairNote = "Nearby devices is not allowed: the app cannot reach the X1. Allow it under Set-up."
            else if (requestCode == PAIR) pair() else typePin()
        }
        tick++
    }

    private fun granted(p: String) = checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED

    // What the pairing and the push need of Android (RUL-app_setup_card, RUL-app_setup_needs's Set-up card).
    private fun access() = Need.entries.filter { n -> permissions(n).all { granted(it) } }.toSet()

    private fun permissions(n: Need) = when (n) {
        Need.NEARBY -> arrayOf(Manifest.permission.BLUETOOTH_CONNECT, Manifest.permission.BLUETOOTH_SCAN)
        Need.NOTIFICATIONS -> arrayOf(Manifest.permission.POST_NOTIFICATIONS)
        Need.PLACE -> arrayOf(Manifest.permission.ACCESS_COARSE_LOCATION)
        Need.PLACE_ALWAYS -> arrayOf(Manifest.permission.ACCESS_BACKGROUND_LOCATION)
    }

    private fun allow(n: Need) = askAllow.launch(permissions(n))

    // The app's own page in Android's settings: its permissions.
    private fun openSettings() {
        try { startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.fromParts("package", packageName, null))) } catch (_: Exception) {}
    }

    // Bonded or not: an X1 associated whose PIN was refused, or whose bond was removed in Android's settings, is not paired.
    @SuppressLint("MissingPermission")
    private fun pairing(): Pairing {
        val a = cdm.myAssociations.firstOrNull()
        val adapter = getSystemService(BluetoothManager::class.java).adapter
        val nearby = granted(Manifest.permission.BLUETOOTH_CONNECT)
        val on = Scan.radio(this).reachesX1 // the bond can be read with the switch off too, while the low-energy side runs
        val bonded = try {
            nearby && on && a?.deviceMacAddress?.let { adapter.getRemoteDevice(it.toString().uppercase()).bondState } == BluetoothDevice.BOND_BONDED
        } catch (_: SecurityException) {
            false
        }
        return Pairing.of(a != null, nearby, on, bonded)
    }

    // Pairing needs "Nearby devices": asked for first, and gone on with once allowed (onRequestPermissionsResult).
    private fun withNearby(code: Int, then: () -> Unit) {
        Session.pairNote = null
        if (permissions(Need.NEARBY).all { granted(it) }) then() else (if (code == PAIR) askPair else askPin).launch(permissions(Need.NEARBY))
    }

    // The morning start as the X1 took it at its last sync, kept while a change to it waits for the next (RUL-app_morning_still_switches_on).
    private var morningOnX1: MorningSetting?
        get() = getPreferences(MODE_PRIVATE).let { p ->
            if (!p.contains("minute")) null else MorningSetting(p.getBoolean("on", false), p.getInt("minute", 0), p.getInt("lastDay", 0))
        }
        set(v) = getPreferences(MODE_PRIVATE).edit().run { if (v == null) clear() else putBoolean("on", v.on).putInt("minute", v.startMinute).putInt("lastDay", v.lastDay) }.apply()

    private fun setMorning(s: MorningSetting) {
        val store = Store(this)
        store.morning.let { if (it.changedMillis <= store.morningTakenMillis) morningOnX1 = it }
        store.morning = s
        tick++
    }

    // `told`: asked for by the user, who is shown that it runs and how it ended.
    @OptIn(kotlinx.coroutines.DelicateCoroutinesApi::class)
    private fun downloadNow(told: Boolean) {
        if (told) {
            if (Session.says == LOOKING) return
            Session.says = LOOKING
        }
        GlobalScope.launch(Dispatchers.Main) {
            val text = withContext(Dispatchers.IO) {
                val store = Store(applicationContext)
                val before = store.downloadedMillis
                val ok = Downloads.now(applicationContext)
                Words.downloaded(ok, store.downloadedMillis > before, store.downloadProblem)
            }
            if (told) Session.says = Says(text)
            tick++
        }
    }

    // The table and the rest from the log again, as a newer app may work them out otherwise.
    @OptIn(kotlinx.coroutines.DelicateCoroutinesApi::class)
    private fun workOut() {
        GlobalScope.launch(Dispatchers.IO) {
            try { BatteryKeeper(Store(applicationContext)).work() } catch (_: Exception) {}
            runOnUiThread { tick++ }
        }
    }

    // Every X1's battery log in one CSV, through Android's share sheet (RUL-app_log_export_all): voltages and times, never a place.
    @OptIn(kotlinx.coroutines.DelicateCoroutinesApi::class)
    private fun exportLog() {
        GlobalScope.launch(Dispatchers.Main) {
            try {
                val uri = withContext(Dispatchers.IO) {
                    val dir = java.io.File(cacheDir, "export").apply { mkdirs() }
                    val f = java.io.File(dir, "x1-battery-logs-${java.time.LocalDate.now()}.csv")
                    // Written beside it and renamed: an app still reading the day's earlier export keeps the whole file it began.
                    val tmp = java.io.File.createTempFile("export", ".tmp", dir)
                    tmp.bufferedWriter().use { LogFile.write(Store.all(applicationContext).asSequence().map { s -> LogFile.OfX1(s.address, s.cyclesSinceMillis, s.log.segments()) }, it) }
                    if (!tmp.renameTo(f)) throw java.io.IOException("the file could not be put in place")
                    androidx.core.content.FileProvider.getUriForFile(this@MainActivity, "$packageName.export", f)
                }
                val send = Intent(Intent.ACTION_SEND).setType("text/csv").putExtra(Intent.EXTRA_STREAM, uri).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                send.clipData = android.content.ClipData.newRawUri(null, uri)
                startActivity(Intent.createChooser(send, "Export all battery logs"))
            } catch (e: Exception) {
                Session.says = Says("The export could not be written: ${e.message ?: e.javaClass.simpleName}")
            }
        }
    }

    // A file picked by the user, checked whole, then shown before anything of it is kept (RUL-load_all_checked_first, RUL-load_preview).
    @OptIn(kotlinx.coroutines.DelicateCoroutinesApi::class)
    private val picker = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@registerForActivityResult
        Session.load = LoadState.Working
        GlobalScope.launch(Dispatchers.IO) {
            val next = try {
                val come = contentResolver.openInputStream(uri)!!.bufferedReader().use { LogFile.read(it) }
                LoadState.Found(come, come.map { x -> Store.known(applicationContext, x.address)?.log?.load(x.segments, keep = false) ?: x.lines })
            } catch (e: LogFile.Fault) {
                LoadState.Told(e.message!!)
            } catch (e: Exception) {
                LoadState.Told("The file could not be read.")
            }
            withContext(Dispatchers.Main) { Session.load = next }
        }
    }

    @OptIn(kotlinx.coroutines.DelicateCoroutinesApi::class)
    private fun loadLogs() {
        val found = Session.load as? LoadState.Found ?: return
        Session.load = LoadState.Working
        GlobalScope.launch(Dispatchers.IO) {
            val next = try {
                LoadState.Told("Loaded: ${LoadWords.lines(Logs.load(applicationContext, found.come))} new.")
            } catch (e: Exception) {
                LoadState.Told("The logs could not all be kept (${e.message}). Loading the same file again is safe.")
            }
            withContext(Dispatchers.Main) { Session.load = next; tick++ }
        }
    }

    private fun pair() {
        val filter = BluetoothLeDeviceFilter.Builder()
            .setScanFilter(ScanFilter.Builder().setServiceUuid(ParcelUuid(X1.SERVICE)).build())
            .build()
        val request = AssociationRequest.Builder().addDeviceFilter(filter).setSingleDevice(true).build()
        cdm.associate(request, mainExecutor, object : CompanionDeviceManager.Callback() {
            override fun onAssociationPending(sender: IntentSender) {
                chooser.launch(androidx.activity.result.IntentSenderRequest.Builder(sender).build())
            }

            override fun onAssociationCreated(info: AssociationInfo) {
                Store.ofPairing(this@MainActivity, info.id) // its own data from here on (RUL-own_known_by_address)
                try {
                    Watch.observe(cdm, info)
                } catch (_: Exception) {
                }
                bond(info)
                scan = Scan.start(this@MainActivity)
                tick++
            }

            // Android tells a failure with its code, without it, or both ways.
            override fun onFailure(code: Int, error: CharSequence?) = failed(
                when (code) {
                    CompanionDeviceManager.RESULT_DISCOVERY_TIMEOUT -> null
                    CompanionDeviceManager.RESULT_USER_REJECTED, CompanionDeviceManager.RESULT_CANCELED -> "cancelled"
                    else -> error
                },
            )

            override fun onFailure(error: CharSequence?) = failed(error)

            private fun failed(reason: CharSequence?) {
                if (Session.pairNote == null) Session.pairNote = Words.notPaired(reason?.toString())
            }
        })
    }

    // Android asks for the PIN here: the six digits in the name of the X1_PIN file on the X1's drive (RUL-pin_file).
    @SuppressLint("MissingPermission")
    private fun bond(info: AssociationInfo) {
        val mac = info.deviceMacAddress?.toString()?.uppercase() ?: return
        val dev = getSystemService(BluetoothManager::class.java).adapter?.getRemoteDevice(mac) ?: return
        val asked = try { dev.bondState != BluetoothDevice.BOND_NONE || dev.createBond() } catch (_: SecurityException) { false }
        if (!asked) Session.pairNote = "Android did not start the pairing. Is Bluetooth on?"
    }

    // The PIN again, for an X1 associated but not bonded.
    private fun typePin() {
        cdm.myAssociations.firstOrNull()?.let { bond(it) }
        tick++
    }

    private fun unpair() {
        // Android removes its own bond only with Bluetooth on and Nearby devices allowed; without them the bond would stay in
        // the phone's Bluetooth settings, with nothing left in the app to remove it by (RUL-app_unpairing_removes_bond).
        if (Words.REMOVES_BOND && (Scan.radio(this) != Radio.ON || !granted(Manifest.permission.BLUETOOTH_CONNECT))) {
            Session.says = Says(Words.UNPAIR_NEEDS)
            return
        }
        for (a in cdm.myAssociations) {
            try {
                Watch.unobserve(cdm, a)
            } catch (_: Exception) {
            }
            // Android's bond goes too (RUL-app_unpairing_removes_bond), while the association still names the X1: one unpair, not a second
            // in Bluetooth settings. False when there was no bond left to remove. Before Android 16 an app cannot remove a bond
            // (RUL-app_unpairing_bond_before_16).
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.BAKLAVA) try {
                cdm.removeBond(a.id)
            } catch (_: Exception) {
            }
            try {
                cdm.disassociate(a.id)
            } catch (_: Exception) {
            }
        }
        Scan.stop(this)
        Watch.stop(this)
        scan = "off"
        Session.pairNote = null
        val store = Store(this)
        ChargeFlow.unpaired(this, store)
        store.forgetX1()
        if (!Words.REMOVES_BOND) Session.says = Says(Words.UNPAIR_FORGET)
        tick++
    }

    private companion object {
        // What a permission was asked for: kept by Android through a rotation, so the pairing goes on in the new activity.
        const val ALLOW = 1
        const val PAIR = 10
        const val TYPE_PIN = 11
        val LOOKING = Says("Looking for newer orbits…", lasting = true)
    }
}
