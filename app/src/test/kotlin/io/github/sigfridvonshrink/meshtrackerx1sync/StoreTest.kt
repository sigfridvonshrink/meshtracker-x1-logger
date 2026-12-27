// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.content.Context
import android.content.ContextWrapper
import android.content.SharedPreferences
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread

// Each X1's own data (CON-own_found_when_paired_again, CON-own_another_starts_empty, RUL-own_unpairing_forgets_only), over a phone made of a folder and maps.
class StoreTest {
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
    private val b = "BB:00:00:00:00:02"
    private fun line(mv: Int) = BattLine(BattLine.READING, 60, mv = mv, temp = 200, logger = true).bytes()

    // TST-each_x1_finds_its_own_again: The log's lines are still held after the X1 was unpaired and another X1 was paired and used. Verifies RUL-app_log_kept_for_good, RUL-own_known_by_address, CON-own_found_when_paired_again, CON-own_another_starts_empty, RUL-own_nag_one_for_all, RUL-own_tables_given_stay.
    @Test fun eachX1FindsItsOwnAgain() {
        val c: Context = Phone(tmp.newFolder())
        val old = Store(c); old.cyclesSinceMillis = 5; old.lastSeenMillis = 6 // from before X1s were told apart
        val first = Store.of(c, a.lowercase())
        assertEquals(1, first.x1); assertEquals(5L, first.cyclesSinceMillis) // goes to the X1 paired at the update
        first.log.open(0xA1, 0); first.log.append(0, line(4000)); first.x1Table = 170; first.gaveTable(170); first.setNag(false, 9)
        first.forgetX1(); assertEquals(0, first.x1Table); assertEquals(0L, first.lastSeenMillis); assertEquals(1, Store(c).x1); assertEquals(5L, Store(c).cyclesSinceMillis)

        val second = Store.of(c, b)
        assertEquals(2, second.x1); assertEquals(2, Store(c).x1)
        assertEquals(0L, second.cyclesSinceMillis); assertEquals(0, second.x1Table); assertEquals(0 to 0L, second.log.held()) // empty
        assertFalse(second.nagOn) // the user's setting: one for all
        second.log.open(0xB2, 0); second.log.append(0, line(3900) + line(3890)); second.cyclesSinceMillis = 7
        first.lastSeenMillis = 8; assertEquals(0L, Store(c).lastSeenMillis) // a push still going with the first writes to the first

        val again = Store.of(c, a) // A, B, A
        assertEquals(1, again.x1); assertEquals(5L, again.cyclesSinceMillis); assertEquals(setOf(170), again.givenTables) // the X1 cannot tell whose its table is
        assertEquals(0xA1 to 1L, again.log.held()) // its log goes on where it was
        again.log.open(0xA9, 0); again.log.append(0, line(4100)) // emptied or loaded meanwhile: another id, the same battery
        assertEquals(setOf(170), Store.of(c, a).givenTables); assertEquals(2, Store.of(c, a).log.segments().size)
        assertEquals(0xB2 to 2L, Store.of(c, b).log.held())
    }

    // TST-the_export_holds_every_x1: One CSV holds every log of both X1s paired with the phone; the share sheet itself only a phone shows. Verifies RUL-app_log_export_all, RUL-app_log_export_address.
    @Test fun theExportHoldsEveryX1() {
        val c: Context = Phone(tmp.newFolder())
        assertEquals(listOf("unknown"), Store.all(c).map { it.address }) // none paired yet
        Store.of(c, a).log.run { open(0xA1, 0); append(0, line(4000)); open(0xA2, 0); append(0, line(4010)) }
        Store.of(c, b).log.run { open(0xB2, 0); append(0, line(3900)) }
        val csv = StringBuilder().also { LogFile.write(Store.all(c).asSequence().map { s -> LogFile.OfX1(s.address, s.cyclesSinceMillis, s.log.segments()) }, it) }.toString().trim().split("\r\n")
        assertTrue(csv[0].startsWith("x1,log,position,"))
        assertEquals(listOf("$a,00a1", "$a,00a2", "$b,00b2"), csv.drop(1).dropLast(1).map { it.split(",").take(2).joinToString(",") })
        assertTrue(csv.all { l -> l.count { it == ',' } == 14 })
    }

