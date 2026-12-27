// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.content.Context
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.withTimeout
import java.io.IOException

// Why a push failed, where the user can be told in plain words what to do next (RUL-app_note_push_failed).
enum class Why(val words: String) {
    NO_ANSWER("The X1 did not answer in time. Double-click it to try again."),
    NOT_PAIRED("This phone is no longer paired with the X1. Unpair in the app, then pair again with the PIN."),
    VERSION("The X1 refused the sync: its firmware and this app do not understand each other. Update both to the latest release."),
    X1_BEHIND("The X1's firmware is too old for this app. Flash the latest release onto the X1."),
    APP_BEHIND("This app is too old for the X1's firmware. Update the app to the latest release."),
    REFUSED("The X1 refused the sync. Double-click it to try again."),
    LOST("The link to the X1 was lost. Double-click it to try again."),
}

open class PushFailure(val why: Why, technical: String) : IOException(technical)

// The connection never came up: worth another attempt while the X1 is still visible (Attempts).
class NoLink(technical: String) : PushFailure(Why.NO_ANSWER, technical)

// A failure as it is told: `notice` in the notification, `detail` in the sync log, the technical text after the plain
// words in brackets. One with no words of its own keeps its text, the notification adding what to do.
class Failure private constructor(val notice: String, val detail: String) {
    companion object {
        fun of(e: Throwable): Failure {
            val technical = e.message ?: e.javaClass.simpleName
            val why = when (e) {
                is PushFailure -> e.why
                is TimeoutCancellationException -> Why.NO_ANSWER
                else -> return text(technical)
            }
            return Failure(why.words, "${why.words} ($technical)")
        }

        fun text(t: String) = Failure("$t\nDouble-click the X1 to try again.", t)

        // The permission the whole Bluetooth side needs: no double click helps.
        val NOT_ALLOWED = "Nearby devices is not allowed: the app cannot reach the X1".let { Failure(it, it) }
    }
}

// The attempts at a connection (RUL-connection_three_attempts, RUL-attempts_2_s_apart, RUL-no_attempt_after_45_s): Android's first one often fails at once while the X1 goes on advertising. Up to MOST,
// GAP_MS apart, none begun later than LAST_MS after the first, so within the X1's 60 s; the last one's failure is the push's.
object Attempts {
    const val MOST = 3
    const val GAP_MS = 2_000L
    const val LAST_MS = 45_000L

    suspend fun <T> run(clock: () -> Long, pause: suspend (Long) -> Unit, connect: suspend () -> T): T {
        val first = clock()
        var n = 1
        while (true) {
            try {
                return connect()
            } catch (e: NoLink) {
                if (n++ == MOST || clock() - first + GAP_MS > LAST_MS) throw e
            }
            pause(GAP_MS)
        }
    }
}

// What a push needs of the link: a write, the next notification, and how long a message may be.
interface Link {
    val mtu: Int
    suspend fun write(b: ByteArray, answered: Boolean)
    suspend fun next(ms: Long): ByteArray
}

// Android's callback-driven GATT client as suspending calls: one operation at a time, as Android requires.
@SuppressLint("MissingPermission") // BLUETOOTH_CONNECT is asked for at the first start; without it nothing here runs
class Gatt private constructor(private val gatt: BluetoothGatt, private val cb: Callback) : Link {

