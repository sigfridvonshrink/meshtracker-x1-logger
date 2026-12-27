// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.io.File
import java.io.FileOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

// The X1's battery log (spec/firmware.md RUL-log_of_the_cells_life, RUL-log_line_8_bytes, RUL-log_line_position, RUL-battery_log_id) as it comes in a push and as the phone keeps it for good
// (RUL-app_log_kept_for_good).

object Crc {
    // As the firmware's crc8(): polynomial 07 from FF, and never FF.
    fun crc8(b: ByteArray, at: Int, n: Int): Int {
        var c = 0xFF
        for (i in at until at + n) {
            c = c xor (b[i].toInt() and 0xff)
            repeat(8) { c = if (c and 0x80 != 0) ((c shl 1) xor 0x07) and 0xff else (c shl 1) and 0xff }
        }
        return if (c == 0xFF) 0x7F else c
    }

    fun crc16(b: ByteArray, n: Int): Int { // CCITT, from FFFF
        var c = 0xFFFF
        for (i in 0 until n) {
            c = c xor ((b[i].toInt() and 0xff) shl 8)
            repeat(8) { c = if (c and 0x8000 != 0) ((c shl 1) xor 0x1021) and 0xffff else (c shl 1) and 0xffff }
        }
        return c
    }

    fun sealed(b: ByteArray): ByteArray { // its last two bytes set to the CRC-16 of the others
        val c = crc16(b, b.size - 2)
        b[b.size - 2] = c.toByte()
        b[b.size - 1] = (c shr 8).toByte()
        return b
    }

    fun isSealed(b: ByteArray) = b.size > 2 && crc16(b, b.size - 2) == ((b[b.size - 2].toInt() and 0xff) or ((b[b.size - 1].toInt() and 0xff) shl 8))
}

// One line. `a`: the boot's number, or seconds since the boot; `utc` in Unix seconds, 0 none.
data class BattLine(
    val kind: Int, val a: Long, val utc: Long = 0, val mv: Int = 0, val temp: Int? = null, // 0.1 °C
    val logger: Boolean = false, val plugged: Boolean = false, val charging: Boolean = false, val rest: Boolean = false, val loaded: Boolean = false,
) {
    val second get() = if (kind == BOOT) 0 else a // of its boot

    companion object {
        const val NONE = 0 // a place the X1 could not read
        const val BOOT = 1
        const val ANCHOR = 2
        const val READING = 3
        const val BYTES = 8
        const val EPOCH = 1_767_225_600L // 2026-01-01 UTC
        private const val NO_UTC = 0x3FFFFFFFL

        fun of(b: ByteArray, at: Int = 0): BattLine? { // null: damaged
            val kind = (b[at].toInt() and 0xff) shr 4
            if (kind > READING || (b[at + 7].toInt() and 0xff) != Crc.crc8(b, at, 7)) return null
            var v = 0L
            for (i in 0 until 7) v = v shl 8 or (b[at + i].toLong() and 0xff)
            val a = v shr 30 and 0x3FFFFF
            val x = v and NO_UTC
            if (kind != READING) return BattLine(kind, a, if (kind == NONE || x == NO_UTC) 0 else EPOCH + x)
            val t = (x shr 7 and 1023).toInt()
            fun bit(n: Int) = x shr n and 1 == 1L
            return BattLine(kind, a, 0, (x shr 17).toInt(), if (t == 1023) null else t - 400, bit(6), bit(5), bit(4), bit(3), bit(2))
        }
    }

    fun bytes(): ByteArray { // for the tests: its spare bits are not kept
        val x = when (kind) {
            NONE -> 0L
            READING -> (mv.toLong() shl 17) or ((if (temp == null) 1023 else temp + 400).toLong() shl 7) or (if (logger) 64 else 0) or (if (plugged) 32 else 0) or
                (if (charging) 16 else 0) or (if (rest) 8 else 0) or (if (loaded) 4 else 0)
            else -> if (utc == 0L) NO_UTC else utc - EPOCH
        }
        val v = (kind.toLong() shl 52) or (a shl 30) or x
        val b = ByteArray(BYTES) { i -> if (i < 7) (v shr (8 * (6 - i))).toByte() else 0 }
        b[7] = Crc.crc8(b, 0, 7).toByte()
        return b
    }
}

