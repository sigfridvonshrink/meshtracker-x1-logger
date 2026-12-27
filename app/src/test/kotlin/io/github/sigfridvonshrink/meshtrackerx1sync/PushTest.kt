// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import kotlinx.coroutines.TimeoutCancellationException
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.withTimeout
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.IOException

class PushTest {
    private fun bytes(vararg b: Int) = ByteArray(b.size) { b[it].toByte() }
    private fun result(k: Kind, code: Int) = bytes(0x82, k.id, code)
    private val done = bytes(0x83)

    // An X1 that wants every file: `onTable` and `onEnd` what it says to those messages. With nothing left to say, a wait
    // runs out of time at once.
    private class Scripted(val fileResults: Boolean = true, val onTable: (Int) -> List<ByteArray> = { emptyList() }, val onCurve: (Int) -> List<ByteArray> = { emptyList() }, val onEnd: () -> List<ByteArray>) : Link {
        override val mtu = 247
        val air = ArrayDeque<ByteArray>()
        var tables = 0
        var curves = 0
        val order = mutableListOf<Int>()
        var ended = false
        override suspend fun write(b: ByteArray, answered: Boolean) {
            order += b[0].toInt()
            when (b[0].toInt()) {
                1 -> air += ByteArray(36).also { it[0] = 0x81.toByte(); it[1] = 7 }
                2 -> if (fileResults && b.size < 244) air += byteArrayOf(0x82.toByte(), b[1], 0) // the files' last chunk is a short one
                4 -> air += onTable(++tables)
                6 -> air += onCurve(++curves)
                3 -> { ended = true; air += onEnd() }
            }
        }
        override suspend fun next(ms: Long): ByteArray = air.removeFirstOrNull() ?: withTimeout(1) { awaitCancellation() }
    }

    private class Side(val give: ByteArray? = null, val curve: ByteArray? = null) : BatterySide {
        val told = mutableListOf<Int>()
        val curves = mutableListOf<Int>()
        override fun held() = 0 to 0L
        override fun open(log: X1Log) {}
        override fun store(position: Long, raw: ByteArray) = true
        override fun table(told: Int) = give
        override fun tableTold(crc: Int) { told += crc }
        override fun curve(told: Int) = curve
        override fun curveTold(crc: Int) { curves += crc }
    }

    private val gr = EpoFile(Kind.GR, ByteArray(72 * 4) { 1 })
    private val table = byteArrayOf(4, 0, 0)
    private fun push(link: Link, side: Side = Side(), files: List<EpoFile> = listOf(gr)) =
        runBlocking { Push.run(link, files, null, MorningBlock.OFF, 0, 0, side, { 0 }, {}, { _, _ -> }) }

    // One message of the battery log, a line in it, more to come.
    private fun logMessage() = ByteArray(18).also { it[0] = 0x85.toByte(); it[7] = 1; BattLine(BattLine.READING, 60, 0, 4000, 200, logger = true).bytes().copyInto(it, 8); Crc.sealed(it) }

    // TST-done_ends_the_push: A push whose end is answered by 83 is ok and whole, one without it fails for the log cut short. Verifies RUL-msg_83_done.
    @Test fun aLogCutShortFailsForTheLogAlone() {
        val o = push(Scripted { listOf(logMessage()) })
        assertFalse(o.record.ok)
        assertEquals("whole set · 1 files · battery log cut short, 1 lines kept", o.record.detail)
        assertEquals(gr.crc, o.held!!.single().crc)
        val whole = push(Scripted { listOf(done) })
        assertTrue(whole.record.ok); assertNotNull(whole.held)
        val both = push(Scripted { listOf(result(Kind.GR, 3), logMessage()) })
        assertFalse(both.record.ok); assertNull(both.held)
        assertEquals("GPS + GLONASS: incomplete · battery log cut short, 1 lines kept", both.record.detail)
    }

