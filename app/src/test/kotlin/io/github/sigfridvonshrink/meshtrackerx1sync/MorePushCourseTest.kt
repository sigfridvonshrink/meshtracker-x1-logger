// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

// The course of a push, message by message, over a link that keeps what is written and in what order.
class MorePushCourseTest {
    @get:Rule val tmp = TemporaryFolder()

    private fun bytes(vararg b: Int) = ByteArray(b.size) { b[it].toByte() }

    // An X1 that wants the files of the bits in `want` and gives each its result once it is whole, by the size in the header.
    // `early`: what it says before its `81`; `atEnd`: what it says to the phone's end. With nothing left to say it hangs up.
    private class Scripted(
        val want: Int, val flags: Int = 0, val cause: Int = 0, val firmware: List<Int> = listOf(2, 0, 0),
        val early: List<ByteArray> = emptyList(), val atEnd: List<ByteArray> = listOf(byteArrayOf(0x83.toByte())),
    ) : Link {
        override val mtu = 247
        val written = mutableListOf<ByteArray>()
        val order = mutableListOf<String>() // "piece 0" a `02` of kind 0 written, "result 0" its `82` heard
        private val air = ArrayDeque<ByteArray>()
        private val left = mutableMapOf<Int, Int>()
        override suspend fun write(b: ByteArray, answered: Boolean) {
            written += b.copyOf()
            when (b[0].toInt()) {
                1 -> {
                    for (i in 0 until b[13]) { val at = 14 + 13 * i; left[b[at].toInt()] = (0..3).sumOf { (b[at + 5 + it].toInt() and 0xff) shl (8 * it) } }
                    air += early
                    air += ByteArray(39).also { m -> m[0] = 0x81.toByte(); m[1] = want.toByte(); m[2] = flags.toByte(); m[9] = cause.toByte(); for (i in 0..2) m[36 + i] = firmware[i].toByte() }
                }
                2 -> {
                    val k = b[1].toInt(); order += "piece $k"
                    left[k] = left.getValue(k) - (b.size - 6)
                    if (left[k] == 0) air += byteArrayOf(0x82.toByte(), b[1], 0)
                }
                3 -> air += atEnd
            }
        }
        override suspend fun next(ms: Long): ByteArray {
            val m = air.removeFirstOrNull() ?: throw PushFailure(Why.LOST, "the X1 hung up")
            if (m[0] == 0x82.toByte()) order += "result ${m[1]}"
            return m
        }
        fun pieces(k: Int) = written.filter { it[0].toInt() == 2 && it[1].toInt() == k }
    }

    private object Side : BatterySide {
        override fun held() = 0 to 0L
        override fun open(log: X1Log) {}
        override fun store(position: Long, raw: ByteArray) = true
        override fun table(told: Int): ByteArray? = null
        override fun tableTold(crc: Int) {}
        override fun curve(told: Int): ByteArray? = null
        override fun curveTold(crc: Int) {}
    }

    // Files of several pieces each, no two bytes in a row alike.
    private fun file(k: Kind, records: Int) = EpoFile(k, ByteArray(records * 72) { (it * 7 + it / 251 + k.id).toByte() })
    private val gr = file(Kind.GR, 20)
    private val gal = file(Kind.GAL, 15)
    private val bds = file(Kind.BDS, 10)

    private fun push(x: Link, files: List<EpoFile> = emptyList(), place: Place10? = null, morning: MorningBlock = MorningBlock.OFF, started: Long = 0, clock: () -> Long = { 0 }) =
        runBlocking { Push.run(x, files, place, morning, 0, started, Side, clock, {}, { _, _ -> }) }