    // The X1 not paired yet is left out: the file holds only what can be loaded.
    // TST-the_export_always_loads: Lines held for an X1 with no address known are not in the export, and the file still loads. Verifies RUL-app_log_export_no_address.
    @Test fun theExportAlwaysLoads() {
        val c: Context = Phone(tmp.newFolder())
        Store(c).run { cyclesSinceMillis = 5_000; log.open(1, 0); log.append(0, line(4000)) }
        val rows = sequenceOf(Store(c), Store(c, 2)).mapIndexed { i, s -> LogFile.OfX1(if (i == 0) s.address else a, 5_000, Store(c).log.segments()) }
        val come = LogFile.read(StringBuilder().also { LogFile.write(rows, it) }.toString().reader().buffered())
        assertEquals(listOf(a), come.map { it.address }); assertEquals(1, come[0].lines)
    }

    // TST-battery_stays_as_last_told: The X1's battery and charge stay as last told, whatever the history drops. Verifies RUL-app_battery_last_told_kept.
    // The X1's battery and charge stay as last told, whatever the 7 days' history drops (RUL-app_battery_last_told_kept).
    // TST-battery_stays_as_last_told_2: A sync kept 8 days after another leaves only the newer in the history. Verifies RUL-app_synclog_7_days_kept, RUL-app_battery_last_told_kept.
    @Test fun theLastBatteryOutlivesTheHistory() {
        val c: Context = Phone(tmp.newFolder()); val s = Store.of(c, a); val day = 86_400_000L
        fun push(at: Long, b: X1Battery?, x: X1Charge?) = PushRecord(at, 5, b != null, listOf("GPS"), 9, true, false, "a \"b\"", "scan", b, x)
        val battery = X1Battery(3900, 60, 24, 170); val charge = X1Charge(X1Charge.CAUSE_BUTTON, 52, 0, 84, 180, 4160, 81, 5, 2)
        assertEquals(null, s.lastBattery()); assertEquals(null, s.lastCharge())
        val told = push(day, battery, charge); s.add(told); s.add(push(9 * day, null, null))
        assertEquals(1, s.history().size); assertEquals(told, s.lastBattery()); assertEquals(told, s.lastCharge())
        s.forgetX1(); assertEquals(told, Store.of(c, a).lastBattery()); assertEquals(null, Store.of(c, b).lastBattery())
        s.add(push(10 * day, battery.copy(percent = 40), null)); assertEquals(40, s.lastBattery()!!.battery!!.percent); assertEquals(told, s.lastCharge())
    }

    // TST-table_kept_and_newer: The X1 keeps one table, uses the newer from its RAM, and at its next start is back at the first. Verifies RUL-table_kept_in_flash, RUL-table_written_once_a_day, RUL-table_written_for_a_change.
    // The X1 keeps table A, uses the newer B from its RAM, and at its next start is back at A (RUL-table_kept_in_flash, RUL-table_written_once_a_day, RUL-table_written_for_a_change): both are this phone's.
    // TST-every_table_given_is_this_phones: After a hundred more tables given only `Store.GIVEN_KEPT` are known, the newest among them (the constant is compared, not the figure 64). Verifies RUL-app_table_own_64, RUL-app_table_own_when_used.
    @Test fun everyTableGivenIsThisPhones() {
        val s = Store.of(Phone(tmp.newFolder()), a)
        fun estimated(x: Double) = BatteryTable(Curve(DoubleArray(99) { (if (it < 50) x else 1.0) }, 0.0), BooleanArray(99), false, 0, false, 0, false)
        fun work(x: Double): Int { s.facts = BatteryFacts(estimated(x), emptyList(), BatteryFacts.NONE.off); return TableChoice.crcOf(s.facts.table!!.message) }
        fun push(told: Int, receipt: Int?): Int? { val k = BatteryKeeper(s); k.tableTold(told); val sent = k.table(told)?.let { TableChoice.crcOf(it) }; if (sent != null && receipt != null) k.tableTold(receipt); return sent }
        val a = work(1.0); assertEquals(a, push(0, a))
        val b = work(1.2); assertEquals(b, push(a, b))
        val c = work(1.4); assertEquals(c, push(a, c)) // told A again after its restart
        assertEquals(setOf(b, a, c), s.givenTables)
        // refused, or no word of it: not given; told in use at the next push, its receipt lost, it is
        val d = work(1.6); assertEquals(d, push(c, c)); assertFalse(d in s.givenTables); assertEquals(d, push(c, null)); assertFalse(d in s.givenTables)
        val e = work(1.8); assertEquals(e, push(d, e)); assertTrue(d in s.givenTables)
        assertEquals(null, push(77, null)) // another phone's
        repeat(100) { s.gaveTable(1000 + it) }; assertEquals(Store.GIVEN_KEPT, s.givenTables.size); assertTrue(1099 in s.givenTables)
    }