    // TST-table_sent_once_more: With no receipt the table is written twice in the push and the push goes on to its end (a refusal, and the next push: TST-table_goes_and_is_answered, TST-every_table_given_is_this_phones). Verifies RUL-msg_86_sent_again.
    @Test fun noReceiptForTheTableIsAsARefusal() {
        val silent = Scripted { listOf(done) }; val side = Side(table)
        assertTrue(push(silent, side).record.ok)
        assertEquals(2, silent.tables); assertTrue(silent.ended); assertEquals(listOf(0), side.told)
        val second = Scripted(onTable = { if (it == 1) emptyList() else listOf(bytes(0x86, 0, 0x34, 0x12)) }) { listOf(done) }; val s2 = Side(table)
        assertTrue(push(second, s2).record.ok); assertEquals(2, second.tables); assertEquals(listOf(0, 0x1234), s2.told)
    }

    // The curve's receipt is as the table's, and neither is taken for the other.
    // TST-curve_sent_as_table: The messages the phone writes begin with 01, the header, before the table, the curve and the end, also in a push with nothing else to send. Verifies RUL-push_header_first, RUL-msg_03_end, RUL-log_curve_sent_after_table.
    @Test fun theCurveIsSentAsTheTable() {
        val c = byteArrayOf(6, 0, 0); val taken = bytes(0x87, 0, 0x34, 0x12); val refused = bytes(0x87, 1, 0x78, 0x56)
        fun run(onCurve: (Int) -> List<ByteArray>): Pair<Scripted, Side> { val x = Scripted(onTable = { listOf(bytes(0x86, 0, 9, 0)) }, onCurve = onCurve) { listOf(done) }; val s = Side(table, c); assertTrue(push(x, s, emptyList()).record.ok); return x to s }
        run { listOf(taken) }.let { (x, s) -> assertEquals(listOf(1, 4, 6, 3), x.order); assertEquals(listOf(0, 0x1234), s.curves); assertEquals(listOf(0, 9), s.told) }
        run { if (it == 1) listOf(refused) else listOf(taken) }.let { (x, s) -> assertEquals(listOf(1, 4, 6, 6, 3), x.order); assertEquals(listOf(0, 0x5678, 0x1234), s.curves) }
        run { listOf(refused) }.let { (x, s) -> assertEquals(2, x.curves); assertEquals(listOf(0, 0x5678, 0x5678), s.curves) } // then at the next push
        run { emptyList() }.let { (x, s) -> assertEquals(2, x.curves); assertTrue(x.ended); assertEquals(listOf(0), s.curves) }
        run { if (it == 1) listOf(bytes(0x86, 0, 7, 0)) else listOf(taken) }.let { (x, s) -> assertEquals(2, x.curves); assertEquals(listOf(0, 0x1234), s.curves); assertEquals(listOf(0, 9), s.told) }
        val none = Scripted { listOf(done) }; push(none, files = emptyList()); assertEquals(listOf(1, 3), none.order)
    }

    @Test fun aLateFileResultIsKeptWhileTheReceiptIsAwaited() {
        val taken = bytes(0x86, 0, 0x34, 0x12)
        // the file's "taken" is taken back while the table's receipt is awaited
        val x = Scripted(onTable = { listOf(result(Kind.GR, 1), taken) }) { listOf(done) }; val side = Side(table)
        val o = push(x, side)
        assertEquals(1, x.tables); assertEquals(listOf(0, 0x1234), side.told)
        assertFalse(o.record.ok); assertEquals("GPS + GLONASS: checksum wrong", o.record.detail); assertNull(o.held)
    }

    // The whole push out of time ends it, whatever it was waiting for.
    @Test fun theWholePushOutOfTime() {
        val x = object : Link {
            val s = Scripted { emptyList() }
            override val mtu = 247
            override suspend fun write(b: ByteArray, answered: Boolean) = s.write(b, answered)
            override suspend fun next(ms: Long): ByteArray = s.air.removeFirstOrNull() ?: withTimeout(ms) { awaitCancellation() }
        }
        assertThrows(TimeoutCancellationException::class.java) {
            runBlocking { withTimeout(300) { Push.run(x, listOf(gr), null, MorningBlock.OFF, 0, 0, Side(table), { 0 }, {}, { _, _ -> }) } }
        }
        assertEquals(1, x.s.tables); assertFalse(x.s.ended)
    }

