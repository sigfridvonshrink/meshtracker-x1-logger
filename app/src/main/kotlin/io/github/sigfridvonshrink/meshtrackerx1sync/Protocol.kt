// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.UUID

// The X1's push service (spec/app.md from RUL-svc_advertising_connectable to RUL-xfer_early_flash_failure_told), as the X1's firmware implements it.
object X1 {
    val SERVICE: UUID = UUID.fromString("f2378d3d-3796-4dcc-ba41-e8e33c333744")
    val PUSH: UUID = UUID.fromString("df44c97b-e98c-421a-9edb-b8a9f8463743") // written by the phone
    val RESULT: UUID = UUID.fromString("e3d44cbd-7b68-4d8b-b9c7-6e863bb9cece") // notified by the X1
    val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
    // Version 4 only (no fallback: the firmware 2.0.0 is flashed first): the header's files, then the morning start's 7
    // bytes, the zone's next clock change, 6, the leave's byte (Leave), and what is held of the battery log, 6; its `81`: the flags byte, the battery's 6
    // bytes (X1Battery), the charge's 17 (X1Charge), then 10 (X1Log) and the firmware's version, 3 (X1Firmware). Any other firmware refuses it with `84`.
    const val VERSION = 4
    const val MTU = 247
    const val MAX_CHUNK = 238 // a write carries MTU - 3 bytes; 6 of them the data message's own header
    // The least MTU a push is begun with: the longest message the phone writes whole, the charging curve's 157 bytes, in one write (RUL-msg_mtu_least_160).
    const val LEAST_MTU = 160
    const val HEADER_ROOM = 14 + 13 * 3 + 7 + 6 + 1 + 6

    const val WANT = 0x81
    const val WANT_BY_MORNING = 0x01 // `81`'s flags, bit 0: this Bluetooth window was opened by the morning start
    const val RESULT_MSG = 0x82
    const val DONE = 0x83
    const val REFUSED = 0x84
    const val LOG = 0x85 // the battery log, sent by the X1 on its own after the end
    const val TABLE_RECEIPT = 0x86
    const val TABLE = 0x04 // the phone's
    const val LOG_RECEIPT = 0x05
    const val CURVE = 0x06 // the phone's
    const val CURVE_RECEIPT = 0x87

    fun resultName(code: Int) = when (code) {
        0 -> "taken"
        1 -> "checksum wrong"
        2 -> "too big"
        3 -> "incomplete"
        else -> "result $code"
    }

    fun chunkFor(mtu: Int) = minOf(MAX_CHUNK, mtu - 9)
}

// `81`'s last 10 bytes: the CRC-16 of the table the X1 uses (0 its own), its battery log's id, the position it will
// send it from, and the CRC-16 of the charging curve it uses (0 its own).
data class X1Log(val tableCrc: Int, val id: Int, val from: Long, val curveCrc: Int, val firmware: String? = null) {
    companion object {
        const val AT = 26
        fun of(m: ByteArray): X1Log? {
            if (m.size < AT + 10) return null
            val b = ByteBuffer.wrap(m).order(ByteOrder.LITTLE_ENDIAN)
            return X1Log(b.getShort(AT).toInt() and 0xffff, b.getShort(AT + 2).toInt() and 0xffff, b.getInt(AT + 4).toLong() and 0xffffffffL, b.getShort(AT + 8).toInt() and 0xffff, X1Firmware.of(m, AT + 10))
        }
    }
}

// The X1's firmware version as it tells it, three bytes, shown and nothing more: only the protocol's version has to match.
// Null: not told, as before it was added, or not known to the X1 itself (zeros).
object X1Firmware {
    fun of(m: ByteArray, at: Int): String? {
        if (m.size < at + 3) return null
        val v = (0..2).map { m[at + it].toInt() and 0xff }
        return if (v.all { it == 0 }) null else v.joinToString(".")
    }
}

// The X1's `84` in place of an answer: the protocol's version it speaks and its firmware's, which say what to update. The
// same protocol: a header damaged on its way, or a fourth push in one window.
object Refusal {
    fun of(m: ByteArray): PushFailure {
        val spoken = m.getOrNull(1)?.let { it.toInt() and 0xff } ?: return PushFailure(Why.VERSION, "protocol version ${X1.VERSION} refused")
        val told = "the X1 speaks protocol version $spoken, the app ${X1.VERSION}" + (X1Firmware.of(m, 2)?.let { "; firmware $it" } ?: "")
        return PushFailure(when { spoken < X1.VERSION -> Why.X1_BEHIND; spoken > X1.VERSION -> Why.APP_BEHIND; else -> Why.REFUSED }, told)
    }
}

