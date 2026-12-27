// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

// The battery log's messages one by one: what is taken, and which receipt is answered when.
class MoreLogReceiverTest {
    private val id = 0xABCD

    private fun line(s: Long) = BattLine(BattLine.READING, s, mv = 4000, temp = 200, logger = true).bytes()

    // `85` as the X1 sends it: the id, the position, the number of lines with bit 7 on the last message, the lines, the CRC-16.
    private fun message(position: Long, lines: Int = 1, last: Boolean = false): ByteArray {
        val m = ByteArray(10 + 8 * lines)
        m[0] = 0x85.toByte(); m[1] = id.toByte(); m[2] = (id shr 8).toByte()
        for (i in 0..3) m[3 + i] = (position shr (8 * i)).toByte()
        m[7] = (lines or (if (last) 0x80 else 0)).toByte()
        for (i in 0 until lines) line(60L * (i + 1)).copyInto(m, 8 + 8 * i)
        return Crc.sealed(m)
    }

    // The next position a receipt tells.
    private fun position(receipt: ByteArray?): Long {
        assertNotNull("no receipt", receipt)
        return (0..3).fold(0L) { n, i -> n or ((receipt!![3 + i].toLong() and 0xff) shl (8 * i)) }
    }

    private class Kept(var works: Boolean = true) : (Long, ByteArray) -> Boolean {
        val at = mutableListOf<Long>()
        override fun invoke(position: Long, raw: ByteArray): Boolean { if (works) at += position; return works }
    }

    // TST-logreceiver_crc16_wrong: A message right in all but the last byte of its CRC-16 is not stored and is answered with the old position, and the same message whole is stored. Verifies RUL-app_log_checks_crc16.
    @Test fun aWrongCrc16IsNotStored() {
        val kept = Kept(); val r = LogReceiver(id, 100, kept)
        val good = message(100, lines = 2); val bad = good.copyOf().also { it[it.size - 1] = (it[it.size - 1].toInt() xor 1).toByte() }
        assertEquals(100L, position(r.take(bad)))
        assertTrue(kept.at.isEmpty()); assertEquals(100L, r.next); assertEquals(0, r.lines)
        r.take(good)
        assertEquals(listOf(100L), kept.at); assertEquals(102L, r.next); assertEquals(2, r.lines)
    }

    // TST-logreceiver_crc8_wrong: A message whose CRC-16 is right but one of whose lines, first or last, does not match its CRC-8 is not stored and is answered with the old position. Verifies RUL-app_log_checks_crc8.
    @Test fun aWrongCrc8IsNotStored() {
        for (k in 0..2) {
            val kept = Kept(); val r = LogReceiver(id, 100, kept)
            val bad = message(100, lines = 3).also { it[8 + 8 * k + 5] = (it[8 + 8 * k + 5].toInt() xor 1).toByte() }
            Crc.sealed(bad); assertTrue(Crc.isSealed(bad))
            assertEquals("line $k", 100L, position(r.take(bad)))
            assertTrue(kept.at.isEmpty()); assertEquals(100L, r.next); assertEquals(0, r.lines)
        }
    }

    // TST-logreceiver_receipt_at_8_and_last: Of right messages in turn only the 8th and the 16th are answered, each with the next position, and the last one is answered at once. Verifies RUL-app_log_receipt_every_8.
    @Test fun aReceiptAfterEvery8AndTheLast() {
        val r = LogReceiver(id, 0, Kept())
        for (n in 1..18) {
            val receipt = r.take(message(n - 1L))
            if (n % 8 == 0) assertEquals(n.toLong(), position(receipt)) else assertNull("message $n", receipt)
            assertFalse(r.complete)
        }
        assertEquals(19L, position(r.take(message(18, last = true)))); assertTrue(r.complete)
        assertEquals(1L, position(LogReceiver(id, 0, Kept()).take(message(0, last = true)))) // the first being the last too
    }

    // TST-logreceiver_receipt_at_once: A damaged message, or a later one showing one missing, is answered at once with the old position, the wrong ones after it are not, and after a right one a wrong one is answered again. Verifies RUL-app_log_receipt_at_once.
    @Test fun aReceiptAtOnceForAWrongOne() {
        fun damaged(position: Long) = message(position).also { it[9] = (it[9].toInt() xor 1).toByte() }
        fun missing(position: Long) = message(position + 1) // the one after it
        for (wrong in listOf(::damaged, ::missing)) {
            val r = LogReceiver(id, 50, Kept())
            assertNull(r.take(message(50))); assertNull(r.take(message(51)))
            assertEquals(52L, position(r.take(wrong(52)))) // at once, not at the 8th
            assertNull(r.take(wrong(52))); assertNull(r.take(message(54))) // once
            assertEquals(52L, r.next)
            assertNull(r.take(message(52))) // the right one comes
            assertEquals(53L, position(r.take(wrong(53)))); assertNull(r.take(wrong(53)))
        }
    }

    // TST-logreceiver_receipt_bytes: The receipt is 05, the log's id, the next position it lacks and a CRC-16, all little-endian, and its position goes past lines only once they were stored. Verifies RUL-msg_05_log_receipt.
    @Test fun theReceiptsBytes() {
        assertEquals(0x29B1, Crc.crc16("123456789".toByteArray(), 9)) // the CRC-16's published check value
        fun receipt(next: Int): ByteArray {
            val b = byteArrayOf(0x05, 0xCD.toByte(), 0xAB.toByte(), next.toByte(), 0x03, 0x02, 0x01)
            val c = Crc.crc16(b, b.size)
            return b + byteArrayOf(c.toByte(), (c shr 8).toByte())
        }
        val from = 0x01020304L
        assertArrayEquals(receipt(0x04), LogReceiver(id, from, Kept()).take(message(from, lines = 0, last = true))) // nothing new
        assertArrayEquals(receipt(0x06), LogReceiver(id, from, Kept()).take(message(from, lines = 2, last = true)))
        assertArrayEquals(receipt(0x04), LogReceiver(id, from, Kept(works = false)).take(message(from, lines = 2, last = true))) // could not be stored
    }
}
