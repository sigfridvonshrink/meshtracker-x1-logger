// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.content.Context
import android.content.ContextWrapper
import android.content.SharedPreferences
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

// The file of battery logs, row by row, and what a load and an unpairing leave on the phone, over a phone made of a folder and maps.
class MoreLoadedLogsTest {
    @get:Rule val tmp = TemporaryFolder()

    private class Prefs : SharedPreferences {
        val m = mutableMapOf<String, Any?>()
        @Suppress("UNCHECKED_CAST") private fun <T> v(k: String?, d: T) = (if (k in m) m[k] else d) as T
        override fun getAll() = m
        override fun getString(k: String?, d: String?) = v(k, d)
        override fun getStringSet(k: String?, d: MutableSet<String>?) = v(k, d)
        override fun getInt(k: String?, d: Int) = v(k, d)
        override fun getLong(k: String?, d: Long) = v(k, d)
        override fun getFloat(k: String?, d: Float) = v(k, d)
        override fun getBoolean(k: String?, d: Boolean) = v(k, d)
        override fun contains(k: String?) = k in m
        override fun registerOnSharedPreferenceChangeListener(l: SharedPreferences.OnSharedPreferenceChangeListener?) {}
        override fun unregisterOnSharedPreferenceChangeListener(l: SharedPreferences.OnSharedPreferenceChangeListener?) {}
        override fun edit() = object : SharedPreferences.Editor {
            private fun put(k: String?, x: Any?) = apply { m[k!!] = x }
            override fun putString(k: String?, x: String?) = put(k, x)
            override fun putStringSet(k: String?, x: MutableSet<String>?) = put(k, x)
            override fun putInt(k: String?, x: Int) = put(k, x)
            override fun putLong(k: String?, x: Long) = put(k, x)
            override fun putFloat(k: String?, x: Float) = put(k, x)
            override fun putBoolean(k: String?, x: Boolean) = put(k, x)
            override fun remove(k: String?) = apply { m.remove(k) }
            override fun clear() = apply { m.clear() }
            override fun commit() = true
            override fun apply() {}
        }
    }

    private class Phone(val files: File) : ContextWrapper(null) {
        val prefs = mutableMapOf<String, Prefs>()
        override fun getFilesDir() = files
        override fun getSharedPreferences(name: String, mode: Int): SharedPreferences = prefs.getOrPut(name) { Prefs() }
    }

    private val a = "AA:00:00:00:00:01"
    private fun reading(s: Long, mv: Int, loaded: Boolean = false) = BattLine(BattLine.READING, s, mv = mv, temp = 200, logger = true, loaded = loaded).bytes()
    private fun csv(x: LogFile.OfX1) = StringBuilder().also { LogFile.write(sequenceOf(x), it) }.toString()
    private fun read(rows: List<String>) = LogFile.read((rows.joinToString("\r\n") + "\r\n").reader().buffered())
    private fun rows(text: String) = text.trimEnd().split("\r\n")
    private fun export(c: Context) = StringBuilder().also { LogFile.write(Store.all(c).asSequence().map { s -> LogFile.OfX1(s.address, s.cyclesSinceMillis, s.log.segments()) }, it) }.toString()

    // TST-logrows_loaded_and_gaps_marked: A loaded reading has 1 in the column named loaded and another 0, and a gap has a row of its own. Verifies RUL-app_log_export_marks.
    @Test fun loadedLinesAndGapsAreMarked() {
        val r = rows(csv(LogFile.OfX1(a, 0, listOf(Segment.of(1, longArrayOf(0, 1, 5), reading(60, 4000, loaded = true) + reading(120, 3990) + reading(180, 3980))))))
        val loaded = r[0].split(",").indexOf("loaded"); assertEquals(13, loaded)
        val c = r.drop(1).dropLast(1).map { it.split(",") }
        assertEquals(listOf("reading", "reading", "gap of 3 lines", "reading"), c.map { it[3] })
        assertEquals(listOf("1", "0", "", "0"), c.map { it[loaded] })
    }

    // TST-logrows_line_as_written: The last field of a line's row is the line as the X1 wrote it, its CRC-8 the last byte. Verifies RUL-load_last_column.
    @Test fun theLastColumnIsTheLineAsWritten() {
        val line = "3003935DC8ABC051" // 3661 s, 3812 mV, -5.7 °C, logging
        val raw = ByteArray(8) { line.substring(2 * it, 2 * it + 2).toInt(16).toByte() }
        val r = rows(csv(LogFile.OfX1(a, 0, listOf(Segment.of(1, longArrayOf(0), raw))))); assertEquals(3, r.size)
        val c = r[1].split(","); assertEquals(15, c.size); assertEquals(line, c.last())
        assertEquals(0x51, Crc.crc8(raw, 0, 7))
    }