    // TST-what_the_user_is_told: The detail kept for the sync log is the plain words with the technical text in brackets, and the technical text alone for a failure with no words of its own. Verifies RUL-app_synclog_technical_text, RUL-msg_84_which_to_update, RUL-msg_84_try_again.
    @Test fun whatTheUserIsTold() {
        val late = runBlocking { try { withTimeout(1) { awaitCancellation() } } catch (e: TimeoutCancellationException) { e } }
        val f = Failure.of(late)
        assertEquals("The X1 did not answer in time. Double-click it to try again.", f.notice)
        assertEquals("The X1 did not answer in time. Double-click it to try again. (${late.message})", f.detail)
        assertEquals(f.notice, Failure.of(NoLink("connection failed (133)")).notice)
        assertEquals("This phone is no longer paired with the X1. Unpair in the app, then pair again with the PIN.", Failure.of(PushFailure(Why.NOT_PAIRED, "subscribing refused (5)")).notice)
        assertEquals("The link to the X1 was lost. Double-click it to try again. (the X1 hung up)", Failure.of(PushFailure(Why.LOST, "the X1 hung up")).detail)
        assertEquals("MTU 23: too small", Failure.of(IOException("MTU 23: too small")).detail)
        assertEquals("MTU 23: too small\nDouble-click the X1 to try again.", Failure.of(IOException("MTU 23: too small")).notice)
        assertEquals("IOException", Failure.of(IOException()).detail)
        assertEquals("Nearby devices is not allowed: the app cannot reach the X1", Failure.NOT_ALLOWED.notice)
        // a header refused, from the message itself
        var answer = bytes(0x84)
        val refusing = object : Link {
            override val mtu = 247
            override suspend fun write(b: ByteArray, answered: Boolean) {}
            override suspend fun next(ms: Long) = answer
        }
        val e = assertThrows(PushFailure::class.java) { push(refusing) }
        fun refused(vararg b: Int): Failure { answer = bytes(*b); return Failure.of(assertThrows(PushFailure::class.java) { push(refusing) }) }
        refused(0x84, X1.VERSION - 1, 1, 9, 2).let {
            assertEquals("The X1's firmware is too old for this app. Flash the latest release onto the X1.", it.notice)
            assertEquals("${it.notice} (the X1 speaks protocol version ${X1.VERSION - 1}, the app ${X1.VERSION}; firmware 1.9.2)", it.detail)
        }
        assertEquals("This app is too old for the X1's firmware. Update the app to the latest release.", refused(0x84, X1.VERSION + 1, 3, 0, 0).notice)
        assertEquals("The X1 refused the sync. Double-click it to try again.", refused(0x84, X1.VERSION, 2, 0, 0).notice) // the same protocol: a header damaged
        assertEquals("The X1 refused the sync: its firmware and this app do not understand each other. Update both to the latest release.", Failure.of(e).notice)
    }

    // TST-short_answers_fail: An empty notification, an 81 of 35 bytes, an 82 of 2, and an 86 and an 87 of 3 each fail the push in words naming the kind and its bytes, and an 81 of 36 goes on. Verifies RUL-msg_short_answer_fails.
    @Test fun anAnswerCutShortFailsThePush() {
        fun words(e: Throwable) = Failure.of(e).detail
        fun first(m: ByteArray) = object : Link {
            override val mtu = 247
            override suspend fun write(b: ByteArray, answered: Boolean) {}
            override suspend fun next(ms: Long) = m
        }
        assertEquals("an empty answer from the X1", words(assertThrows(IOException::class.java) { push(first(ByteArray(0))) }))
        assertEquals("an answer cut short: 81 in 1 bytes, not 36", words(assertThrows(IOException::class.java) { push(first(bytes(0x81))) }))
        assertEquals("an answer cut short: 81 in 35 bytes, not 36", words(assertThrows(IOException::class.java) { push(first(ByteArray(35).also { it[0] = 0x81.toByte() })) }))
        assertEquals("an answer cut short: 82 in 2 bytes, not 3", words(assertThrows(IOException::class.java) { push(first(bytes(0x82, 0))) }))
        assertEquals("an answer cut short: 86 in 3 bytes, not 4", words(assertThrows(IOException::class.java) { push(Scripted(onTable = { listOf(bytes(0x86, 0, 9)) }) { listOf(done) }, Side(table)) }))
        assertEquals("an answer cut short: 87 in 3 bytes, not 4", words(assertThrows(IOException::class.java) { push(Scripted(onCurve = { listOf(bytes(0x87, 0, 9)) }) { listOf(done) }, Side(curve = byteArrayOf(6, 0, 0))) }))
        assertTrue(push(Scripted { listOf(done) }).record.ok) // the scripted 81 is 36 bytes
        assertEquals(36, X1Log.AT + 10)
    }