// A stretch of the X1's log under one id: its lines by their positions, which only grow; a jump is a gap (RUL-app_log_gap_marked).
// `raw`: the same lines as the X1 wrote them, 8 bytes each.
class Segment(val id: Int, val positions: LongArray, val lines: List<BattLine>, val raw: ByteArray) {
    fun hex(i: Int) = (0 until BattLine.BYTES).joinToString("") { "%02X".format(java.util.Locale.ROOT, raw[i * BattLine.BYTES + it]) }

    fun part(from: Int, to: Int) = Segment(id, positions.copyOfRange(from, to), lines.subList(from, to), raw.copyOfRange(from * BattLine.BYTES, to * BattLine.BYTES))

    fun sameLine(i: Int, o: Segment, j: Int) = (0 until BattLine.BYTES).all { raw[i * BattLine.BYTES + it] == o.raw[j * BattLine.BYTES + it] }

    // Where the line of position `p` is, negative when it has none.
    fun at(p: Long) = positions.binarySearch(p)

    // The lines of these indices alone.
    fun only(keep: List<Int>): Segment {
        val b = ByteArray(keep.size * BattLine.BYTES)
        keep.forEachIndexed { n, i -> raw.copyInto(b, n * BattLine.BYTES, i * BattLine.BYTES, (i + 1) * BattLine.BYTES) }
        return Segment(id, LongArray(keep.size) { positions[keep[it]] }, keep.map { lines[it] }, b)
    }

    companion object {
        private val NONE = BattLine(BattLine.NONE, 0).bytes()

        // A line damaged where it is kept (the X1's own are checked as they come) is one that cannot be read, in `raw` too:
        // written out again as it is, an export would hold a line that no load takes (RUL-load_all_checked_first).
        fun of(id: Int, positions: LongArray, raw: ByteArray): Segment {
            val r = raw.copyOf()
            val lines = positions.indices.map { i -> BattLine.of(r, i * BattLine.BYTES) ?: BattLine(BattLine.NONE, 0).also { NONE.copyInto(r, i * BattLine.BYTES) } }
            return Segment(id, positions, lines, r)
        }
    }
}

// One X1's log kept for good (RUL-own_log_apart): a file per id in turn, `NNNN_<id>.log`, of 12-byte records — the position, then the line
// as the X1 wrote it — appended and brought to the storage before anything is confirmed.
class BattStore(private val dir: File) {
    private val old = File(dir.path + ".old") // the log before a load, while the new one takes its place
    private var open: Int? = null // the log a push is bringing

    init { synchronized(LOCK) { if (old.exists()) { if (dir.exists()) old.deleteRecursively() else old.renameTo(dir) } } } // a load cut short

    private data class Name(val file: File, val n: Int, val id: Int)

    private fun names(): List<Name> = (dir.listFiles() ?: emptyArray()).mapNotNull { f ->
        val p = f.name.removeSuffix(".log").split("_")
        if (!f.name.endsWith(".log") || p.size != 2) null
        else Name(f, p[0].toIntOrNull() ?: return@mapNotNull null, p[1].toIntOrNull(16) ?: return@mapNotNull null)
    }.sortedBy { it.n }

    // What the header says: the id of the log held, and the next position it lacks; 0 and 0 with none.
    fun held(): Pair<Int, Long> = synchronized(LOCK) {
        val last = names().lastOrNull() ?: return 0 to 0L
        last.id to nextOf(last.file)
    }

    private fun nextOf(f: File): Long {
        val whole = f.length() / RECORD * RECORD
        if (whole == 0L) return 0
        val b = ByteArray(RECORD)
        java.io.RandomAccessFile(f, "r").use { it.seek(whole - RECORD); it.readFully(b) }
        return (ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt().toLong() and 0xffffffffL) + 1
    }

