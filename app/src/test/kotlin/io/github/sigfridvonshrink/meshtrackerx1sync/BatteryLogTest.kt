// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.IOException
import kotlin.random.Random

private fun hex(s: String) = ByteArray(s.length / 2) { s.substring(2 * it, 2 * it + 2).toInt(16).toByte() }
private fun boot(n: Long, utc: Long = 0) = BattLine(BattLine.BOOT, n, utc)
private fun anchor(s: Long, utc: Long) = BattLine(BattLine.ANCHOR, s, utc)
private fun on(s: Long, mv: Int, temp: Int? = 200) = BattLine(BattLine.READING, s, 0, mv, temp, logger = true)
private fun off(s: Long, mv: Int) = BattLine(BattLine.READING, s, 0, mv)
private fun cable(s: Long, mv: Int, charging: Boolean) = BattLine(BattLine.READING, s, 0, mv, plugged = true, charging = charging)
private fun segment(lines: List<BattLine>, id: Int = 1, from: Long = 0) = Segment.of(id, LongArray(lines.size) { from + it }, lines.map { it.bytes() }.fold(ByteArray(0)) { a, b -> a + b })
private fun csv(vararg s: Segment, address: String = "AA:BB:CC:DD:EE:01", since: Long = 0) = StringBuilder().also { LogFile.write(sequenceOf(LogFile.OfX1(address, since, s.toList())), it) }.toString()

// The X1's end of a push, as the firmware's LogSender and push.cpp have it, over a link that can spoil and break.
private class FakeX1(val id: Int, val lines: List<ByteArray>, val oldest: Long = 0) {
    var table = 0
    var tableMessage: ByteArray? = null
    var refuseTables = 0
    val next get() = oldest + lines.size

    inner class Conversation(val spoil: Double, val cutAfter: Int, val rnd: Random) : Link {
        override val mtu = 247
        val air = ArrayDeque<ByteArray>()
        var heard = 0
        var from = 0L; var confirmed = 0L; var at = 0L; var out = 0; var lastSent = false; var stuck = 0; var telling = false; var failed = false
        fun say(b: ByteArray) { air += b }
        fun send() {
            while (telling && out < 8 && !lastSent) {
                val n = minOf(29, (next - at).toInt())
                val m = ByteArray(10 + 8 * n)
                m[0] = 0x85.toByte(); m[1] = id.toByte(); m[2] = (id shr 8).toByte()
                for (i in 0..3) m[3 + i] = (at shr (8 * i)).toByte()
                m[7] = (n or (if (at + n == next) 0x80 else 0)).toByte()
                for (i in 0 until n) lines[(at - oldest).toInt() + i].copyInto(m, 8 + 8 * i)
                Crc.sealed(m)
                say(m); at += n; out++; lastSent = at == next
            }
        }
        override suspend fun write(b: ByteArray, answered: Boolean) {
            when (b[0].toInt()) {
                1 -> {
                    val h = (b[b.size - 6].toInt() and 0xff) or ((b[b.size - 5].toInt() and 0xff) shl 8)
                    var n = 0L; for (i in 0..3) n = n or ((b[b.size - 4 + i].toLong() and 0xff) shl (8 * i))
                    from = if (h == id && n in oldest..next) n else oldest
                    val w = ByteArray(36); w[0] = 0x81.toByte(); w[6] = 16; w[10] = 0xff.toByte()
                    w[26] = table.toByte(); w[27] = (table shr 8).toByte(); w[28] = id.toByte(); w[29] = (id shr 8).toByte()
                    for (i in 0..3) w[30 + i] = (from shr (8 * i)).toByte()
                    say(w)
                }
                4 -> {
                    val ok = Crc.isSealed(b) && refuseTables-- <= 0
                    if (ok) { tableMessage = b; table = Crc.crc16(b, b.size - 2) }
                    say(byteArrayOf(0x86.toByte(), if (ok) 0 else 1, table.toByte(), (table shr 8).toByte()))
                }
                3 -> { telling = true; at = from; confirmed = from; send() }
                5 -> {
                    if (!Crc.isSealed(b) || b.size != 9 || !telling) return
                    var n = 0L; for (i in 0..3) n = n or ((b[3 + i].toLong() and 0xff) shl (8 * i))
                    if (n < confirmed || n > at) return
                    if (n == next && lastSent) { telling = false; say(byteArrayOf(0x83.toByte())); return }
                    if (n > confirmed) stuck = 0 else if (++stuck >= 3) { failed = true; telling = false; return }
                    confirmed = n; at = n; out = 0; lastSent = false
                    send()
                }
            }
        }
        override suspend fun next(ms: Long): ByteArray {
            val b = air.removeFirstOrNull() ?: throw IOException("the X1 hung up") // its 2 s without a receipt are over
            if (b[0] != 0x85.toByte()) return b
            if (heard++ == cutAfter) throw IOException("the X1 hung up")
            return if (rnd.nextDouble() < spoil) b.copyOf().also { it[rnd.nextInt(it.size - 1) + 1] = (it[1] + 1 + rnd.nextInt(254)).toByte() } else b
        }
    }
}

class BatteryLogTest {
    @get:Rule val tmp = TemporaryFolder()

    @Test fun aLineAsTheFirmwareWritesIt() {
        val b = hex("3003935DC8ABC051") // printed by the firmware's tests: 3661 s, 3812 mV, -5.7 °C, logging
        val l = BattLine.of(b)!!
        assertEquals(BattLine(BattLine.READING, 3661, 0, 3812, -57, logger = true), l)
        assertArrayEquals(b, l.bytes())
        for (i in 0 until 64) assertNull(BattLine.of(b.copyOf().also { it[i / 8] = (it[i / 8].toInt() xor (1 shl i % 8)).toByte() }))
        for (x in listOf(boot(7, 1_798_000_000), boot(8), anchor(90, 1_798_000_090), cable(5, 4343, false), BattLine(BattLine.NONE, 0), on(9, 3700, null))) assertEquals(x, BattLine.of(x.bytes()))
        assertNull(BattLine.of(ByteArray(8) { -1 }))
    }

    private class Side(val store: BattStore, var give: ByteArray? = null) : BatterySide {
        var told = mutableListOf<Int>()
        var fail = false
        override fun held() = store.held()
        override fun open(log: X1Log) = store.open(log.id, log.from)
        override fun store(position: Long, raw: ByteArray) = !fail && store.append(position, raw)
        override fun table(told: Int) = give?.takeIf { TableChoice.crcOf(it) != told }
        override fun tableTold(crc: Int) { told += crc }
        override fun curve(told: Int): ByteArray? = null
        override fun curveTold(crc: Int) {}
    }

    private fun push(link: Link, side: Side) = runBlocking { Push.run(link, emptyList(), null, MorningBlock.OFF, 0, 0, side, { 0 }, {}, { _, _ -> }) }

    private val many = (listOf(boot(1, 1_798_000_000)) + (1..1500).map { on(it * 60L, 4300 - it / 2) }).map { it.bytes() }

