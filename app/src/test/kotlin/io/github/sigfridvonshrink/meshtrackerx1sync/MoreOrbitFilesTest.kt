// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLConnection
import java.net.URLStreamHandler

// The orbit files: where they come from, how large they may be, their checksum.
class MoreOrbitFilesTest {
    private val hour = 411576L
    private val now = GpsTime.millisOf(hour) + 3_600_000

    // A sound file: 4 sets for each of its days from `hour`, `perSet` records each; Galileo and BDS with an ionosphere record.
    private fun epo(kind: Kind, perSet: Int): ByteArray {
        val hours = (0 until kind.days * 4).flatMap { s -> List(perSet) { hour + 6 * s } }
        val head = if (kind == Kind.GR) 0 else 1
        return ByteArray((head + hours.size) * 72).also { b ->
            hours.forEachIndexed { i, h -> for (k in 0..2) b[(head + i) * 72 + k] = (h shr (8 * k)).toByte() }
        }
    }

    private fun names(k: Kind) = listOf(k.file.removeSuffix(".DAT") + ".MD5", k.file)

    // TST-orbits_three_files: The files are GPS + GLONASS, Galileo and BDS under MediaTek's names, with the kinds 0, 1 and 2, and no other. Verifies RUL-three_epo_files.
    @Test fun theThreeFiles() {
        assertEquals(listOf(Triple(0, "EPO_GR_3_1.DAT", "GPS + GLONASS"), Triple(1, "EPO_GAL_7.DAT", "Galileo"), Triple(2, "EPO_BDS_3.DAT", "BeiDou")), Kind.entries.map { Triple(it.id, it.file, it.label) })
    }

    // TST-orbits_from_mediatek: Both names the app fetches for each file are asked of MediaTek's server, at its root. Verifies RUL-app_fetches_epo_files.
    @Test fun fromMediaTeksServer() {
        for (k in Kind.entries) {
            val asked = mutableListOf<String>()
            // the names fetch() itself asks for: the sum, then the file, here one that does not match it
            assertThrows(IOException::class.java) { EpoServer.fetch(k, null, now) { name, _ -> asked += name; if (asked.size == 1) "0".repeat(32).toByteArray() else epo(k, 1) } }
            assertEquals(names(k), asked)
            for (n in asked) EpoServer.request(n).url.let { assertEquals("wepodownload.mediatek.com", it.host); assertEquals("/$n", it.path) }
        }
    }

    // TST-orbits_never_plain_http: Every request for a file or its sum is https and follows no redirect, so that no answer can lead to plain http. Verifies RUL-epo_over_https.
    @Test fun neverPlainHttp() {
        for (n in Kind.entries.flatMap { names(it) }) EpoServer.request(n).let { assertEquals("https", it.url.protocol); assertFalse(it.instanceFollowRedirects) }
    }

    // TST-orbits_larger_than_slot: A file sound in all else is refused as larger than the X1 takes once it passes the slot of its kind, and passes just under it. Verifies RUL-epo_fits_slot.
    @Test fun largerThanTheSlot() {
        for ((k, most, slot) in listOf(Triple(Kind.GR, 75, 65_536), Triple(Kind.GAL, 32, 65_536), Triple(Kind.BDS, 56, 49_152))) {
            val fits = epo(k, most); val over = epo(k, most + 1)
            assertTrue(fits.size <= slot && over.size > slot)
            assertNull(EpoCheck.problem(k, fits, now))
            assertEquals("${over.size} bytes: larger than the X1 takes", EpoCheck.problem(k, over, now))
        }
    }

    // TST-orbits_crc_32: The checksum the phone computes for a file is the CRC-32 the firmware computes, by its known check value. Verifies RUL-xfer_crc_by_phone.
    @Test fun theChecksumIsCrc32() {
        assertEquals(0xCBF43926L, EpoFile(Kind.GR, "123456789".toByteArray(Charsets.US_ASCII)).crc)
    }

    // A server's answer that is not the network's: `body` as long as it goes, what was read of it counted.
    private class Answer(u: URL, val body: ByteArray?) : HttpURLConnection(u) {
        var read = 0
        var hungUp = false
        override fun connect() {}
        override fun usingProxy() = false
        override fun disconnect() { hungUp = true }
        override fun getResponseCode() = 200
        override fun getInputStream(): InputStream = body?.inputStream() ?: object : InputStream() { // null: it never ends
            override fun read(): Int = throw AssertionError("read byte by byte")
            override fun read(b: ByteArray, off: Int, len: Int): Int {
                if (read > 1_000_000) throw AssertionError("still reading after $read bytes")
                read += len
                return len
            }
        }
    }

    // TST-orbits_endless_answer: An answer that never ends is dropped and hung up on as soon as what was read passes the slot, a buffer of 8 KB past it at most. Verifies RUL-epo_too_long_dropped.
    @Test fun anEndlessAnswerIsDropped() {
        for ((k, slot) in listOf(Kind.GR to 65_536, Kind.GAL to 65_536, Kind.BDS to 49_152)) {
            val made = mutableListOf<Answer>()
            Https.answer = { u -> Answer(u, if (u.path.endsWith(".MD5")) "0".repeat(32).toByteArray() else null).also { made += it } }
            try {
                val e = assertThrows(IOException::class.java) { EpoServer.fetch(k, null, now) }
                assertEquals("${k.file}: more than $slot bytes", e.message)
            } finally {
                Https.answer = null
            }
            assertEquals(names(k), made.map { it.url.path.removePrefix("/") })
            assertTrue("${made[1].read}", made[1].read in slot + 1..slot + 8192)
            assertTrue(made[1].hungUp)
        }
    }

    // TST-server_file_never_goes_back: A file from the server that begins earlier than the one held does not take its place; one that begins at the same hour or later does, and so does any when none is held. Verifies RUL-epo_never_older.
    @Test fun aServersFileNeverGoesBack() {
        assertTrue(Downloads.goesForward(null, 100))
        assertTrue(Downloads.goesForward(100, 100)); assertTrue(Downloads.goesForward(100, 106))
        assertFalse(Downloads.goesForward(106, 100))
    }
}