    class Callback : BluetoothGattCallback() {
        val connected = CompletableDeferred<Boolean>()
        val notifications = Channel<ByteArray>(Channel.UNLIMITED)
        @Volatile var op: CompletableDeferred<Int>? = null
        @Volatile var mtu = 23
        @Volatile var gone = false
        @Volatile var goneWhy = 0 // Android's status at the hang-up

        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, state: Int) {
            if (state == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) connected.complete(true)
            else if (state == BluetoothProfile.STATE_DISCONNECTED) {
                goneWhy = status
                gone = true
                connected.complete(false)
                op?.complete(-1)
                notifications.close()
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) { op?.complete(status) }
        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) { this.mtu = mtu; op?.complete(status) }
        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) { op?.complete(status) }
        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) { op?.complete(status) }
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            if (c.uuid == X1.RESULT) notifications.trySend(value)
        }
    }

    override val mtu get() = cb.mtu

    private suspend fun op(ms: Long, what: String, start: () -> Boolean): Int {
        val d = CompletableDeferred<Int>()
        cb.op = d // before the check: a hang-up from here on ends the wait at once
        if (cb.gone) throw PushFailure(Why.LOST, "the X1 hung up")
        if (!start()) throw IOException("$what: not started")
        val status = withTimeout(ms) { d.await() }
        if (status == -1) throw PushFailure(if (cb.goneWhy in KEY_REFUSED) Why.NOT_PAIRED else Why.LOST, "the X1 hung up during $what (${cb.goneWhy})")
        return status
    }

    private lateinit var push: BluetoothGattCharacteristic

    suspend fun setUp() {
        gatt.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH)
        op(10_000, "asking the MTU") { gatt.requestMtu(X1.MTU) }
        if (op(10_000, "finding the service") { gatt.discoverServices() } != BluetoothGatt.GATT_SUCCESS) throw IOException("services not found")
        val svc = gatt.getService(X1.SERVICE) ?: throw IOException("the X1's sync service is missing")
        push = svc.getCharacteristic(X1.PUSH) ?: throw IOException("the sync service's first characteristic is missing")
        val result = svc.getCharacteristic(X1.RESULT) ?: throw IOException("the sync service's second characteristic is missing")
        gatt.setCharacteristicNotification(result, true)
        val cccd = result.getDescriptor(X1.CCCD) ?: throw IOException("result cannot notify")
        // Encrypted only (RUL-svc_encrypted_only): this write is what brings up the bond's encryption.
        val s = op(15_000, "subscribing") { gatt.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE) == BluetoothStatusCodes.SUCCESS }
        if (s != BluetoothGatt.GATT_SUCCESS) throw PushFailure(Why.NOT_PAIRED, "subscribing refused ($s)")
    }

    // With an answer, the X1 confirms it; without, Android hands it on as soon as its own queue has room.
    override suspend fun write(b: ByteArray, answered: Boolean) {
        val type = if (answered) BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT else BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
        val s = op(10_000, "writing") { gatt.writeCharacteristic(push, b, type) == BluetoothStatusCodes.SUCCESS }
        if (s in NOT_ENCRYPTED) throw PushFailure(Why.NOT_PAIRED, "write refused ($s)")
        if (s != BluetoothGatt.GATT_SUCCESS) throw IOException("write refused ($s)")
    }

    override suspend fun next(ms: Long): ByteArray = withTimeout(ms) {
        cb.notifications.receiveCatching().getOrNull() ?: throw PushFailure(Why.LOST, "the X1 hung up")
    }

    fun close() {
        try { gatt.disconnect() } catch (_: Exception) {}
        gatt.close()
    }

    companion object {
        // The link ended by the encryption, in Bluetooth's own codes: authentication failed, key missing, a wrong key's checksum.
        private val KEY_REFUSED = setOf(0x05, 0x06, 0x3D)
        private val NOT_ENCRYPTED = setOf(BluetoothGatt.GATT_INSUFFICIENT_AUTHENTICATION, BluetoothGatt.GATT_INSUFFICIENT_AUTHORIZATION, BluetoothGatt.GATT_INSUFFICIENT_ENCRYPTION)

        suspend fun connect(c: Context, device: BluetoothDevice, ms: Long = 20_000): Gatt {
            val cb = Callback()
            val g = device.connectGatt(c, false, cb, BluetoothDevice.TRANSPORT_LE) ?: throw IOException("Bluetooth unavailable")
            val ok = try {
                withTimeout(ms) { cb.connected.await() }
            } catch (e: Exception) {
                g.close()
                throw if (e is TimeoutCancellationException) NoLink("no connection in ${ms / 1000} s") else e
            }
            if (!ok) { g.close(); throw NoLink("connection failed (${cb.goneWhy})") }
            return Gatt(g, cb)
        }
    }
}