    // TST-the_whole_log_then_only_new: What the phone keeps after a push is line for line, and at the same positions, what the X1 sent. Verifies RUL-app_log_kept_as_it_came.
    @Test fun theWholeLogThenOnlyWhatIsNew() {
        val x = FakeX1(0xBEEF, many)
        val side = Side(BattStore(tmp.newFolder()))
        val o = push(x.Conversation(0.0, -1, Random(1)), side)
        assertTrue(o.record.ok); assertEquals("time and place only", o.record.detail)
        assertEquals(0xBEEF to 1501L, side.held())
        val s = side.store.segments().single()
        assertEquals(many.map { BattLine.of(it) }, s.lines); assertEquals(1500L, s.positions.last())
        val c = x.Conversation(0.0, -1, Random(1)); push(c, side); assertEquals(1, c.heard); assertEquals(1501, side.store.segments().single().lines.size) // nothing new
        val y = FakeX1(0xBEEF, many + on(99_999, 3500).bytes()); push(y.Conversation(0.0, -1, Random(1)), side)
        assertEquals(1502, side.store.segments().single().lines.size)
    }

    // TST-damage_and_cuts_lose_nothing: With messages damaged on the way, the later ones that arrive after a damaged one are not taken in its place, so the log kept is line for line the X1's. Verifies RUL-app_log_checks_position.
    @Test fun damageAndCutsLoseNothingAndDoubleNothing() {
        val rnd = Random(7)
        var cuts = 0
        repeat(60) { k ->
            val x = FakeX1(0x0102, many)
            val side = Side(BattStore(tmp.newFolder()))
            var tries = 0
            while (side.held().second != x.next && ++tries < 200) {
                val o = try { push(x.Conversation(0.06, if (k % 2 == 0) rnd.nextInt(50) else -1, rnd), side) } catch (e: IOException) { null } // cut before its first message
                if (o != null && "cut short" in o.record.detail) { cuts++; assertFalse(o.record.ok) } // failed, for the log alone
            }
            assertEquals(many.map { BattLine.of(it) }, side.store.segments().single().lines)
        }
        assertTrue(cuts > 20)
    }

    // TST-not_stored_is_not_confirmed: Lines the phone could not write are not confirmed and are sent again at the next push. Verifies RUL-app_log_stored_then_receipt.
    @Test fun notStoredIsNotConfirmed() {
        val x = FakeX1(5, many); val side = Side(BattStore(tmp.newFolder())); side.fail = true
        val o = push(x.Conversation(0.0, -1, Random(1)), side)
        assertFalse(o.record.ok); assertTrue("0 lines kept" in o.record.detail); assertEquals(0L, side.held().second)
        side.fail = false; push(x.Conversation(0.0, -1, Random(1)), side); assertEquals(1501L, side.held().second)
    }

    // TST-gaps_and_another_log: Lines that come from past what was lacked go into the same log, and the export has a row naming the gap and its length. Verifies RUL-app_log_gap_marked.
    @Test fun gapsAndAnotherLog() {
        val st = BattStore(tmp.newFolder()); assertEquals(0 to 0L, st.held())
        fun raw(vararg l: BattLine) = l.map { it.bytes() }.reduce { a, b -> a + b }
        st.open(0xA1, 0); assertTrue(st.append(0, raw(boot(1), on(60, 4000)))); assertEquals(0xA1 to 2L, st.held())
        st.open(0xA1, 508); st.append(508, raw(on(90, 3990))); assertEquals(1, st.segments().size); assertEquals(509L, st.held().second) // a gap in the same log
        val csv = csv(*st.segments().toTypedArray())
        assertTrue("AA:BB:CC:DD:EE:01,00a1,2,gap of 506 lines,,,,,,,,,,,\r\n" in csv); assertTrue(csv.lines().filter { it.isNotEmpty() }.all { l -> l.count { it == ',' } == 14 })
        st.open(0xA1, 700); assertEquals(1, st.segments().size) // paired again: the same log goes on
        st.open(0xB2, 0); st.append(0, raw(boot(1))); assertEquals(listOf(0xA1, 0xB2), st.segments().map { it.id }) // emptied or loaded
    }

    @Test fun aWriteCutShortIsTakenBack() {
        val dir = tmp.newFolder(); val st = BattStore(dir); st.open(9, 0); st.append(0, boot(1).bytes() + on(60, 4000).bytes())
        dir.listFiles()!!.single().appendBytes(ByteArray(7))
        assertEquals(2L, st.held().second); assertTrue(st.append(2, on(120, 3990).bytes())); assertEquals(listOf(4000, 3990), st.segments().single().lines.drop(1).map { it.mv })
    }

    // Lines the app has come again from the X1's oldest: none is kept twice, and a log loaded meanwhile is the newest again.
    // TST-lines_that_come_again: Lines sent again from the oldest leave the log held as it was, with only the new line added. Verifies RUL-app_log_line_not_twice, RUL-app_log_other_line_beside, RUL-app_log_file_per_id.
    @Test fun linesThatComeAgain() {
        fun raw(l: List<BattLine>) = l.map { it.bytes() }.reduce { a, b -> a + b }
        val l = listOf(boot(1, 1_798_000_000)) + (1..9L).map { on(it * 60, 4000 - it.toInt() * 10) }
        val st = BattStore(tmp.newFolder()); st.open(7, 0); st.append(0, raw(l)); val was = st.segments().single().raw
        st.open(7, 0); assertTrue(st.append(0, raw(l.take(6)))); assertTrue(st.append(6, raw(l.drop(6) + on(700, 3800))))
        assertArrayEquals(was + on(700, 3800).bytes(), st.segments().single().raw)
        // the X1 lost its newest line and wrote another in its place: both are kept
        assertTrue(st.append(9, raw(listOf(on(710, 3790), on(720, 3780)))))
        assertEquals(listOf(11, 2), st.segments().map { it.lines.size }); assertEquals(7 to 11L, st.held())
        // a hole filled
        val h = BattStore(tmp.newFolder()); h.open(7, 0); h.append(0, raw(l.take(3))); h.append(6, raw(l.drop(6))); h.append(2, raw(l.drop(2)))
        assertArrayEquals(was, h.segments().single().raw)
        // another log is the last here; the X1 goes on with the first
        val o = BattStore(tmp.newFolder()); o.open(7, 0); o.append(0, raw(l)); o.open(8, 0); o.append(0, raw(l.take(2))); o.open(7, 10); o.append(10, raw(listOf(on(700, 3800))))
        assertEquals(listOf(8, 7), o.segments().map { it.id }); assertEquals(7 to 11L, o.held())
    }

    private fun rawOf(l: List<BattLine>) = l.map { it.bytes() }.reduce { a, b -> a + b }
    private fun stretch(id: Int, l: List<BattLine>, from: Long = 0) = Segment.of(id, LongArray(l.size) { from + it }, rawOf(l))

