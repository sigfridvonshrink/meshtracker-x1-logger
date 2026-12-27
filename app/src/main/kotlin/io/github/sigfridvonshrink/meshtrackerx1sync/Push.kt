// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.withTimeout
import java.io.IOException

// One push (RUL-push_header_first, RUL-phone_sends_files_wanted, RUL-x1_sends_file_results, from RUL-msg_little_endian to RUL-xfer_early_flash_failure_told): the header, the files the X1 asks for, each file's result before the next, the end.
// Returns what the history keeps, when the X1 kept a new set what it now holds, and whether the morning start opened
// the X1's window. `onHeader`: the header is written, and with it the time and the place went. `onWant` hears the battery and the charge as soon as `81` brings them, before any file is sent: a
// push that fails later has told them all the same.
class PushOutcome(val record: PushRecord, val held: List<HeldFile>?, val byMorning: Boolean)

// The phone's side of the battery log, the table and the charging curve (RUL-app_log_lines_lacked, RUL-app_log_stored_then_receipt, RUL-msg_04_when_sent, RUL-msg_05_log_receipt, RUL-msg_06_when_sent).
interface BatterySide {
    fun held(): Pair<Int, Long>                       // the log's id and the next position lacked
    fun open(log: X1Log)                              // what the X1 will send
    fun store(position: Long, raw: ByteArray): Boolean // true once kept
    fun table(told: Int): ByteArray?                  // `04` when the X1 is to have another table than the one it told
    fun tableTold(crc: Int)                           // the table it uses now
    fun curve(told: Int): ByteArray?                  // `06`, likewise; asked once the table is settled
    fun curveTold(crc: Int)
}