    // The X1 will send its log `id` from position `from` (`81`): the log held under that id goes on, with a gap when `from`
    // is past what it lacks; another id is a log of its own, the same battery's: it was emptied or loaded.
    fun open(id: Int, from: Long): Unit = synchronized(LOCK) {
        open = id
        val all = names()
        val mine = all.lastOrNull { it.id == id } ?: return create((all.lastOrNull()?.n ?: 0) + 1, id)
        // Not the newest here, after a load: it is now.
        if (mine != all.last()) mine.file.renameTo(File(dir, name(all.last().n + 1, id)))
    }

    private fun name(n: Int, id: Int) = "%04d_%04x.log".format(java.util.Locale.ROOT, n, id)
    private fun create(n: Int, id: Int) { dir.mkdirs(); File(dir, name(n, id)).createNewFile() }

    // Lines from `position` on, `raw` 8 bytes each; true once they are in the storage. A line already held under this id, in
    // any of its stretches, is not kept twice (RUL-app_log_line_not_twice); another in the place of one the last stretch
    // holds (the X1 lost its newest and wrote on) begins a stretch of its own (RUL-app_log_other_line_beside). A line the
    // X1 could not read is no other line: the readable one stands, whichever came first.
    fun append(position: Long, raw: ByteArray): Boolean = synchronized(LOCK) {
        val last = names().lastOrNull { open == null || it.id == open } ?: return false
        val sent = Segment.of(last.id, LongArray(raw.size / BattLine.BYTES) { position + it }, raw)
        return try {
            if (position >= nextOf(last.file)) { write(last.file, sent); return true }
            val held = names().filter { it.id == last.id }.map { read(it) }
            val come = sent.only(sent.positions.indices.filter { !heldAlready(held, sent, it) })
            if (come.positions.isEmpty()) return true
            val have = held.last()
            val clash = come.positions.indices.firstOrNull { i -> have.at(come.positions[i]).let { it >= 0 && have.lines[it].kind != BattLine.NONE } } ?: come.positions.size
            val (all, new) = union(have, come.part(0, clash))
            if (new > 0) { // rare: a line held was missing in between; the file is written anew beside it
                val f = File(dir, last.file.name + ".tmp").apply { delete() }
                write(f, all)
                if (!f.renameTo(last.file)) return false
            }
            if (clash < come.positions.size) {
                create(names().last().n + 1, last.id)
                write(names().last().file, come.part(clash, come.positions.size))
            }
            true
        } catch (_: java.io.IOException) {
            false
        }
    }

    // Line `i` of `come` is held already under its id: the same line at its position in one of the stretches, or it is one
    // the X1 could not read where a stretch has a line.
    private fun heldAlready(held: List<Segment>, come: Segment, i: Int) = held.any { s ->
        s.at(come.positions[i]).let { j -> j >= 0 && (come.lines[i].kind == BattLine.NONE || s.sameLine(j, come, i)) }
    }

    // `come` can be joined with `s`: where both have a line, `s`'s is one the X1 could not read.
    private fun fits(s: Segment, come: Segment) = come.positions.indices.all { i -> s.at(come.positions[i]).let { j -> j < 0 || s.lines[j].kind == BattLine.NONE } }

    private fun write(f: File, s: Segment) {
        val b = ByteBuffer.allocate(s.positions.size * RECORD).order(ByteOrder.LITTLE_ENDIAN)
        for (i in s.positions.indices) b.putInt(s.positions[i].toInt()).put(s.raw, i * BattLine.BYTES, BattLine.BYTES)
        val whole = f.length() / RECORD * RECORD
        if (whole != f.length()) java.io.RandomAccessFile(f, "rw").use { it.setLength(whole) } // a write cut short before
        FileOutputStream(f, true).use { it.write(b.array()); it.fd.sync() }
    }