    // TST-load_keeps_a_line_that_differs: A loaded line that differs from the one held at its position is kept beside it and counted as new, the lines held already are not kept twice, and the other order of the same two keeps the same twelve lines; sent again from the oldest by the X1 afterwards, nothing is added. Verifies RUL-load_deletes_none, RUL-load_each_line_once, RUL-app_log_line_not_twice.
    @Test fun aLoadKeepsALineThatDiffers() {
        val l = listOf(boot(1, 1_798_000_000)) + (1..9L).map { on(it * 60, 4000 - it.toInt() * 10) }
        val other = l.take(8) + on(900, 3700) + on(960, 3690) // the X1 lost its two newest and wrote on
        val st = BattStore(tmp.newFolder()); st.open(7, 0); st.append(0, rawOf(l))
        assertEquals(2, st.load(listOf(stretch(7, other))))
        assertEquals(listOf(10, 2), st.segments().map { it.lines.size }); assertEquals(listOf(8L, 9L), st.segments()[1].positions.toList())
        assertEquals(listOf(3700, 3690), st.segments()[1].lines.map { it.mv })
        assertEquals(0, st.load(listOf(stretch(7, other)))); assertEquals(0, st.load(listOf(stretch(7, l))))
        val o = BattStore(tmp.newFolder()); o.open(7, 0); o.append(0, rawOf(other))
        assertEquals(2, o.load(listOf(stretch(7, l)))); assertEquals(12, o.segments().sumOf { it.lines.size })
        assertEquals(setOf(3910, 3700, 3690), (o.segments().flatMap { it.lines }.map { it.mv }.toSet() intersect setOf(3910, 3700, 3690)))
        st.open(7, 0); assertTrue(st.append(0, rawOf(other))); assertTrue(st.append(0, rawOf(l)))
        assertEquals(12, st.segments().sumOf { it.lines.size })
    }

    // TST-unreadable_is_no_other_line: A line the X1 could not read once and can read at another sending is one line, the readable one, whichever came first, in one stretch. Verifies RUL-app_log_line_not_twice, RUL-app_log_other_line_beside.
    @Test fun anUnreadableLineIsNoOtherLine() {
        val none = BattLine(BattLine.NONE, 0)
        val l = listOf(boot(1, 1_798_000_000), on(60, 4000), on(120, 3990), on(180, 3980))
        val st = BattStore(tmp.newFolder()); st.open(7, 0); st.append(0, rawOf(listOf(l[0], l[1], none, l[3])))
        st.open(7, 0); assertTrue(st.append(0, rawOf(l)))
        assertEquals(listOf(4000, 3990, 3980), st.segments().single().lines.drop(1).map { it.mv })
        st.open(7, 0); assertTrue(st.append(0, rawOf(listOf(l[0], none, l[2], l[3]))))
        assertEquals(listOf(4000, 3990, 3980), st.segments().single().lines.drop(1).map { it.mv })
        // and in a load: the readable line takes the unreadable one's place, in the same stretch
        val h = BattStore(tmp.newFolder()); h.open(7, 0); h.append(0, rawOf(listOf(l[0], l[1], none, l[3])))
        assertEquals(1, h.load(listOf(stretch(7, l)))); assertEquals(listOf(4000, 3990, 3980), h.segments().single().lines.drop(1).map { it.mv })
    }

    // TST-loaded_logs_in_time_whichever_side: A log held with no date takes its place in time from the file that dates it, or from the log before it in the file, so the order after a load does not depend on which phone held what. Verifies RUL-load_logs_in_order_of_time.
    @Test fun loadedLogsAreInTimeWhicheverSideHeldThem() {
        val l1 = listOf(boot(1, 1_798_000_000), on(60, 4000)); val l3 = listOf(boot(1, 1_798_500_000), on(60, 3900))
        val undated = listOf(boot(1), on(60, 3950), on(120, 3940))
        // held alone and never dated: after the log that stands before it in the file
        val b = BattStore(tmp.newFolder()); b.open(2, 0); b.append(0, rawOf(undated))
        assertEquals(4, b.load(listOf(stretch(1, l1), stretch(2, undated), stretch(3, l3))))
        assertEquals(listOf(1, 2, 3), b.segments().map { it.id })
        // held undated, dated by the file: by its date
        val dated = undated + anchor(180, 1_798_200_000) + on(240, 3930)
        val c = BattStore(tmp.newFolder()); c.open(2, 0); c.append(0, rawOf(undated))
        assertEquals(4, c.load(listOf(stretch(1, l1), stretch(2, dated))))
        assertEquals(listOf(1, 2), c.segments().map { it.id })
    }

    // TST-damaged_record_is_unreadable_line: A record damaged where the phone keeps it reads as a line that cannot be read, and its bytes are those of such a line, which a load takes. Verifies RUL-load_all_checked_first.
    @Test fun aDamagedRecordIsAnUnreadableLine() {
        val good = on(60, 4000).bytes(); val bad = good.copyOf().also { it[3] = (it[3].toInt() xor 0x40).toByte() }
        val s = Segment.of(7, longArrayOf(0, 1), good + bad)
        assertEquals(BattLine.NONE, s.lines[1].kind); assertEquals(BattLine.READING, s.lines[0].kind)
        assertNotNull(BattLine.of(s.raw, 8)); assertArrayEquals(BattLine(BattLine.NONE, 0).bytes(), s.raw.copyOfRange(8, 16))
        assertArrayEquals(good, s.raw.copyOfRange(0, 8))
    }

    private fun table(estimated: Boolean) = BatteryTable(Curve.fresh, BooleanArray(Curve.fresh.steps.size) { !estimated }, !estimated, 0, false, 0, false)

    // TST-table_goes_and_is_answered: In a push the X1 gets the app's table when it uses another, and is not sent it again once it has it. Verifies CON-app_table_sent_next_sync, RUL-msg_04_when_sent.
    @Test fun theTableGoesAndIsAnswered() {
        val t = Curve.fresh.message(fresh = true, measured = true)
        val x = FakeX1(5, many.take(3)); val side = Side(BattStore(tmp.newFolder()), t)
        push(x.Conversation(0.0, -1, Random(1)), side); assertArrayEquals(t, x.tableMessage); assertEquals(listOf(0, TableChoice.crcOf(t)), side.told)
        x.tableMessage = null; push(x.Conversation(0.0, -1, Random(1)), side); assertNull(x.tableMessage) // it has it
        x.table = 0; x.refuseTables = 1; push(x.Conversation(0.0, -1, Random(1)), side); assertNotNull(x.tableMessage) // refused once, sent once more
        x.table = 0; x.tableMessage = null; x.refuseTables = 2; assertTrue(push(x.Conversation(0.0, -1, Random(1)), side).record.ok); assertNull(x.tableMessage); assertEquals(3L, side.held().second) // the log all the same
    }