    // TST-least_mtu: At MTU 159 nothing is written and the push fails as too small, at 160 it goes; the header at its longest, the table at its longest and the curve each fit a write at 160. Verifies RUL-msg_mtu_least_160.
    @Test fun underTheLeastMtuNothingIsWritten() {
        class At(override val mtu: Int) : Link {
            val s = Scripted { listOf(done) }
            override suspend fun write(b: ByteArray, answered: Boolean) = s.write(b, answered)
            override suspend fun next(ms: Long) = s.next(ms)
        }
        val under = At(159)
        assertEquals("MTU 159: too small", assertThrows(IOException::class.java) { push(under) }.message)
        assertTrue(under.s.order.isEmpty())
        assertTrue(push(At(160)).record.ok)
        val room = X1.LEAST_MTU - 3
        val curve = ChargingCurve(DoubleArray(ChargingCurve.STRETCHES) { 100.0 }, List(ChargingCurve.POINTS) { null }, BooleanArray(ChargingCurve.STRETCHES) { true })
        assertEquals(157, curve.message().size)
        assertTrue(curve.message().size <= room)
        assertTrue(X1.HEADER_ROOM <= room)
        assertTrue(7 + Curve.MAX_STEPS + 2 + 2 <= room) // `04` with the 128 points the X1 takes
    }

    // The time and the place ride in the header: written, they were sent, whatever came of the push after it.
    // TST-what_a_failed_push_sent: A sync that failed after its header was written says the time and the place were sent, one with no place says so, and one that failed before or at the header says neither was sent. Verifies RUL-app_last_push_time_place.
    @Test fun whatAFailedPushSent() {
        // A push as the service runs it, over the link that `connect` gives.
        fun failed(place: Place10?, connect: () -> Link): PushRecord {
            var header = false; var told: Pair<X1Battery?, X1Charge?> = null to null
            val e = assertThrows(Exception::class.java) {
                runBlocking { Push.run(Attempts.run({ 0L }, {}) { connect() }, listOf(gr), place, MorningBlock.OFF, 0, 0, Side(), { 0 }, { header = true }) { b, c -> told = b to c } }
            }
            return Push.failed(0, 5, Failure.of(e), "scan", header, place, told)
        }
        fun link(write: () -> Unit = {}, next: () -> ByteArray) = object : Link {
            override val mtu = 247
            override suspend fun write(b: ByteArray, answered: Boolean) = write()
            override suspend fun next(ms: Long) = next()
        }
        fun tiles(p: PushRecord) = listOf(Words.time(p), Words.place(p), Words.files(p))
        val lost = { throw PushFailure(Why.LOST, "the X1 hung up") }
        val place = Place10(0, 0)
        val refused = failed(place) { link { bytes(0x84, 3) } }
        assertTrue(refused.timeSent); assertTrue(refused.placeSent); assertEquals(listOf("sent", "sent, 0.1°", "not sent"), tiles(refused))
        assertEquals(listOf("sent", "not sent", "not sent"), tiles(failed(null) { link { bytes(0x84, 3) } })) // no place to send
        assertEquals(listOf("sent", "sent, 0.1°", "not sent"), tiles(failed(place) { link(next = lost) })) // lost before the X1's answer
        assertEquals(listOf("not sent", "not sent", "not sent"), tiles(failed(place) { link(write = lost) { bytes(0x84, 3) } })) // the header itself not written
        assertEquals(listOf("not sent", "not sent", "not sent"), tiles(failed(place) { throw NoLink("connection failed (133)") })) // never connected
        val answered = failed(place) { Scripted(fileResults = false) { emptyList() } } // lost among the files
        assertNotNull(answered.battery); assertEquals(listOf("sent", "sent, 0.1°", "not known"), tiles(answered))
        assertEquals(answered, PushRecord.of(answered.json()))
    }