// The leave, in the header: bit 0 noise allowed — the phone not in Do Not Disturb; bit 1 the nag checkbox
// unticked (RUL-msg_01_leave_noise, RUL-msg_01_leave_nag_off, RUL-app_nag_sent_next_window).
object Leave {
    const val NOISE = 0x01
    const val NAG_OFF = 0x02
    fun byte(noiseAllowed: Boolean, nagOn: Boolean) = (if (noiseAllowed) NOISE else 0) or (if (nagOn) 0 else NAG_OFF)
}

// A place already rounded on the phone to tenths of a degree (RUL-position_rounded_before_leaving); nothing finer ever reaches this code.
data class Place10(val lat10: Int, val lon10: Int)

// The three files, in the order of their kind numbers (RUL-three_epo_files).
// `cap`: the most the X1's slot takes for it (the firmware's EPO_CAP): a larger file is never offered.
enum class Kind(val id: Int, val file: String, val label: String, val days: Int, val cap: Int) {
    GR(0, "EPO_GR_3_1.DAT", "GPS + GLONASS", 3, 64 * 1024),
    GAL(1, "EPO_GAL_7.DAT", "Galileo", 7, 64 * 1024),
    BDS(2, "EPO_BDS_3.DAT", "BeiDou", 3, 48 * 1024);

    companion object {
        fun of(id: Int) = entries.firstOrNull { it.id == id }
    }
}

object Messages {
    private fun le(n: Int) = ByteBuffer.allocate(n).order(ByteOrder.LITTLE_ENDIAN)

    // `01`: version, UTC seconds and milliseconds, the place or none, and each file offered (RUL-msg_01_utc, RUL-msg_01_place, RUL-msg_01_files); then the morning
    // start: u8 flags (bit 0 on), u16 start minute of the local day, i16 UTC offset in minutes (local minus UTC),
    // u16 local date of the last start in days since 2000-01-01 — all zero when off; then the zone's next clock change:
    // u32 its UTC seconds (0 none known), i16 the UTC offset in minutes after it; then the leave (Leave.byte); then the battery log held: its id and the next position it lacks, 0 and 0 with none.
    fun header(utcMillis: Long, place: Place10?, files: List<EpoFile>, morning: MorningBlock, leave: Int, held: Pair<Int, Long> = 0 to 0L): ByteArray {
        val b = le(14 + 13 * files.size + 7 + 6 + 1 + 6)
        b.put(0x01).put(X1.VERSION.toByte())
        b.putInt((utcMillis / 1000).toInt()).putShort((utcMillis % 1000).toInt().toShort())
        b.put(if (place != null) 1 else 0)
        b.putShort((place?.lat10 ?: 0).toShort()).putShort((place?.lon10 ?: 0).toShort())
        b.put(files.size.toByte())
        for (f in files) b.put(f.kind.id.toByte()).putInt(f.firstHour.toInt()).putInt(f.data.size).putInt(f.crc.toInt())
        b.put((if (morning.on) 1 else 0).toByte())
        b.putShort(morning.startMinute.toShort()).putShort(morning.utcOffsetMinutes.toShort()).putShort(morning.lastDay.toShort())
        b.putInt(morning.changeUtcSeconds.toInt()).putShort(morning.offsetAfterMinutes.toShort())
        b.put(leave.toByte())
        b.putShort(held.first.toShort()).putInt(held.second.toInt())
        return b.array()
    }

    // A message from the X1 as it came, if it is as long as its kind's fixed part; else the push fails, in words (RUL-msg_short_answer_fails).
    // The battery log's `85` is not judged here: a damaged one is answered with a receipt (LogReceiver). A kind not known is passed, to be ignored.
    fun whole(m: ByteArray): ByteArray {
        if (m.isEmpty()) throw IOException("an empty answer from the X1")
        val type = m[0].toInt() and 0xff
        val least = when (type) {
            X1.WANT -> X1Log.AT + 10
            X1.RESULT_MSG -> 3
            X1.TABLE_RECEIPT, X1.CURVE_RECEIPT -> 4
            else -> 1
        }
        if (m.size < least) throw IOException("an answer cut short: %02X in %d bytes, not %d".format(type, m.size, least))
        return m
    }

    // `81`'s flags byte.
    fun wantFlags(m: ByteArray) = if (m.size >= 3) m[2].toInt() and 0xff else 0

    // `02`: which file, the offset, and up to a chunk of it.
    fun data(kind: Kind, offset: Int, bytes: ByteArray, len: Int): ByteArray {
        val b = le(6 + len)
        b.put(0x02).put(kind.id.toByte()).putInt(offset).put(bytes, offset, len)
        return b.array()
    }

    val END = byteArrayOf(0x03)
}