    // TST-which_table_is_sent: An estimated table is not sent over one this phone did not give, unless logs were loaded (that only new lines count as a load is asserted by aLoadWithNothingNewLeavesNoMark in StoreTest.kt). Verifies RUL-app_table_leaves_others, RUL-app_health_table_in_use.
    @Test fun whichTable() {
        val m = table(false); val c = TableChoice.crcOf(m.message); val e = table(true)
        assertNull(TableChoice.toSend(null, 0, emptySet(), false)); assertNull(TableChoice.toSend(null, 77, emptySet(), true))
        assertArrayEquals(m.message, TableChoice.toSend(m, 77, emptySet(), false)); assertNull(TableChoice.toSend(m, c, emptySet(), false))
        // steps estimated: a new X1's and this phone's own are replaced, another phone's only once logs were loaded
        assertNotNull(TableChoice.toSend(e, 0, emptySet(), false)); assertNotNull(TableChoice.toSend(e, 77, setOf(77, 78), false)); assertNull(TableChoice.toSend(e, 77, setOf(78), false)); assertNotNull(TableChoice.toSend(e, 77, emptySet(), true))
        fun line(t: BatteryTable?, x1: Int, given: Set<Int> = emptySet()) = TableWords.lines(t, x1, given, false).first { it.startsWith("Table") }
        assertTrue("a new X1's" in line(null, 0)); assertTrue("another phone" in line(null, 5)); assertTrue("another phone" in line(e, 77)); assertTrue("reaches" in line(m, 77)); assertEquals("Table: from the battery log", line(m, c))
    }

    @Test fun dates() {
        val s = segment(listOf(boot(1), on(10, 4000), anchor(100, 1_798_000_100), on(200, 3990), boot(2), on(5, 3980), boot(3, 1_799_000_000), on(6, 3970)))
        assertArrayEquals(longArrayOf(1_798_000_000, 1_798_000_000, 1_798_000_000, 1_798_000_000, 0, 0, 1_799_000_000, 1_799_000_000), Dating.zeros(s))
        val csv = csv(s).split("\r\n").map { it.removePrefix("AA:BB:CC:DD:EE:01,").substringBeforeLast(",") }
        assertEquals("0001,1,reading,1,10,2026-12-23T04:26:50Z,4000,20.0,1,0,0,0,0", csv[2])
        assertEquals("0001,5,reading,2,5,,3980,20.0,1,0,0,0,0", csv[6])
        // the receiver's own clock first, 40 s off, then a fix's: the last anchor dates the whole boot, over its own time too
        val two = segment(listOf(boot(4, 1_790_000_000), on(1, 4000), anchor(2, 1_798_000_042), anchor(60, 1_798_000_060), on(90, 3990), boot(5)))
        assertArrayEquals(LongArray(5) { 1_798_000_000 } + 0L, Dating.zeros(two))
    }

    // A gap ends the boot: what it hides may be the next one's boot line. Neither side dates the other.
    // TST-a_gap_ends_the_boots_date: Lines on either side of a gap are not dated by the other side, only by an anchor among them; the same across an unreadable line is asserted by anUnreadableLineEndsTheBootsDate in the same file. Verifies RUL-app_log_boot_dating.
    @Test fun aGapEndsTheBootsDate() {
        fun zeros(at: Int, vararg l: BattLine) = Dating.zeros(segment(l.toList()).let { s -> Segment.of(1, LongArray(l.size) { if (it < at) it.toLong() else it + 500L }, s.raw) })
        assertArrayEquals(longArrayOf(1_798_000_000, 1_798_000_000, 0, 0), zeros(2, boot(1, 1_798_000_000), on(10, 4000), on(20, 3990), on(30, 3980)))
        assertArrayEquals(longArrayOf(0, 0, 1_799_000_000, 1_799_000_000, 1_799_000_000), zeros(2, boot(1), on(10, 4000), on(20, 3990), anchor(30, 1_799_000_030), on(40, 3980)))
        assertArrayEquals(longArrayOf(1_798_000_000, 1_798_000_000, 1_799_000_000), zeros(2, anchor(5, 1_798_000_005), on(10, 4000), anchor(20, 1_799_000_020)))
    }

    // Nor is a date carried across a line the X1 could not read, which may have been a boot line; that line has none.
    @Test fun anUnreadableLineEndsTheBootsDate() {
        val none = BattLine(BattLine.NONE, 0)
        fun zeros(vararg l: BattLine) = Dating.zeros(segment(l.toList()))
        assertArrayEquals(longArrayOf(1_798_000_000, 1_798_000_000, 0, 0, 0), zeros(boot(1, 1_798_000_000), on(10, 4000), none, on(20, 3990), on(30, 3980)))
        assertArrayEquals(longArrayOf(0, 0, 0, 1_799_000_000, 1_799_000_000), zeros(boot(1), on(10, 4000), none, on(20, 3990), anchor(30, 1_799_000_030)))
        assertArrayEquals(longArrayOf(1_798_000_000, 0, 0, 1_799_000_000, 1_799_000_000), zeros(anchor(5, 1_798_000_005), none, on(20, 3990), boot(2, 1_799_000_000), on(5, 3980)))
    }

    // ---- the file of logs, out and back (RUL-app_log_export_all, RUL-app_log_export_loaded_back, RUL-load_one_fault_refuses, RUL-load_each_line_once, CON-load_twice_changes_nothing) ----

    private fun read(text: String) = LogFile.read(text.reader().buffered())
    private fun same(a: List<Segment>, b: List<Segment>) { assertEquals(a.map { it.id }, b.map { it.id }); a.zip(b).forEach { (x, y) -> assertArrayEquals(x.positions, y.positions); assertArrayEquals(x.raw, y.raw) } }
    private val logA = segment(listOf(boot(1, 1_798_000_000)) + (1..40L).map { on(it * 60, 4000 - it.toInt()) }, 0x00A1)
    private val logB = segment(listOf(boot(1), on(5, 3900), anchor(9, 1_799_000_000), BattLine(BattLine.NONE, 0), cable(60, 4100, true)), 0x1E05, from = 700)

    // TST-out_and_back_is_the_same: The exported file read back gives the same addresses, logs, positions and lines. Verifies RUL-app_log_export_loaded_back, RUL-load_cycles_date_in_file, RUL-load_preview.
    @Test fun outAndBackIsTheSame() {
        val gap = Segment.of(0xB, longArrayOf(1, 2, 9), logA.raw.copyOf(24))
        for (text in listOf(csv(logA, gap, logB, since = 1_797_000_000_123), csv(logA, gap, logB, since = 1_797_000_000_123).replace("\r\n", "\n"))) {
            val x = read(text).single(); assertEquals("AA:BB:CC:DD:EE:01", x.address); assertEquals(1_797_000_000_123, x.cyclesSinceMillis)
            same(listOf(logA, gap, logB), x.segments)
        }
        val twice = StringBuilder().also { LogFile.write(sequenceOf(LogFile.OfX1("AA:BB:CC:DD:EE:01", 0, listOf(logA)), LogFile.OfX1("AA:BB:CC:DD:EE:02", 0, listOf(logB))), it) }.toString()
        assertEquals(listOf("AA:BB:CC:DD:EE:01" to 41, "AA:BB:CC:DD:EE:02" to 5), read(twice).map { it.address to it.lines })
        assertTrue(read(csv()).isEmpty()) // nothing in it, and whole
        assertEquals("X1 AA:BB:CC:DD:EE:01\n41 lines, 23 Dec 2026\n7 new here", LoadWords.of(read(csv(logA)).single(), 7))
    }