    // TST-course_time_and_place_alone: With no files to offer the header goes out with the time and the place alone, or the time alone with no place known, and the push is ok. Verifies RUL-time_and_position_alone.
    @Test fun theTimeAndThePlaceAlone() {
        val x = Scripted(0); val r = push(x, place = Place10(-123, 456), clock = { 1_766_102_400_500 }).record
        assertEquals(listOf(1, 3), x.written.map { it[0].toInt() })
        assertArrayEquals(bytes(0x80, 0x95, 0x44, 0x69, 0xF4, 0x01, 1, 0x85, 0xFF, 0xC8, 0x01, 0), x.written[0].copyOfRange(2, 14))
        assertTrue(r.ok); assertTrue(r.timeSent); assertTrue(r.placeSent); assertEquals(emptyList<String>(), r.files)
        val y = Scripted(0); val s = push(y, clock = { 1_766_102_400_500 }).record
        assertArrayEquals(bytes(0x80, 0x95, 0x44, 0x69, 0xF4, 0x01, 0, 0, 0, 0, 0, 0), y.written[0].copyOfRange(2, 14))
        assertTrue(s.ok); assertTrue(s.timeSent); assertFalse(s.placeSent)
    }

    // TST-course_only_files_wanted: Of two files offered the one the X1 wants is sent whole, its pieces in order, and nothing of the other. Verifies RUL-phone_sends_files_wanted.
    @Test fun onlyTheFilesWanted() {
        for ((want, sent, not) in listOf(Triple(1, gr, gal), Triple(2, gal, gr))) {
            val x = Scripted(want); val r = push(x, listOf(gr, gal)).record
            val p = x.pieces(sent.kind.id); assertTrue(p.size > 1)
            var at = 0
            for (m in p) { assertEquals(at, (0..3).sumOf { (m[2 + it].toInt() and 0xff) shl (8 * it) }); at += m.size - 6 }
            assertArrayEquals(sent.data, p.map { it.copyOfRange(6, it.size) }.reduce { a, b -> a + b })
            assertTrue(x.pieces(not.kind.id).isEmpty())
            assertTrue(r.ok); assertEquals(listOf(sent.kind.label), r.files); assertEquals(sent.data.size, r.bytes)
        }
    }

    // TST-course_not_wanted_is_held: A file the X1 did not want is held by it after the push all the same, with nothing sent. Verifies RUL-app_x1_holds_from_last_push.
    @Test fun aFileNotWantedIsHeld() {
        val x = Scripted(0); val o = push(x, listOf(gr))
        assertTrue(o.record.ok); assertEquals(emptyList<String>(), o.record.files); assertTrue(x.pieces(0).isEmpty())
        assertEquals(listOf(HeldFile(Kind.GR, gr.firstHour, gr.lastHour, gr.crc)), o.held)
        assertEquals(listOf(gr.crc, gal.crc), push(Scripted(2), listOf(gr, gal)).held!!.map { it.crc }) // one taken, one not wanted
    }

    // TST-course_morning_start_sent: The morning start given to a push is in its first message, after the files. Verifies CON-app_morning_sent_next_push.
    @Test fun theMorningStartIsSent() {
        val x = Scripted(0); push(x, morning = MorningBlock(true, 450, 60, 9488))
        assertEquals(1, x.written[0][0].toInt()); assertArrayEquals(bytes(1, 0xC2, 0x01, 0x3C, 0, 0x10, 0x25), x.written[0].copyOfRange(14, 21))
        val y = Scripted(0); push(y, listOf(gr), morning = MorningBlock(true, 450, 60, 9488))
        assertArrayEquals(bytes(1, 0xC2, 0x01, 0x3C, 0, 0x10, 0x25), y.written[0].copyOfRange(27, 34))
    }

    // TST-course_cut_before_the_log: A push cut after its files' results but before the log's first message fails whole, one cut after that message fails for the log alone. Verifies RUL-app_log_fails_alone.
    @Test fun cutBeforeTheLogsFirstMessage() {
        val x = Scripted(1, atEnd = emptyList())
        assertEquals(Why.LOST, assertThrows(PushFailure::class.java) { push(x, listOf(gr)) }.why)
        assertEquals("result 0", x.order.last()); assertEquals(3, x.written.last()[0].toInt()) // the file was in, and the end written
        val line = BattLine(BattLine.READING, 60, mv = 4000, temp = 200, logger = true).bytes()
        val first = ByteArray(18).also { it[0] = 0x85.toByte(); it[7] = 1; line.copyInto(it, 8); Crc.sealed(it) }
        val o = push(Scripted(1, atEnd = listOf(first)), listOf(gr))
        assertFalse(o.record.ok); assertEquals(listOf("GPS + GLONASS"), o.record.files); assertEquals(gr.crc, o.held!!.single().crc)
        assertTrue(o.record.detail, o.record.detail.endsWith("battery log cut short, 1 lines kept"))
    }

