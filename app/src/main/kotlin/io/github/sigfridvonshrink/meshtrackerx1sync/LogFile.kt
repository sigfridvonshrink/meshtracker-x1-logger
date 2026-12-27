// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.io.BufferedReader
import java.time.Instant
import java.util.Locale
import java.util.zip.CRC32

// The battery logs of every X1 in one CSV: the export (RUL-app_log_export_all, RUL-app_log_export_marks), and what is loaded back (RUL-load_last_column, RUL-load_cycles_date_in_file, RUL-load_file_sums). For a reader, each line in
// plain values, its time where its boot is dated, the gaps marked; for the app, the line as the X1 wrote it in the last
// column, the date each X1's cycles count from, and at the end the number of lines and a CRC-32 over all of these.
object LogFile {
    class OfX1(val address: String, val cyclesSinceMillis: Long, val segments: List<Segment>) {
        val lines get() = segments.sumOf { it.lines.size }

        // The first and last day dated, in Unix seconds; null when none is.
        fun span(): Pair<Long, Long>? {
            val t = segments.flatMap { s -> Dating.zeros(s).withIndex().filter { it.value != 0L }.map { (i, z) -> z + s.lines[i].second } }
            return if (t.isEmpty()) null else t.min() to t.max()
        }
    }

    class Fault(why: String) : Exception(why)

    private const val HEADING = "x1,log,position,kind,boot,seconds,utc,millivolts,celsius,logger,plugged,charging,rest,loaded,line"
    private const val COLUMNS = 15
    private const val CYCLES = "cycles since"
    private const val END = "end of file"
    private val ADDRESS = Regex("([0-9A-F]{2}:){5}[0-9A-F]{2}")
    private val KINDS = listOf("unreadable", "boot", "anchor", "reading")

    private class Sum {
        private val crc = CRC32()
        fun add(vararg part: Any) = crc.update((part.joinToString(",") + "\n").toByteArray())
        override fun toString() = "%08x".format(Locale.ROOT, crc.value)
    }

    fun write(x1s: Sequence<OfX1>, out: Appendable) {
        val sum = Sum()
        var count = 0L
        out.append(HEADING).append("\r\n")
        for (x in x1s) {
            if (!ADDRESS.matches(x.address)) continue // none paired yet: its lines could not be matched to an X1, nor loaded
            if (x.cyclesSinceMillis > 0) {
                out.append("${x.address},,,$CYCLES,,,${Instant.ofEpochMilli(x.cyclesSinceMillis)},,,,,,,,\r\n")
                sum.add(x.address, CYCLES, x.cyclesSinceMillis)
            }
            for (s in x.segments) {
                val zero = Dating.zeros(s)
                val id = "%04x".format(Locale.ROOT, s.id)
                var boot = 0L
                var next = -1L
                s.lines.forEachIndexed { i, l ->
                    val p = s.positions[i]
                    if (next >= 0 && p != next) out.append("${x.address},$id,$next,gap of ${p - next} lines,,,,,,,,,,,\r\n")
                    next = p + 1
                    if (l.kind == BattLine.BOOT) boot = l.a
                    val sec = l.second
                    val utc = if (zero[i] != 0L && l.kind != BattLine.NONE) Instant.ofEpochSecond(zero[i] + sec).toString() else ""
                    fun f(b: Boolean) = if (b) "1" else "0"
                    val raw = s.hex(i)
                    out.append("${x.address},$id,$p,${KINDS[l.kind]},")
                    out.append(
                        when (l.kind) {
                            BattLine.NONE -> ",,,,,,,,,,"
                            BattLine.READING -> "$boot,$sec,$utc,${l.mv},${l.temp?.let { "%.1f".format(Locale.ROOT, it / 10.0) } ?: ""}," +
                                "${f(l.logger)},${f(l.plugged)},${f(l.charging)},${f(l.rest)},${f(l.loaded)},"
                            else -> "$boot,$sec,$utc,,,,,,,,"
                        },
                    ).append(raw).append("\r\n")
                    sum.add(x.address, id, p, raw)
                    count++
                }
            }
        }
        out.append("$END,,$count,,,,,,,,,,,,$sum\r\n")
    }

    // All of it checked: a Fault, in words for the user, and nothing taken, if one thing is wrong.
    fun read(input: BufferedReader): List<OfX1> {
        class Part(val id: Int) { val positions = ArrayList<Long>(); val raw = java.io.ByteArrayOutputStream() }
        class Of { var since = 0L; val parts = mutableListOf<Part>() }

        // Not a file of this app: told before a long one is read.
        val head = CharArray(HEADING.length).let { b -> var n = 0; while (n < b.size) { val k = input.read(b, n, b.size - n); if (k < 0) break; n += k }; String(b, 0, n) }
        if (head != HEADING || !input.readLine().isNullOrEmpty()) throw Fault("This is not a file made by Export all battery logs.")
        val found = linkedMapOf<String, Of>()
        val sum = Sum()
        var count = 0L
        var row = 1
        var ended = false
        fun wrong(): Nothing = throw Fault("Line $row of the file is damaged or was changed.")
        while (true) {
            val text = input.readLine() ?: break
            row++
            if (text.isEmpty()) continue
            if (ended) wrong()
            val c = text.split(",")
            if (c.size != COLUMNS) wrong()
            if (c[0] == END) {
                if (c[2] != count.toString() || c[14] != sum.toString()) throw Fault("The file is not whole: its lines do not match the count and the checksum at its end.")
                ended = true
                continue
            }
            if (!ADDRESS.matches(c[0])) wrong()
            if (c[3].startsWith("gap of ")) continue
            val x = found.getOrPut(c[0]) { Of() }
            if (c[3] == CYCLES) {
                x.since = try { Instant.parse(c[6]).toEpochMilli() } catch (_: Exception) { wrong() }
                sum.add(c[0], CYCLES, x.since)
                continue
            }
            val id = if (c[1].length == 4 && c[1].all { it in "0123456789abcdefABCDEF" }) c[1].toInt(16) else wrong() // no sign: four hex digits
            val p = c[2].toLongOrNull()?.takeIf { it in 0..0xffffffffL } ?: wrong()
            if (c[14].length != 2 * BattLine.BYTES || c[14].any { it !in "0123456789ABCDEF" }) wrong()
            val raw = ByteArray(BattLine.BYTES) { c[14].substring(2 * it, 2 * it + 2).toInt(16).toByte() }
            if (BattLine.of(raw) == null) wrong()
            // Positions only grow within a log: one that does not is another stretch under the same id.
            val part = x.parts.lastOrNull()?.takeIf { it.id == id && it.positions.last() < p } ?: Part(id).also { x.parts += it }
            part.positions += p
            part.raw.write(raw)
            sum.add(c[0], c[1], p, c[14])
            count++
        }
        if (!ended) throw Fault("The file is not whole: its end is missing.")
        return found.map { (address, x) -> OfX1(address, x.since, x.parts.map { Segment.of(it.id, it.positions.toLongArray(), it.raw.toByteArray()) }) }
    }
}