    // TST-one_fault_refuses_the_file: A fault in any row, the last one too, makes the reading throw, so no line is handed on before the whole file is checked. Verifies RUL-load_all_checked_first, RUL-load_one_fault_refuses.
    @Test fun oneFaultRefusesTheFile() {
        val text = csv(logA, logB, since = 5_000); val rnd = Random(3)
        fun refused(t: String) = try { read(t); false } catch (_: LogFile.Fault) { true }
        assertFalse(refused(text))
        val rows = text.trimEnd().split("\r\n")
        for (i in rows.indices) assertTrue("row $i gone", refused((rows.take(i) + rows.drop(i + 1)).joinToString("\r\n"))) // any one missing, the end too
        for (i in 1 until rows.size - 1) assertTrue("row $i twice", refused((rows.take(i + 1) + rows.drop(i)).joinToString("\r\n")))
        repeat(2000) { // one character of what is loaded changed: the address, the log, the position, the line, the sums
            val i = 2 + rnd.nextInt(rows.size - 2); val c = rows[i].split(",").toMutableList()
            val k = if (c[0] == "end of file") listOf(2, 14).random(rnd) else listOf(0, 1, 2, 14).random(rnd); if (c[k].isEmpty()) return@repeat
            val at = rnd.nextInt(c[k].length); val to = "0123456789ABCDEFabcdef".random(rnd); if (c[k][at].equals(to, true)) return@repeat
            c[k] = c[k].replaceRange(at, at + 1, to.toString())
            assertTrue("${rows[i]} -> ${c[k]}", refused((rows.take(i) + c.joinToString(",") + rows.drop(i + 1)).joinToString("\r\n")))
        }
        assertTrue(refused("")); assertTrue(refused("hello")); assertTrue(refused(text + rows[3])); assertTrue(refused(text.replace(",", ";")))
    }

    // TST-loading_joins_and_twice_is_once: Overlapping parts of the same logs join with exactly the new lines added. Verifies RUL-load_each_line_once, RUL-load_deletes_none, RUL-load_logs_in_order_of_time, CON-load_twice_changes_nothing.
    @Test fun loadingJoinsAndTwiceIsOnce() {
        val rnd = Random(5)
        repeat(50) { // any two parts of the same logs, held and loaded in either order: the same whole
            fun some(s: Segment): Segment { val keep = s.positions.indices.filter { rnd.nextDouble() < 0.6 }.ifEmpty { listOf(0) }; return Segment.of(s.id, keep.map { s.positions[it] }.toLongArray(), keep.map { s.part(it, it + 1).raw }.reduce { a, b -> a + b }) }
            val dated = segment(logB.lines.map { if (it.kind == BattLine.BOOT) it.copy(utc = 1_799_000_000) else it }, logB.id, 700)
            val one = listOf(some(logA), some(dated)); val two = listOf(some(logA), some(dated))
            val p = BattStore(tmp.newFolder()); val q = BattStore(tmp.newFolder())
            p.load(one); q.load(two)
            val n = p.load(two, keep = false); val before = p.segments().sumOf { it.lines.size }
            assertEquals(n, p.load(two)); assertEquals(before + n, p.segments().sumOf { it.lines.size }); q.load(one)
            val all = p.segments(); assertEquals(0, p.load(one)); assertEquals(0, p.load(two)); same(all, p.segments())
            assertEquals(all.map { it.positions.toList() }.toSet(), q.segments().map { it.positions.toList() }.toSet())
        }
        // an older log loaded beside a newer goes before it, and the newer stays the one that goes on
        val st = BattStore(tmp.newFolder()); st.open(0x1E05, 700); st.append(700, logB.raw); st.load(listOf(logA)); assertEquals(listOf(0xA1, 0x1E05), st.segments().map { it.id }); assertEquals(0x1E05 to 705L, st.held())
    }

    @Test fun aLoadCutShortLosesNothing() {
        val root = tmp.newFolder(); val dir = java.io.File(root, "batterylog"); BattStore(dir).load(listOf(logA))
        dir.renameTo(java.io.File(root, "batterylog.old")); same(listOf(logA), BattStore(dir).segments()) // cut between the two renames
        dir.copyRecursively(java.io.File(root, "batterylog.old")); same(listOf(logA), BattStore(dir).segments()); assertFalse(java.io.File(root, "batterylog.old").exists()) // cut before the old one was gone
    }
}

class LearningTest {
    // A made-up cell: the voltage after so many hours of logging of `total`, a straight fall but for a knee at the end.
    private fun volt(h: Double, total: Double): Int { val f = 1 - h / total; return (if (f > 0.1) 3600 + (f - 0.1) / 0.9 * 700 else 3300 + f / 0.1 * 300).toInt() }

    // The X1 logging from `from` to `to` hours of the curve: a line at each 10 mV, the first 30 min 30 mV high.
    private fun run(start: Long, from: Double, to: Double, total: Double, temp: Int? = 200, noise: () -> Int = { 0 }): List<BattLine> {
        val out = mutableListOf<BattLine>(); var last = 99999
        for (s in 0..((to - from) * 3600).toLong() step 10) { val v = volt(from + s / 3600.0, total) + (if (s < 1800) 30 else 0) + (if (s % 60 == 0L) noise() else 0); if (last - v >= 10 || s == 0L) { out += on(start + s, v, temp); last = v } }
        return out
    }
    private val t0 = 1_798_000_000L
    private val day = 86_400L
    private fun full(total: Double, bootNo: Long = 1, utc: Long = t0, temp: Int? = 200) = listOf(boot(bootNo, utc), cable(0, 4343, false)) + run(10, 0.0, total, total, temp).let { it + off(it.last().a + 10, 3295) }
    // A day's use, from 80 to 40 % of the curve's hours.
    private fun daily(total: Double, utc: Long, bootNo: Long = 2, temp: Int? = 200, noise: () -> Int = { 0 }) = listOf(boot(bootNo, utc), cable(0, 4100, true)) + run(10, total * 0.2, total * 0.6, total, temp, noise)
    private fun table(vararg l: List<BattLine>) = Learning.facts(listOf(segment(l.toList().flatten()))).table