object Push {
    suspend fun run(
        gatt: Link, files: List<EpoFile>, place: Place10?, morning: MorningBlock, leave: Int, startedMillis: Long, side: BatterySide,
        now: () -> Long, onHeader: () -> Unit, onWant: (X1Battery?, X1Charge?) -> Unit,
    ): PushOutcome {
        if (gatt.mtu < X1.LEAST_MTU) throw IOException("MTU ${gatt.mtu}: too small")
        val chunk = X1.chunkFor(gatt.mtu)
        suspend fun next(ms: Long) = Messages.whole(gatt.next(ms)) // every message in passes here
        val header = Messages.header(now(), place, files, morning, leave, side.held())
        gatt.write(header, answered = true)
        onHeader()

        var m = next(10_000)
        val early = mutableMapOf<Kind, Int>()
        while (m[0].toInt() and 0xff == X1.RESULT_MSG) { // a file too big, told before what is wanted
            Kind.of(m[1].toInt())?.let { early[it] = m[2].toInt() }
            m = next(10_000)
        }
        if (m[0].toInt() and 0xff == X1.REFUSED) throw Refusal.of(m)
        if (m[0].toInt() and 0xff != X1.WANT) throw IOException("unexpected answer %02X".format(m[0]))
        val want = m[1].toInt()
        val battery = X1Battery.of(m)
        val charge = X1Charge.of(m)
        val byMorning = Messages.wantFlags(m) and X1.WANT_BY_MORNING != 0 || charge?.cause == X1Charge.CAUSE_MORNING
        onWant(battery, charge)
        val log = X1Log.of(m) ?: throw IOException("an answer of ${m.size} bytes: not version ${X1.VERSION}")
        side.open(log)
        side.tableTold(log.tableCrc)
        side.curveTold(log.curveCrc)
        val wanted = files.filter { want and (1 shl it.kind.id) != 0 }

        val results = early.toMutableMap()
        var bytes = 0
        for (f in wanted) {
            var i = 0
            var o = 0
            while (o < f.data.size) {
                val n = minOf(chunk, f.data.size - o)
                val last = o + n >= f.data.size
                // 15 without an answer, then one with: at most 16 in flight, well under the X1's queue of 64
                gatt.write(Messages.data(f.kind, o, f.data, n), answered = last || i % 16 == 15)
                o += n; i++; bytes += n
            }
            val r = next(20_000) // the file's result, after the X1 has written it to its flash
            if (r[0].toInt() and 0xff == X1.RESULT_MSG) Kind.of(r[1].toInt())?.let { results[it] = r[2].toInt() }
        }
        // The table, then the curve, each answered at once; once more in this push if it was refused or no receipt came, else at the next (RUL-msg_86_sent_again, RUL-msg_87_curve_receipt).
        // A file's result that comes meanwhile is kept with the others.
        suspend fun receipt(kind: Int): ByteArray? = try {
            withTimeout(10_000) {
                var r: ByteArray
                while (true) {
                    r = next(10_000)
                    val type = r[0].toInt() and 0xff
                    if (type == kind) break
                    if (type == X1.RESULT_MSG) Kind.of(r[1].toInt())?.let { results[it] = r[2].toInt() }
                }
                r
            }
        } catch (e: TimeoutCancellationException) {
            currentCoroutineContext().ensureActive() // the whole push out of time, not this receipt alone
            null
        }
        suspend fun give(m: ByteArray, kind: Int, inUse: (Int) -> Unit) {
            for (attempt in 1..2) {
                gatt.write(m, answered = true)
                val r = receipt(kind) ?: continue
                inUse((r[2].toInt() and 0xff) or ((r[3].toInt() and 0xff) shl 8))
                if (r[1].toInt() == 0) break
            }
        }
        side.table(log.tableCrc)?.let { give(it, X1.TABLE_RECEIPT, side::tableTold) }
        side.curve(log.curveCrc)?.let { give(it, X1.CURVE_RECEIPT, side::curveTold) }

        gatt.write(Messages.END, answered = true)
        // What is left of the results, then the battery log until the X1 says done. The log cut short fails for the log
        // alone: the files' results are in by its first message, and the next push goes on from what is kept (RUL-app_log_fails_alone, RUL-app_log_x1_remembers_none).
        val receiver = LogReceiver(log.id, log.from, side::store)
        var telling = false
        var logCut: String? = null
        suspend fun cut(e: Exception) {
            if (e is CancellationException && e !is TimeoutCancellationException) throw e
            currentCoroutineContext().ensureActive() // the whole push out of time, not this message alone
            logCut = "battery log cut short, ${receiver.lines} lines kept"
        }
        while (true) {
            val r = try {
                next(15_000)
            } catch (e: Exception) {
                if (!telling) throw e
                cut(e)
                break
            }
            when (r[0].toInt() and 0xff) {
                X1.RESULT_MSG -> Kind.of(r[1].toInt())?.let { results[it] = r[2].toInt() }
                X1.LOG -> { telling = true; receiver.take(r)?.let { try { gatt.write(it, answered = false) } catch (e: IOException) { cut(e) } catch (e: TimeoutCancellationException) { cut(e) } } }
                X1.DONE -> break
            }
            if (logCut != null) break
        }

        val failed = wanted.filter { results[it.kind] != 0 } + files.filter { it.kind in early.keys && early[it.kind] != 0 && it !in wanted }
        val taken = failed.isEmpty()
        val ok = taken && logCut == null
        val filesText = when {
            !taken -> failed.joinToString(", ") { "${it.kind.label}: ${X1.resultName(results[it.kind] ?: 3)}" }
            wanted.isEmpty() && files.isEmpty() -> "time and place only"
            wanted.isEmpty() -> "up to date"
            wanted.size == files.size -> "whole set · ${wanted.size} files"
            else -> wanted.joinToString(", ") { it.kind.label } + if (wanted.size == 1) " · 1 file" else " · ${wanted.size} files"
        }
        val detail = listOfNotNull(filesText, logCut).joinToString(" · ")
        // The X1 turns to the new set only when every file is whole and right (RUL-slot_used_when_whole, CON-old_set_stays); else it keeps the one it had.
        // Not wanted means held the same or newer: the phone's copy is then a floor for what the X1 holds.
        // A log cut short leaves the files taken as they are (RUL-app_log_fails_alone).
        val held = if (taken && files.isNotEmpty()) files.map { HeldFile(it.kind, it.firstHour, it.lastHour, it.crc) } else null
        val rec = PushRecord(startedMillis, now() - startedMillis, ok, wanted.map { it.kind.label }, bytes, true, place != null, detail, battery = battery, charge = charge)
        return PushOutcome(rec, held, byMorning)
    }

    // What the history keeps of a push that failed before its end: `header`, whether its header was written, since the time and
    // the place, when there was one, ride in it whatever the X1 made of them; `told`, the X1's battery and charge if it got to tell them.
    fun failed(startedMillis: Long, nowMillis: Long, f: Failure, by: String, header: Boolean, place: Place10?, told: Pair<X1Battery?, X1Charge?>) =
        PushRecord(startedMillis, nowMillis - startedMillis, false, emptyList(), 0, header, header && place != null, f.detail, by, told.first, told.second, cut = true)
}