    // Both's lines, each position once, `a`'s where both have one unless the X1 could not read it then; and how many are new to `a`.
    private fun union(a: Segment, b: Segment): Pair<Segment, Int> {
        val at = ArrayList<Long>(a.positions.size + b.positions.size)
        val raw = java.io.ByteArrayOutputStream()
        var i = 0
        var j = 0
        var new = 0
        while (i < a.positions.size || j < b.positions.size) {
            val p = a.positions.getOrElse(i) { Long.MAX_VALUE }
            val q = b.positions.getOrElse(j) { Long.MAX_VALUE }
            val ours = p < q || (p == q && (a.lines[i].kind != BattLine.NONE || b.lines[j].kind == BattLine.NONE))
            at += minOf(p, q)
            if (ours) raw.write(a.raw, i * BattLine.BYTES, BattLine.BYTES) else raw.write(b.raw, j * BattLine.BYTES, BattLine.BYTES)
            if (!ours) new++
            if (p <= q) i++
            if (q <= p) j++
        }
        return Segment.of(a.id, at.toLongArray(), raw.toByteArray()) to new
    }

    private fun read(n: Name): Segment {
        val b = n.file.readBytes()
        val k = b.size / RECORD
        val le = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN)
        val raw = ByteArray(k * BattLine.BYTES)
        for (i in 0 until k) b.copyInto(raw, i * BattLine.BYTES, i * RECORD + 4, (i + 1) * RECORD)
        return Segment.of(n.id, LongArray(k) { le.getInt(it * RECORD).toLong() and 0xffffffffL }, raw)
    }

    fun segments(): List<Segment> = synchronized(LOCK) { names().map { read(it) } }

    // Loaded lines joined with those held (RUL-load_each_line_once, RUL-load_deletes_none, RUL-load_logs_in_order_of_time): each once, none lost, the logs in order of time. Returns how many were new;
    // with `keep` false only counts them. All of it or nothing: the new log is written whole before it takes the old one's place.
    // A loaded line already held under its id is left out; the rest of a stretch joins the first stretch of that id it does
    // not contradict, and one that stands where another line is held is kept beside it, as a stretch of its own.
    fun load(come: List<Segment>, keep: Boolean = true): Int = synchronized(LOCK) {
        val have = segments()
        val all = have.toMutableList()
        val into = IntArray(come.size) { -1 } // where each loaded stretch ended up, for its place in time
        var new = 0
        come.forEachIndexed { n, c ->
            val same = all.indices.filter { all[it].id == c.id }
            val rest = c.only(c.positions.indices.filter { !heldAlready(same.map { k -> all[k] }, c, it) })
            if (rest.positions.isEmpty()) {
                into[n] = same.firstOrNull { c.positions.isNotEmpty() && all[it].at(c.positions[0]) >= 0 } ?: -1
                return@forEachIndexed
            }
            val k = same.firstOrNull { fits(all[it], rest) }
            if (k != null) union(all[k], rest).let { (u, added) -> all[k] = u; new += added; into[n] = k }
            else { all += rest; new += rest.lines.size; into[n] = all.lastIndex }
        }
        if (!keep || new == 0) return new
        // Each log's time: its first dated line's, as it now is; else the one's before it, on the side that has one.
        val own = all.map { Dating.first(it) }
        val lent = LongArray(all.size)
        var t = 0L
        for (k in have.indices) { t = own[k] ?: t; if (own[k] == null) lent[k] = t }
        t = 0L
        for (k in into) if (k >= 0) { t = own[k] ?: t; if (own[k] == null && lent[k] == 0L) lent[k] = t }
        // A stretch with no date and none lent stands after the stretch of its own log before it.
        for (k in all.indices) if (own[k] == null && lent[k] == 0L) (k - 1 downTo 0).firstOrNull { all[it].id == all[k].id }?.let { lent[k] = own[it] ?: lent[it] }
        val out = all.indices.sortedWith(compareBy<Int>({ own[it] ?: lent[it] }, { if (own[it] != null) 0 else 1 }, { it })).map { all[it] }
        val fresh = File(dir.path + ".new").apply { deleteRecursively(); mkdirs() }
        out.forEachIndexed { n, s -> write(File(fresh, name(n + 1, s.id)), s) }
        if (dir.exists() && !dir.renameTo(old)) throw java.io.IOException("the log could not be replaced")
        if (!fresh.renameTo(dir)) { old.renameTo(dir); throw java.io.IOException("the log could not be replaced") }
        old.deleteRecursively()
        new
    }

    companion object {
        const val RECORD = 12
        private val LOCK = Any()
    }
}