    // TST-full_run_gives_its_own_table: A made-up run of 60 h gives back the hours of logging at every voltage, 60 in all. Verifies RUL-app_table_crossing, RUL-app_table_settling_time, RUL-app_table_above_top, RUL-app_table_total_hours, RUL-app_table_percent, RUL-app_table_drain, RUL-app_health_percent, RUL-app_health_draw, RUL-app_health_last_full_run.
    @Test fun aFullRunGivesItsOwnTable() {
        val t = table(full(60.0))!!
        assertFalse(t.estimated); assertTrue(t.gaps().isEmpty()); assertEquals(60.0, t.curve.total, 0.1)
        for (h in listOf(1.0, 10.0, 30.0, 50.0, 57.0, 59.0)) assertEquals("$h h", 100 * (1 - h / 60), t.curve.percent(volt(h, 60.0)), 0.6)
        val p = t.curve.percents(); assertEquals(0, p[0]); assertEquals(100, p.last()); assertTrue(p[p.size - 2] in 98..99); assertTrue(p.toList().zipWithNext().all { (a, b) -> b >= a }); assertTrue(p.size <= 128)
        assertEquals(167, t.curve.drainHundredths); assertEquals(111, Learning.health(t.curve))
        assertTrue(t.fresh); assertEquals(3, t.message[1].toInt()); assertEquals(t0 + 60 * 3600, t.fullRunUtc.toDouble().toLong(), 700)
        val w = TableWords.lines(t, 0, emptySet(), false); assertEquals("Health: about 111 % of a new cell's 1100 mAh", w[0]); assertEquals("Last full run: 25 Dec 2026", w[2]); assertEquals(3, w.size)
        val after = table(full(60.0), daily(60.0, t0 + 5 * day))!!; assertFalse(after.fresh); assertEquals(2, after.message[1].toInt()); assertEquals(t.fullRunUtc, after.fullRunUtc) // a day after it: no hurry any more
    }
    private fun assertEquals(a: Long, b: Long, within: Long) = assertTrue("$a $b", kotlin.math.abs(a - b) <= within)

    // TST-switched_off_time_not_counted: One discharge in three evenings leaves no step unmeasured, those the switch-offs fell in too. Verifies RUL-app_table_off_within_crossing.
    @Test fun switchedOffTimeIsNotCounted() { // the same discharge in three evenings, the X1 off for days between
        val a = run(10, 0.0, 20.0, 60.0); val b = run(5, 20.0, 45.0, 60.0); val c = run(5, 45.0, 60.0, 60.0)
        val t = table(listOf(boot(1), cable(0, 4343, false)) + a + off(10 + 20 * 3600, volt(20.0, 60.0)) + boot(2) + off(1, a.last().mv + 40) + b + off(5 + 25 * 3600, volt(45.0, 60.0)) + boot(3) + c + off(c.last().a + 10, 3295))!!
        assertEquals(60.0, t.curve.total, 0.3); assertFalse(t.estimated); assertEquals(50.0, t.curve.percent(volt(30.0, 60.0)), 1.0)
    }

    // TST-steps_never_crossed_are_new_ones: After a day's use alone the steps never crossed, below and above those measured, are a new X1's times the factor the measured ones give. Verifies RUL-app_table_never_crossed, RUL-app_table_step_estimated, RUL-app_table_least_measured.
    @Test fun stepsNeverCrossedAreANewOnes() { // daily use alone, between 80 and 40 % of a cell of 48 h
        val t = table(daily(48.0, t0))!!
        assertTrue(t.estimated); assertFalse(t.topMeasured); assertFalse(t.fullRun); assertEquals(0L, t.fullRunUtc); assertFalse(t.fresh); assertEquals(0, t.message[1].toInt())
        assertEquals(Curve.fresh.steps.size, t.curve.steps.size); assertTrue(t.gaps()[0].startsWith("3.30–")); assertTrue(t.gaps().last().startsWith("above"))
        // a cell of 60 h, whose measured steps are well over a new X1's: the others are longer by the same factor
        val w = table(daily(60.0, t0))!!; val new = Curve.fresh.steps
        val (seen, never) = new.indices.partition { w.measured[it] }
        val factor = seen.sumOf { w.curve.steps[it] } / seen.sumOf { new[it] }; assertTrue("$factor", factor > 1.1)
        assertTrue(never.first() < seen.first() && never.last() > seen.last())
        for (i in never) assertEquals("step $i of ${seen.first()}..${seen.last()} measured", factor * new[i], w.curve.steps[i], 1e-9)
        assertTrue(TableWords.lines(t, 0, emptySet(), false).any { it.startsWith("Estimated: 3.30–") })
        // too little measured to tell anything; and nothing at all
        assertNull(table(listOf(boot(1), cable(0, 4100, true)) + run(10, 20.0, 22.0, 60.0))); assertNull(table()); assertNull(table(listOf(boot(1), on(5, 4000), on(4000, 3995))))
    }

    // TST-last_ten_are_averaged: Eleven crossings give the mean of the newest ten and two give the mean of the two. Verifies RUL-app_table_step_average.
    @Test fun theLastTenAreAveraged() {
        fun mid(t: BatteryTable) = t.curve.left(70) - t.curve.left(54) // 4.00 to 3.84 V, all of it crossed by a day's use
        val ref = mid(table(full(60.0))!!)
        val totals = listOf(66.0, 54.0, 63.0, 57.0, 60.0, 58.0, 62.0, 64.0, 56.0, 50.0) // a mean of 59
        val days = totals.mapIndexed { i, x -> daily(x, t0 + (5 + i) * day) }.flatten()
        assertEquals(59.0 / 60, mid(table(full(90.0), days)!!) / ref, 0.004) // the full run, of 90 h, is the eleventh: out; with it the mean would be 61.8
        assertEquals((60 + 66.0) / 2 / 60, mid(table(full(60.0), daily(66.0, t0 + 5 * day))!!) / ref, 0.012) // two there are, two averaged
        // more days push the old ones out, whatever the pushes that brought them
        assertEquals(50.0 / 60, mid(table(full(60.0), days, (0 until 10).flatMap { daily(50.0, t0 + (20 + it) * day) })!!) / ref, 0.004)
    }

    // TST-ends_age_with_the_middle: A full run's own steps stand as measured within 90 days of the newest crossing and are no longer taken as they are after 90. Verifies RUL-app_table_90_days.
    @Test fun theEndsAgeWithTheMiddle() { // a full run, then some ninety days' use of a cell that lost a tenth
        val first = table(full(60.0))!!; val run = first.curve
        fun use(from: Int, to: Int, x: Double) = (from until to).flatMap { daily(x, t0 + it * day) }
        fun age(t: BatteryTable) = (t.lastUtc - first.lastUtc) / day.toDouble() // the full run's, in days before the newest crossing
        val before = table(full(60.0), use(5, 91, 54.0))!!; assertEquals(88.5, age(before), 1.0); assertEquals(run.left(20), before.curve.left(20), 1e-6) // within 90 days: as measured
        val t = table(full(60.0), use(5, 94, 54.0))!!; assertEquals(91.5, age(t), 1.0); assertFalse(t.estimated)
        assertEquals(0.9 * run.left(20), t.curve.left(20), 0.02 * run.left(20)); assertEquals(54.0, t.curve.total, 0.6)
        // a full run then measures them again; the old one counts no more in the ends
        val u = table(full(60.0), use(5, 110, 54.0), full(48.0, utc = t0 + 112 * day))!!; assertEquals(48.0 / 60 * run.left(20), u.curve.left(20), 0.05); assertTrue(u.fresh)
    }