    // TST-course_time_as_it_is_sent: The header has the clock's seconds and milliseconds at its sending, not the moment the push started. Verifies RUL-msg_01_utc.
    @Test fun theTimeAsItIsSent() {
        val x = Scripted(0); push(x, started = 1_000, clock = { 1_766_102_400_500 })
        assertArrayEquals(bytes(0x80, 0x95, 0x44, 0x69, 0xF4, 0x01), x.written[0].copyOfRange(2, 8))
    }

    // TST-course_opened_by_the_morning_start: Bit 0 of the flags after the files wanted, and no other bit, says the morning start opened the window. Verifies RUL-msg_81_window_flags.
    @Test fun openedByTheMorningStart() {
        assertTrue(push(Scripted(0, flags = 1, cause = X1Charge.CAUSE_PLUG)).byMorning)
        assertFalse(push(Scripted(0, flags = 0, cause = X1Charge.CAUSE_PLUG)).byMorning)
        assertFalse(push(Scripted(0, flags = 0xFE, cause = X1Charge.CAUSE_PLUG)).byMorning)
    }

    // TST-course_any_firmware: Whatever firmware version the X1 tells, older, newer or none, the push goes the same way and leaves the same record. Verifies RUL-msg_firmware_not_compared.
    @Test fun anyFirmwareVersion() {
        val all = listOf(listOf(0, 0, 0), listOf(1, 0, 0), listOf(2, 0, 0), listOf(255, 255, 255)).map { v ->
            val x = Scripted(1, firmware = v); val o = push(x, listOf(gr, gal))
            assertTrue(o.record.ok)
            Triple(o.record, o.held, x.written.map { it.toList() })
        }
        assertEquals(1, all.toSet().size)
    }

    // TST-course_results_by_number: A result of 2 told before the answer fails the push as too big and leaves the set held before, and the four results have their own words. Verifies RUL-msg_82_file_result.
    @Test fun theResultsByNumber() {
        val x = Scripted(0, early = listOf(bytes(0x82, 0, 2))); val o = push(x, listOf(gr))
        assertFalse(o.record.ok); assertEquals("GPS + GLONASS: too big", o.record.detail); assertNull(o.held); assertTrue(x.pieces(0).isEmpty())
        assertEquals(listOf("taken", "checksum wrong", "too big", "incomplete"), (0..3).map { X1.resultName(it) })
    }

    // TST-course_gps_glonass_first: Files kept on the phone in another order are offered and sent with GPS + GLONASS first. Verifies RUL-xfer_gps_glonass_first.
    @Test fun gpsAndGlonassFirst() {
        val store = EpoStore(tmp.newFolder()); for (f in listOf(bds, gal, gr)) store.save(f)
        val files = store.all(); assertEquals(listOf(Kind.GR, Kind.GAL, Kind.BDS), files.map { it.kind })
        val x = Scripted(7); assertTrue(push(x, files).record.ok)
        assertEquals("piece 0", x.order.first()); for (k in 0..2) assertTrue(x.pieces(k).isNotEmpty())
    }

    // TST-course_result_before_the_next_file: No piece of the second file is written before the first one's result has been heard. Verifies RUL-xfer_phone_waits_for_result.
    @Test fun theResultBeforeTheNextFile() {
        val x = Scripted(3); assertTrue(push(x, listOf(gr, gal)).record.ok)
        assertEquals(List(x.pieces(0).size) { "piece 0" } + "result 0" + List(x.pieces(1).size) { "piece 1" } + "result 1", x.order)
        assertTrue(x.pieces(0).isNotEmpty() && x.pieces(1).isNotEmpty())
    }
}