    // Two runs at once, the open screen's and a push's: the one that read the log first does not overwrite the other's.
    @Test fun oneWorkingOutAtATime() {
        val s = Store.of(Phone(tmp.newFolder()), a); s.log.open(1, 0); s.log.append(0, line(4000))
        fun facts(l: List<Segment>) = BatteryFacts(null, emptyList(), OffTime(0.0, 0.0, l.sumOf { it.lines.size }))
        val reading = CountDownLatch(1); val go = CountDownLatch(1)
        val slow = thread { BatteryKeeper(s).work { l -> reading.countDown(); go.await(); facts(l) } }
        assertTrue(reading.await(5, TimeUnit.SECONDS))
        s.log.append(1, line(3990))
        val quick = thread { BatteryKeeper(s).work(::facts) }
        quick.join(300); go.countDown(); slow.join(5000); quick.join(5000)
        assertEquals(2, s.facts.off.times)
    }

    @Test fun aLoadWithNothingNewLeavesNoMark() {
        val c: Context = Phone(tmp.newFolder()); val s = Store.of(c, a); s.log.open(1, 0); s.log.append(0, line(4000))
        val same = listOf(LogFile.OfX1(a, 0, s.log.segments()))
        assertEquals(0, Logs.load(c, same)); assertFalse(s.loaded)
        val more = listOf(LogFile.OfX1(a, 0, listOf(Segment.of(1, longArrayOf(0, 1), line(4000) + line(3990)))))
        assertEquals(1, Logs.load(c, more)); assertTrue(s.loaded); assertEquals(0, Logs.load(c, more)); assertTrue(s.loaded)
    }

    // TST-new_phone_loads_logs: A new phone, the file of logs loaded before or after the pairing. Verifies CON-load_same_logs_same_facts, CON-load_twice_changes_nothing.
    // A new phone (CON-load_same_logs_same_facts, CON-load_twice_changes_nothing): the file loaded before or after the pairing gives what the old phone had, and twice changes nothing.
    // TST-new_phone_as_the_old: A new phone that loads the file has the same facts for each X1 as the old phone. Verifies CON-load_same_logs_same_facts, RUL-load_lines_to_own_x1, RUL-load_worked_out_again.
    @Test fun aNewPhoneIsAsTheOldOne() {
        fun use(id: Int) = BattLine(BattLine.BOOT, 1, 1_798_000_000L + id).bytes() + (0..300).map { BattLine(BattLine.READING, it * 600L, mv = 4200 - it * 3, temp = 210, logger = true).bytes() }.reduce { x, y -> x + y }
        fun file(c: Context) = StringBuilder().also { LogFile.write(Store.all(c).asSequence().map { s -> LogFile.OfX1(s.address, s.cyclesSinceMillis, s.log.segments()) }, it) }.toString()
        val old: Context = Phone(tmp.newFolder())
        for ((x, id) in listOf(a to 0xA1, b to 0xB2)) Store.of(old, x).run { log.open(id, 0); log.append(0, use(id)); cyclesSinceMillis = id.toLong() * 1000; BatteryKeeper(this).work() }
        val text = file(old); fun come() = LogFile.read(text.reader().buffered())
        for (first in listOf(null, a, b)) {
            val new: Context = Phone(tmp.newFolder())
            first?.let { Store.of(new, it).run { log.open(0xB2, 200); log.append(200, use(0xB2).copyOfRange(1600, 1800).takeIf { _ -> first == b } ?: ByteArray(0)); cyclesSinceMillis = 99_000_000 } }
            repeat(2) { n -> Logs.load(new, come()).let { if (n == 1) assertEquals(0, it) } }
            for (x in listOf(a, b)) {
                val o = Store.known(old, x)!!; val s = Store.known(new, x)!!
                assertEquals(o.facts.text(), s.facts.text()); assertTrue(s.facts.table != null); assertEquals(o.cyclesSinceMillis, s.cyclesSinceMillis); assertTrue(s.loaded)
                if (first != a) assertEquals(o.log.held(), s.log.held())
            }
            assertEquals(first ?: a, Store(new).address) // the X1 paired stays the one shown
            assertEquals(b, Store.of(new, b).address)
        }
    }
}