    // TST-table_from_short_sessions: From full in sessions too short to settle, the first settled voltage is not the table's top. Verifies RUL-app_table_top.
    // From full in sessions too short to settle: the first settled voltage is hours down, and not the table's top (RUL-app_table_top).
    // TST-late_first_settled_not_the_top: A run from full that settled only hours down gives no measured top, a new X1's steps and an estimated table. Verifies RUL-app_table_no_top.
    @Test fun aLateFirstSettledVoltageIsNotTheTop() {
        val short = listOf(boot(1, t0), cable(0, 4343, false)) + (0 until 20).flatMap { k -> run(10L + k * 2000, k / 3.0, (k + 1) / 3.0, 60.0) + off(10L + k * 2000 + 1205, volt((k + 1) / 3.0, 60.0)) }
        val late = short + run(50_000, 20 / 3.0, 40.0, 60.0)
        val t = table(late)!!; assertFalse(t.topMeasured); assertEquals(Curve.fresh.steps.size, t.curve.steps.size); assertTrue(t.estimated)
        // an older one that settled near full gives it, and the late one's steps still count
        val first = table(full(60.0))!!
        val u = table(full(60.0), late.map { if (it.kind == BattLine.BOOT) boot(2, t0 + 5 * day) else it })!!
        assertTrue(u.topMeasured); assertEquals(first.curve.top, u.curve.top); assertFalse(u.estimated); assertFalse(u.fresh); assertTrue(u.fullRun)
    }

    // The X1 switches itself off below 3.30 V 20 min after its last switch-on: a full run all the same.
    // TST-short_last_session_ends_full_run: A run in three dated sessions with days off between still gives 60 h in all (TST-switched_off_time_not_counted has the same with undated sessions). Verifies RUL-app_table_off_not_counted, RUL-app_table_settling, RUL-app_table_last_session_used, RUL-app_full_run_end.
    @Test fun aShortLastSessionEndsAFullRun() {
        val end = 60.0 - 1 / 3.0
        fun three(last: Int) = listOf(boot(1, t0), cable(0, 4343, false)) + run(10, 0.0, 30.0, 60.0) + off(10 + 30 * 3600, volt(30.0, 60.0)) + boot(2, t0 + 3 * day) + run(5, 30.0, end, 60.0) + off(5 + ((end - 30) * 3600).toLong(), volt(end, 60.0)) +
            boot(3, t0 + 5 * day) + run(5, end, 60.0, 60.0) + off(1210, last)
        val t = table(three(3295))!!
        assertTrue(t.fullRun); assertTrue(t.fresh); assertFalse(t.estimated); assertTrue(t.gaps().isEmpty()); assertEquals(60.0, t.curve.total, 0.4); assertEquals(t0 + 5 * day + 1210, t.fullRunUtc)
        val u = table(three(3301))!!; assertFalse(u.fullRun); assertTrue(u.estimated) // switched off by the button above it: not settled, not used
        // unplugged while logging: the voltage falls from the charger's, whatever it reaches
        val v = table(full(60.0), listOf(boot(4, t0 + 9 * day), BattLine(BattLine.READING, 5, 0, 3500, plugged = true, charging = true, logger = true), on(10, 3400), on(600, 3310), off(610, 3295)))!!
        assertEquals(table(full(60.0))!!.curve.total, v.curve.total, 1e-9)
    }

    // A line the X1 could not read may have been a start: the seconds after it are another boot's.
    // TST-unreadable_line_not_crossed: A line that could not be read cuts a run into two discharges with no full run and steps left estimated (a gap in the positions does the same in aGapIsNotCrossed in the same file). Verifies RUL-app_table_gap_ends_discharge.
    @Test fun anUnreadableLineIsNotCrossed() {
        val l = listOf(boot(1, t0), cable(0, 4343, false)) + run(10, 0.0, 30.0, 60.0) + BattLine(BattLine.NONE, 0) + run(5, 30.0, 60.0, 60.0) + off(5 + 30 * 3600 + 10, 3295)
        val ds = Learning.discharges(listOf(segment(l))); assertEquals(listOf(true, false), ds.map { it.full }); assertEquals(30.0, ds[0].hours, 0.8); assertEquals(30.0, ds[1].hours, 0.1)
        val t = table(l)!!; assertFalse(t.fullRun); assertTrue(t.estimated)
    }

    // No date anywhere: a full run is one all the same, sent at once, and nothing says 1970.
    // TST-full_run_with_no_date: A run with no date anywhere is a full run and the card says "Last full run: date not known". Verifies RUL-app_full_run_undated.
    @Test fun aFullRunWithNoDate() {
        val t = table(full(60.0, utc = 0))!!
        assertTrue(t.fullRun); assertEquals(0L, t.fullRunUtc); assertEquals(0L, t.lastUtc); assertTrue(t.fresh); assertEquals(3, t.message[1].toInt())
        val w = TableWords.lines(t, 0, emptySet(), false); assertEquals("Last full run: date not known", w[2]); assertFalse(w.any { "1970" in it })
        val f = Learning.facts(listOf(segment(full(60.0, utc = 0)))); assertTrue(f.days.isEmpty()); assertTrue(BatteryFacts.of(f.text()).table!!.fullRun)
        // a dated run, then an undated day's use: no longer the newest; an undated run after a dated day is, and takes no other's date
        assertFalse(table(full(60.0), daily(60.0, 0))!!.fresh)
        val u = table(daily(60.0, t0), full(60.0, 3, 0))!!; assertTrue(u.fresh); assertEquals(0L, u.fullRunUtc)
        assertEquals("No full run yet", TableWords.lines(table(daily(48.0, t0)), 0, emptySet(), false)[2])
    }

    // TST-brought_to_20_degrees: A run of 54 h logged at 0 °C and one of 57 h at 10 °C give the table of 60 h and one at 25 °C or with no temperature is left as it is. Verifies RUL-app_table_cold, CON-cold_not_counted_twice.
    @Test fun broughtTo20Degrees() {
        // at 0 °C the cell gives 0.9 of its hours and at 10 °C 0.95 (RUL-cold_factor_table, CON-cold_not_counted_twice's factor): the table is that of 20 °C
        assertEquals("10 °C", 60.0, table(full(57.0, temp = 100))!!.curve.total, 0.1)
        assertEquals(60.0, table(full(54.0, temp = 0))!!.curve.total, 0.1); assertEquals(60.0, table(full(60.0, temp = 250))!!.curve.total, 0.1); assertEquals(60.0, table(full(60.0, temp = null))!!.curve.total, 0.1)
    }

    @Test fun aGapIsNotCrossed() {
        val s = segment(full(60.0)); val pos = s.positions.copyOf().also { for (i in 40 until it.size) it[i] += 500L }
        val t = Learning.facts(listOf(Segment.of(1, pos, s.raw))).table!!; assertTrue(t.estimated); assertFalse(t.fullRun)
    }