// Each line's boot dated: the Unix second of its second 0, from the boot's last anchor — a fix's, if there was
// one — or its own time, the lines before the anchor too; 0 where the boot has neither (RUL-log_dated_by_last_anchor). A gap in the positions ends
// the boot as a boot line does: the lines after it may be another's, dated only by an anchor among them. So does a line the X1 could not read, which may
// have been a boot line; it has no date itself.
object Dating {
    // The first dated line's time, in Unix seconds; null when no boot is dated.
    fun first(s: Segment): Long? = zeros(s).withIndex().firstOrNull { it.value != 0L }?.let { (i, z) -> z + s.lines[i].second }

    fun zeros(s: Segment): LongArray {
        val out = LongArray(s.lines.size)
        var from = 0
        var zero = 0L
        fun close(to: Int) { for (i in from until to) out[i] = zero }
        s.lines.forEachIndexed { i, l ->
            if (i > 0 && s.positions[i] != s.positions[i - 1] + 1) { close(i); from = i; zero = 0 }
            if (l.kind == BattLine.NONE) { close(i); from = i + 1; zero = 0 }
            else if (l.kind == BattLine.BOOT) { close(i); from = i; zero = l.utc }
            else if (l.kind == BattLine.ANCHOR && l.utc != 0L) zero = l.utc - l.a
        }
        close(s.lines.size)
        return out
    }
}

// The log's messages in a push (RUL-msg_85_log, RUL-msg_05_log_receipt `85`, `05`; RUL-app_log_stored_then_receipt, RUL-app_log_receipt_every_8, RUL-app_log_receipt_at_once): each checked — its CRC-16, its lines' CRC-8, its position — stored,
// and only then confirmed: after every 8, after the last, and at once when one is wrong or missing, once until it goes on.
class LogReceiver(private val id: Int, from: Long, private val store: (Long, ByteArray) -> Boolean) {
    var next = from; private set
    var lines = 0; private set
    var wrong = 0; private set
    var complete = false; private set
    private var since = 0
    private var told = false

    // A message in; the receipt to send, or null.
    fun take(m: ByteArray): ByteArray? {
        val n = if (m.size >= OVERHEAD) m[7].toInt() and 0x7f else -1
        val good = n >= 0 && m.size == OVERHEAD + n * BattLine.BYTES && Crc.isSealed(m) && u16(m, 1) == id && u32(m, 3) == next &&
            (0 until n).all { BattLine.of(m, 8 + it * BattLine.BYTES) != null } && (n == 0 || store(next, m.copyOfRange(8, 8 + n * BattLine.BYTES)))
        if (!good) {
            wrong++
            if (told) return null
            told = true
            since = 0
            return receipt()
        }
        told = false
        next += n
        lines += n
        complete = m[7].toInt() and 0x80 != 0
        if (++since < BATCH && !complete) return null
        since = 0
        return receipt()
    }

    private fun receipt() = Crc.sealed(
        ByteBuffer.allocate(9).order(ByteOrder.LITTLE_ENDIAN).put(X1.LOG_RECEIPT.toByte()).putShort(id.toShort()).putInt(next.toInt()).array(),
    )

    private fun u16(b: ByteArray, at: Int) = (b[at].toInt() and 0xff) or ((b[at + 1].toInt() and 0xff) shl 8)
    private fun u32(b: ByteArray, at: Int) = u16(b, at).toLong() or (u16(b, at + 2).toLong() shl 16)

    companion object {
        const val OVERHEAD = 10
        const val BATCH = 8
    }
}
