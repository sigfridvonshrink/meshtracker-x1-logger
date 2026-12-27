// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.content.Context
import android.content.ContextWrapper
import android.content.SharedPreferences
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

// What is kept for each X1, what for all of them, and what an unpairing leaves, over a phone made of a folder and maps.
class MoreStoreOwnTest {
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

    private fun phone(): Context = Phone(tmp.newFolder())
    private val a = "AA:00:00:00:00:01"
    private val b = "BB:00:00:00:00:02"
    private val day = 86_400_000L
    private val t = 1_798_000_000_000L

    private val charge = ChargeRecord(t, 52, 81, 89, 5, true)
    private val push = PushRecord(
        t, 5, true, listOf("GPS"), 9, true, false, "1 file", "scan",
        X1Battery(3900, 60, 24, 170), X1Charge(X1Charge.CAUSE_BUTTON, 52, 0x20, 84, 180, 4160, 81, 5, 2),
    )
    private val facts = BatteryFacts(
        BatteryTable(Curve(DoubleArray(99) { 0.5 }, 1.0), BooleanArray(99) { it > 20 }, true, 1_798_000_000, false, 0, false),
        listOf(DrainDay(20_000, 170)), OffTime(1.0, 20.0, 1),
    )

    // An orbit file of 12 sets of 6 hours from `first`.
    private fun orbits(first: Long) = EpoFile(Kind.GR, ByteArray(12 * EpoFile.RECORD).also { d ->
        for (s in 0 until 12) for (i in 0..2) d[s * EpoFile.RECORD + i] = ((first + 6 * s) shr (8 * i)).toByte()
    })

    private fun heldOf(f: EpoFile) = HeldFile(f.kind, f.firstHour, f.lastHour, f.crc)

    // TST-ownstore_download_leaves_dial: Newer orbits kept on the phone, by hand as a download keeps them and by a download itself with a made-up server, leave the set the X1 holds and the dial's rings as they were. Verifies CON-app_dial_changes_at_push.
    @Test fun aDownloadLeavesTheDial() {
        val c = phone(); val s = Store.of(c, a); val h = 411_576L; val now = GpsTime.millisOf(h + 30)
        fun rings() = Dial.rings(Store(c).held.map { it.coverage }, now)
        val first = orbits(h); s.epo.save(first); s.held = listOf(heldOf(first))
        val before = rings(); assertEquals(1, before.size); assertEquals(GpsTime.millisOf(h + 72), before[0].stopMillis)
        val newer = orbits(h + 24); s.epo.save(newer); s.downloadedMillis = now; s.checkedMillis = now
        assertEquals(h + 24, Store(c).epo.load(Kind.GR)!!.firstHour) // the phone has the newer
        assertEquals(listOf(heldOf(first)), Store(c).held); assertEquals(before, rings())
        s.held = listOf(heldOf(newer)); assertEquals(GpsTime.millisOf(h + 96), rings()[0].stopMillis) // and at a push the dial follows
        // the download itself: the server has a newer file still; the phone keeps it, and what the X1 holds stays
        val newest = orbits(h + 48); val heldBefore = Store(c).held
        Downloads.now(c) { k, _, _ -> if (k == Kind.GR) newest else null }
        assertEquals(h + 48, Store(c).epo.load(Kind.GR)!!.firstHour); assertEquals(heldBefore, Store(c).held)
        // and a server that serves an earlier file again does not put it back (RUL-epo_never_older)
        Downloads.now(c) { k, _, _ -> if (k == Kind.GR) first else null }
        assertEquals(h + 48, Store(c).epo.load(Kind.GR)!!.firstHour)
    }

    // TST-ownstore_charges_two_years: A charge is still kept when another is added 730 days after it and is gone when one is added after 731. Verifies RUL-app_charges_two_years.
    @Test fun theChargesTwoYears() {
        fun after(days: Int): List<ChargeRecord> {
            val s = Store.of(phone(), a)
            assertTrue(s.addCharge(charge)); assertTrue(s.addCharge(charge.copy(unpluggedMillis = t + days * day)))
            return s.charges()
        }
        assertEquals(listOf(charge, charge.copy(unpluggedMillis = t + 730 * day)), after(730))
        assertEquals(listOf(charge.copy(unpluggedMillis = t + 731 * day)), after(731))
    }

    // TST-ownstore_nag_ticked: On a phone with nothing stored the nag is ticked, and it is unticked only once the user has done so. Verifies RUL-app_nag_default_ticked.
    @Test fun theNagIsTickedAtFirst() {
        val c = phone()
        assertTrue(Store(c).nagOn)
        Store(c).setNag(false, t); assertFalse(Store(c).nagOn)
    }

    // TST-ownstore_facts_apart: The table and the drain's days worked out from one X1's log are not another's, and are its own again when it is paired again. Verifies RUL-own_log_apart.
    @Test fun theFactsApart() {
        val c = phone(); Store.of(c, a).facts = facts
        val other = Store.of(c, b).facts; assertNull(other.table); assertTrue(other.days.isEmpty())
        val again = Store.of(c, a).facts; assertNotNull(again.table); assertEquals(facts.text(), again.text())
    }