    // TST-attempts_at_a_connection: Each attempt begins 2 s after the failure of the one before. Verifies RUL-attempts_2_s_apart, RUL-no_attempt_after_45_s, RUL-only_last_failure_told.
    @Test fun attemptsAtAConnection() {
        // each attempt takes `ms`; the one numbered `good` connects
        fun attempts(ms: Long, good: Int): Pair<String, List<Long>> {
            var t = 0L; val begun = mutableListOf<Long>()
            val r = runBlocking {
                try { Attempts.run({ t }, { t += it }) { begun += t; t += ms; if (begun.size == good) "up" else throw NoLink("failure ${begun.size}") } } catch (e: NoLink) { e.message!! }
            }
            return r to begun
        }
        assertEquals("up" to listOf(0L), attempts(500, 1))
        assertEquals("up" to listOf(0L, 2_500L, 5_000L), attempts(500, 3))
        assertEquals("failure 3" to listOf(0L, 2_500L, 5_000L), attempts(500, 4)) // the last one's
        assertEquals("failure 3" to listOf(0L, 22_000L, 44_000L), attempts(20_000, 4))
        assertEquals("failure 2" to listOf(0L, 24_000L), attempts(22_000, 4)) // a third would begin past 45 s
        var n = 0
        assertThrows(IOException::class.java) { runBlocking { Attempts.run({ 0L }, {}) { n++; throw IOException("Bluetooth unavailable") } } }
        assertEquals(1, n)
    }

    // TST-the_reminder_and_the_logger: A charge whose reminder was already given owes none any more. Verifies RUL-app_reminder_once, RUL-app_reminder_not_logging.
    @Test fun theReminderAndTheLogger() {
        val b = X1Battery(3900, 55, 1 or 2, 179)
        assertEquals(1_000L, ChargeFlow.toRemind(1_000, b))
        assertNull(ChargeFlow.toRemind(1_000, b.copy(flags = 1 or 2 or 16))) // logging: it asks nothing at 80 %
        assertNull(ChargeFlow.toRemind(null, b)); assertEquals(1_000L, ChargeFlow.toRemind(1_000, null))
        assertEquals(1_000 + Charge.REMIND_AFTER_MS, ChargeFlow.owed(ChargeState(500, 1_000)))
        for (s in listOf(ChargeState(), ChargeState(500, 0), ChargeState(500, 1_000, word = true), ChargeState(500, 1_000, reminded = true))) assertNull(ChargeFlow.owed(s))
    }

    // Switched on after the plug, it asks nothing at 80 % either: the reminder owed is no more, and stays so once it is off again.
    // TST-logging_on_the_cable_ends_the_reminder: After a push with the logger on ended the reminder, a push with the logger off again leaves none owed. Verifies RUL-app_reminder_not_back.
    @Test fun loggingOnTheCableEndsTheReminder() {
        val s = ChargeState(500, 1_000); val off = X1Battery(3900, 55, 1 or 2, 179); val on = off.copy(flags = 1 or 2 or 16)
        assertEquals(s, ChargeFlow.afterPush(s, off)); assertEquals(s, ChargeFlow.afterPush(s, null))
        val after = ChargeFlow.afterPush(s, on)
        assertEquals(ChargeState(500, 0), after); assertNull(ChargeFlow.owed(after)); assertNull(ChargeFlow.owed(ChargeFlow.afterPush(after, off)))
    }
}