    // TST-logrows_what_the_sum_leaves_out: The file ends with the number of its lines, a changed plain value or a gap's row gone is still read as the same logs, and a changed date of the cycles is refused. Verifies RUL-load_file_sums.
    @Test fun whatTheSumLeavesOut() {
        val s = Segment.of(0xB, longArrayOf(1, 2, 9), reading(60, 4000) + reading(120, 3990) + reading(180, 3980))
        val r = rows(csv(LogFile.OfX1(a, 1_797_000_000_123, listOf(s))))
        assertEquals("3", r.last().split(",")[2])
        fun same(t: List<String>) = read(t).single().let { x ->
            assertEquals(1_797_000_000_123, x.cyclesSinceMillis)
            val o = x.segments.single(); assertEquals(s.id, o.id); assertArrayEquals(s.positions, o.positions); assertArrayEquals(s.raw, o.raw)
        }
        same(r)
        fun changed(row: Int, column: Int, to: String) = r.mapIndexed { i, t -> if (i != row) t else t.split(",").toMutableList().also { assertNotEquals(to, it[column]); it[column] = to }.joinToString(",") }
        val first = r.indexOfFirst { ",reading," in it }; val mv = r[0].split(",").indexOf("millivolts")
        assertEquals("4000", r[first].split(",")[mv]); same(changed(first, mv, "3111"))
        val gap = r.indexOfFirst { "gap of" in it }; assertTrue(gap > 0); same(r.filterIndexed { i, _ -> i != gap })
        val date = r.indexOfFirst { "cycles since" in it }
        assertThrows(LogFile.Fault::class.java) { read(changed(date, 6, "2026-01-02T03:04:05Z")) }
    }

    // TST-loadedlogs_earlier_date_stays: Of the phone's own date for the cycles and the file's, the earlier stays, whichever of the two it is. Verifies RUL-load_earlier_cycles_date.
    @Test fun theEarlierDateStays() {
        for ((own, come) in listOf(1_000L to 5_000L, 5_000L to 1_000L)) {
            val c: Context = Phone(tmp.newFolder()); Store.of(c, a).cyclesSinceMillis = own
            Logs.load(c, listOf(LogFile.OfX1(a, come, listOf(Segment.of(1, longArrayOf(0), reading(60, 4000))))))
            assertEquals(1_000L, Store.of(c, a).cyclesSinceMillis); assertEquals(1, Store.of(c, a).log.segments().size)
        }
    }

    // TST-loadedlogs_not_in_the_file: The sync log, the charges, the nag and the morning start change nothing in the export, and a new phone that loads it has none of them. Verifies RUL-load_not_in_file.
    @Test fun whatIsNotInTheFile() {
        val old: Context = Phone(tmp.newFolder()); val s = Store.of(old, a)
        s.log.open(0xA1, 0); s.log.append(0, reading(60, 4000)); s.cyclesSinceMillis = 1_000
        val before = export(old)
        s.add(PushRecord(9_000, 5, true, listOf("Galileo"), 9, true, true, "1 file", battery = X1Battery(3900, 60, 24, 170)))
        assertTrue(s.addCharge(ChargeRecord(8_000, 52, 81, 89, 5, true)))
        s.setNag(false, 7_000); s.morning = MorningSetting(on = true, startMinute = 400, lastDay = 9488, days = 3, changedMillis = 6_000)
        assertEquals(1, s.history().size); assertEquals(1, s.charges().size); assertFalse(s.nagOn); assertTrue(s.morning.on)
        assertEquals(before, export(old))
        val new: Context = Phone(tmp.newFolder())
        assertEquals(1, Logs.load(new, LogFile.read(export(old).reader().buffered())))
        val n = Store.known(new, a)!!
        assertEquals(1, n.log.segments().single().lines.size) // the log came
        assertTrue(n.history().isEmpty()); assertTrue(n.charges().isEmpty()); assertTrue(n.nagOn); assertEquals(MorningSetting(), n.morning)
    }

    // TST-loadedlogs_unpairing_empties_the_set: The set the X1 holds, as a push left it, is empty after an unpairing. Verifies RUL-app_x1_holds_from_last_push.
    @Test fun anUnpairingEmptiesTheSetHeld() {
        val c: Context = Phone(tmp.newFolder()); val set = listOf(HeldFile(Kind.GR, 411_576, 411_642, 0xCBF43926L), HeldFile(Kind.BDS, 411_576, 411_642, 7))
        Store.of(c, a).held = set; assertEquals(set, Store.of(c, a).held)
        Store.of(c, a).forgetX1(); assertEquals(emptyList<HeldFile>(), Store.of(c, a).held)
    }
}