    // TST-ownstore_charges_apart: One X1's charges and the cycles it last told are not another's, and are still there when it is paired again. Verifies RUL-own_charges_apart.
    @Test fun theChargesApart() {
        val c = phone(); Store.of(c, a).run { addCharge(charge); add(push) }
        Store.of(c, b).run { assertTrue(charges().isEmpty()); assertNull(lastCharge()) }
        val other = charge.copy(unpluggedMillis = t + day, end = 70); Store.of(c, b).addCharge(other)
        assertEquals(listOf(charge), Store.of(c, a).charges()); assertEquals(4160L, Store.of(c, a).lastCharge()!!.charge!!.cyclesHundredths)
        assertEquals(listOf(other), Store.of(c, b).charges())
    }

    // TST-ownstore_times_off_apart: One X1's times switched off are not another's, and are still there when it is paired again. Verifies RUL-own_times_off_apart.
    @Test fun theTimesOffApart() {
        val c = phone(); Store.of(c, a).facts = facts
        assertEquals(OffTime(0.0, 0.0, 0), Store.of(c, b).facts.off)
        assertEquals(OffTime(1.0, 20.0, 1), Store.of(c, a).facts.off)
    }

    // TST-ownstore_sync_log_apart: A sync recorded for one X1 is in its own sync log alone, and still there when it is paired again. Verifies RUL-own_sync_log_apart.
    @Test fun theSyncLogApart() {
        val c = phone(); Store.of(c, a).add(push)
        assertTrue(Store.of(c, b).history().isEmpty())
        val other = push.copy(atMillis = t + day); Store.of(c, b).add(other)
        assertEquals(listOf(push), Store.of(c, a).history()); assertEquals(listOf(other), Store.of(c, b).history())
    }

    // TST-ownstore_unpairing_keeps_data: After an unpairing the X1's battery log, what was worked out from it, its charges, the date its cycles count from and its sync log are as they were. Verifies RUL-own_unpairing_deletes_none.
    @Test fun anUnpairingDeletesNone() {
        val c = phone(); val s = Store.of(c, a); val line = BattLine(BattLine.READING, 60, mv = 4000, temp = 200, logger = true).bytes()
        s.log.open(0xA1, 0); s.log.append(0, line); s.facts = facts; s.addCharge(charge); s.cyclesSinceMillis = t; s.add(push)
        s.forgetX1()
        val left = Store.of(c, a)
        assertEquals(0xA1 to 1L, left.log.held()); assertEquals(1, left.log.segments().single().lines.size)
        assertEquals(facts.text(), left.facts.text()); assertEquals(listOf(charge), left.charges()); assertEquals(t, left.cyclesSinceMillis)
        assertEquals(listOf(push), left.history()); assertEquals(push, left.lastBattery()); assertEquals(push, left.lastCharge())
    }

    // TST-ownstore_morning_for_all: A morning start set while one X1 is paired is read back the same with another. Verifies RUL-own_morning_start_one_for_all.
    @Test fun theMorningStartIsOneForAll() {
        val c = phone(); val set = MorningSetting(true, 400, 9488, 5, 9)
        Store.of(c, a).morning = set
        assertEquals(set, Store.of(c, b).morning)
        Store.of(c, b).morning = set.copy(on = false, changedMillis = 10)
        assertEquals(set.copy(on = false, changedMillis = 10), Store.of(c, a).morning)
    }

    // TST-ownstore_unpairing_forgets: At an unpairing the orbits the X1 holds, when it was last seen and last pushed to, and its table and curve in use are forgotten (the charge under way is dropped by code only a phone runs). Verifies RUL-own_unpairing_forgets_only.
    @Test fun whatAnUnpairingForgets() {
        val c = phone(); val s = Store.of(c, a)
        s.held = listOf(heldOf(orbits(411_576))); s.lastSeenMillis = t; s.lastOkPushMillis = t; s.x1Table = 170; s.x1Curve = 180
        Store(c).run { assertEquals(1, held.size); assertEquals(t, lastSeenMillis); assertEquals(t, lastOkPushMillis); assertEquals(170, x1Table); assertEquals(180, x1Curve) }
        s.forgetX1()
        Store(c).run { assertTrue(held.isEmpty()); assertEquals(0L, lastSeenMillis); assertEquals(0L, lastOkPushMillis); assertEquals(0, x1Table); assertEquals(0, x1Curve) }
    }

    // TST-storage_refusing_stops_nothing: With the storage refusing the history's file, adding a push returns false and throws nothing, the pushes kept before stay, and the battery it told is still the last one known. Verifies RUL-app_storage_full_no_stop.
    @Test fun aStorageThatRefusesStopsNothing() {
        val folder = tmp.newFolder(); val s = Store(Phone(folder)); val t0 = 1_798_000_000_000L
        fun push(at: Long, percent: Int) = PushRecord(at, 5, true, emptyList(), 0, true, false, "up to date", battery = X1Battery(3800, percent, 8 or 16, 164))
        assertTrue(s.add(push(t0, 64)))
        assertTrue(File(folder, "history.json.tmp").mkdir()) // a folder where the file is to be written: the write fails as on a full storage
        assertFalse(s.add(push(t0 + 60_000, 60)))
        assertEquals(listOf(t0), s.history().map { it.atMillis })
        assertEquals(60, s.lastBattery()!!.battery!!.percent)
        assertTrue(File(folder, "charges.json.tmp").mkdir())
        assertFalse(s.addCharge(ChargeRecord(t0, 20, 80, 90, 0, false)))
        assertTrue(s.charges().isEmpty())
    }
}