    // The same lines give the same, however they came: at once, in many pushes, or loaded.
    // TST-only_the_log_decides: The facts are the same text whether the lines came at once, in many pushes or by a load. Verifies RUL-load_facts_from_log_alone.
    @Test fun onlyTheLogDecides() {
        val rnd = Random(11); val noise = { rnd.nextInt(-4, 5) }
        val l = full(60.0) + (0 until 30).flatMap { daily(59.0 - it * 0.1, t0 + (4 + it) * day, 2L + it, 150, noise) }
        val whole = Learning.facts(listOf(segment(l))); val tmp = TemporaryFolder().apply { create() }
        val st = BattStore(tmp.newFolder()); st.open(1, 0); var at = 0
        while (at < l.size) { val n = minOf(1 + rnd.nextInt(200), l.size - at); st.append(at.toLong(), l.subList(at, at + n).map { it.bytes() }.reduce { a, b -> a + b }); at += n; Learning.facts(st.segments()) }
        assertEquals(whole.text(), Learning.facts(st.segments()).text())
        val other = BattStore(tmp.newFolder()); val text = csv(*st.segments().toTypedArray())
        repeat(2) { other.load(LogFile.read(text.reader().buffered()).single().segments); assertEquals(whole.text(), Learning.facts(other.segments()).text()) }
        assertEquals(whole.text(), BatteryFacts.of(whole.text()).text()); assertEquals(BatteryFacts.NONE.text(), BatteryFacts.of("x").text()); assertTrue(whole.days.size >= 4)
        assertEquals(57.6, whole.table!!.curve.total, 1.2); tmp.delete()
    }

    @Test fun lostWhileOff() {
        // switched off at 3.80 V, a tap on the way, on again 20 days later at 3.79
        fun lines(tap: List<BattLine>, onMv: Int = 3790) = listOf(boot(1, t0), on(10, 3790), off(3600, 3785), off(3610, 3800), off(3660, 3800)) + tap + boot(3, t0 + 20 * day) + off(1, onMv) + on(1, onMv) + on(60, 3780)
        fun off(l: List<BattLine>) = Learning.off(listOf(segment(l)), Curve.fresh)
        val o = off(lines(listOf(boot(2), off(1, 3796)))); assertEquals(1, o.times); assertEquals(20.0, o.days, 0.05); assertEquals(Curve.fresh.percent(3800) - Curve.fresh.percent(3790), o.lost, 1e-9)
        assertEquals(1, off(lines(emptyList())).times)
        assertEquals(0, off(lines(listOf(boot(2), cable(1, 4000, true), off(900, 3950)))).times) // the cable meanwhile
        assertEquals(0, off(listOf(boot(1, t0), on(10, 3790), boot(2, t0 + day), off(1, 3780), on(1, 3780))).times) // a restart while logging is no switch-off
        assertEquals(0, off(listOf(boot(1), on(10, 3790), off(60, 3790), boot(2, t0), off(1, 3780), on(1, 3780))).times) // not dated
        assertEquals(0, off(listOf(boot(1, t0), cable(5, 4100, true), off(60, 3990), boot(2, t0 + day), off(1, 3980), on(1, 3980))).times) // unplugged while off: not a switch-off's rest
    }

    // A line the X1 could not read between a switch-off and the next switch-on may have been a start or a plug: the two are not paired.
    @Test fun lostWhileOffNotAcrossAnUnreadableLine() {
        val none = BattLine(BattLine.NONE, 0)
        fun times(vararg l: BattLine) = Learning.off(listOf(segment(l.toList())), Curve.fresh).times
        val before = arrayOf(boot(1, t0), on(10, 3790), off(3660, 3800)); val after = arrayOf(boot(2, t0 + 20 * day), off(1, 3790), on(1, 3790))
        assertEquals(1, times(*before, *after)); assertEquals(0, times(*before, none, *after))
        assertEquals(0, times(*before, boot(2, t0 + 20 * day), off(1, 3790), none, on(5, 3790)))
        assertEquals(1, times(none, *before, *after)); assertEquals(1, times(*before, *after, none)) // outside the two it changes nothing
        assertEquals(1, times(*before, none, *after, off(3600, 3780), boot(3, t0 + 30 * day), off(1, 3770), on(1, 3770))) // the next pair stands
    }

    // Two years of use, a line each 10 mV: worked out in a moment, since it is done after every push.
    @Test fun twoYearsAreQuick() {
        val l = full(60.0) + (1..730).flatMap { daily(60.0 - it * 0.01, t0 + (3 + it) * day, 2L + it) }; val s = listOf(segment(l))
        val a = System.nanoTime(); val f = Learning.facts(s); val ms = (System.nanoTime() - a) / 1_000_000
        println("  two years, ${l.size} lines: $ms ms"); assertTrue("$ms ms", ms < 5000); assertTrue(f.days.size > 5); assertFalse(f.table!!.estimated)
    }

    @Test fun aNewOnesAndTheMessage() {
        assertEquals(100, Curve.fresh.percents().last()); assertEquals(103, Curve.fresh.percents().size); assertEquals(186, Curve.fresh.drainHundredths)
        assertEquals(50.79, Curve.fresh.percent(3850), 0.01); assertEquals(53.718, Curve.fresh.total, 1e-6); assertEquals(100, Learning.health(Curve.fresh))
        val m = Curve.fresh.message(fresh = false, measured = true)
        assertEquals(112, m.size); assertEquals(2, m[1].toInt()); assertTrue(Crc.isSealed(m))
        println("  a table for the firmware: " + m.joinToString("") { "%02X".format(it) })
    }

    // A real run, when one is named (X1LOG=<file.x1log>, tools/x1-run-to-log.py): the app's table for it, to be compared with
    // tools/x1-table.py's. Skipped otherwise.
    @Test fun aRealRun() {
        val f = System.getenv("X1LOG"); org.junit.Assume.assumeTrue(f != null)
        val lines = java.io.File(f!!).readLines().drop(1).filter { it.isNotEmpty() }.map { BattLine.of(hex(it))!! }
        val t = table(lines)!!
        println(TableWords.lines(t, 0, emptySet(), false).joinToString("\n")); println("%.2f h from full".format(java.util.Locale.ROOT, t.curve.total))
        println("hours from full at: " + (t.measured.size downTo 0).filter { Curve.mvOf(it) % 50 == 0 && it >= t.measured.indexOfFirst { m -> m } }.joinToString(", ") { "%.2f V %.2f".format(java.util.Locale.ROOT, Curve.mvOf(it) / 1000.0, t.curve.total - t.curve.left(it)) })
        println("percents: " + t.curve.percents().joinToString(" "))
        val x = Learning.facts(listOf(segment(lines))); val c = x.charging!!
        println(CurveWords.line(x, 0)); println("charges: " + ChargingLearning.charges(listOf(segment(lines))).size + ", stretches passed: " + c.passed.count { it } + "; seconds at 20, 50, 80, 100 %: " + listOf(10, 25, 40, 50).map { c.seconds()[it] })
    }
}
