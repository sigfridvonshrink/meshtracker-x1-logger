// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.IOException

// The hours left in the cold (RUL-cold_factor_table, RUL-cold_lowest_next_12_h, RUL-cold_request_user_agent, RUL-app_card_cold_hours, RUL-app_card_plain_hours_alone, RUL-app_warning_by_cold_hours), and the orbits looked at in every window (RUL-md5_files_fetched, RUL-only_changed_downloaded, RUL-epo_user_agent, RUL-epo_md5_mismatch_dropped, RUL-epo_not_run_out).
class ColdTest {
    private val h = Cold.HOUR_MS
    private val t0 = 1_797_958_800_000L // an hour's start

    // TST-cold_factors: The factor is 1 at 20 °C and above and the table's own at 10, 0 and −10 °C. Verifies RUL-cold_factor_table, RUL-cold_factor_straight_between, RUL-cold_factor_below_minus_10.
    @Test fun factors() {
        for ((t, f) in listOf(35.0 to 1.0, 20.0 to 1.0, 15.0 to 0.975, 10.0 to 0.95, 5.0 to 0.925, 0.0 to 0.9, -5.0 to 0.85, -10.0 to 0.8, -20.0 to 0.7, -200.0 to 0.0))
            assertEquals("$t", f, Cold.factor(t), 1e-9)
        var was = 0.0
        for (t in -300..300) Cold.factor(t / 10.0).let { assertTrue(it >= was); was = it } // never less in the warmer
    }

    // TST-lowest_of_next_12_h: Of a forecast of 25 hours the lowest is taken from now to 12 h ahead, a colder hour counting only once it is within them. Verifies RUL-cold_lowest_next_12_h.
    @Test fun twelveHoursFromNow() {
        // 25 hours: 10 °C but for one hour at −4.6, the 15th
        val f = Forecast(t0, List(25) { if (it == 15) -4.6 else 10.0 })
        assertEquals(10, Cold.lowest(f, t0)); assertEquals(10, Cold.lowest(f, t0 + 2 * h))
        assertEquals(-5, Cold.lowest(f, t0 + 2 * h + 1)); assertEquals(-5, Cold.lowest(f, t0 + 3 * h))
        assertEquals(-5, Cold.lowest(f, t0 + 12 * h)) // the last hour it reaches 12 h ahead
        assertNull(Cold.lowest(f, t0 + 12 * h + 1)); assertNull(Cold.lowest(f, t0 - 1)); assertNull(Cold.lowest(null, t0))
    }

    @Test fun kept() {
        val f = Forecast(t0, listOf(1.5, -3.0)); assertEquals(f, Forecast.of(f.text()))
        for (bad in listOf(null, "", "x", "5", "5,a")) assertNull(Forecast.of(bad))
    }

    // TST-fixed_user_agent: The request for one of MediaTek's files carries the User-Agent X1Sync and not Android's own. Verifies RUL-epo_user_agent, RUL-cold_24_h_kept, RUL-cold_request_user_agent.
    @Test fun request() {
        val u = Cold.url(Place10(-5, 1234)) // no more of the place than its tenths
        assertTrue(u, u.startsWith("https://api.open-meteo.com/v1/forecast?latitude=-0.5&longitude=123.4&hourly=temperature_2m&forecast_hours=25&"))
        assertEquals(Place10(12, -34), Place.round(1.2345678, -3.4211111))
        assertEquals("X1Sync", Cold.request(Place10(-5, 1234)).getRequestProperty("User-Agent")) // not Android's own, which names the phone
        assertEquals("X1Sync", EpoServer.request("EPO_GR_3_1.MD5").getRequestProperty("User-Agent"))
    }

    @Test fun answer() {
        // as the server gave it, its units first
        val a = """{"latitude":48.9,"utc_offset_seconds":0,"hourly_units":{"time":"unixtime","temperature_2m":"°C"},"hourly":{"time":[1797958800,1797962400,1797966000],"temperature_2m":[8.3,-7,6.7]}}"""
        assertEquals(Forecast(t0, listOf(8.3, -7.0, 6.7)), Cold.parse(a))
        for (bad in listOf("", "{}", """{"error":true,"reason":"x"}""", a.dropLast(12), a.replace("-7", "null"), a.replace("1797962400", "1797962401"), a.replace("8.3,", ""), a.replace("6.7", "99")))
            assertNull(bad, Cold.parse(bad))
    }

    // TST-card_hours_in_the_cold: At 80 % and −5 °C the card's now has 49 h and beside it "41 h at −5 °C today". Verifies RUL-app_card_cold_hours, RUL-app_card_cold_counted_down, RUL-app_card_plain_hours_alone, RUL-app_card_no_hours.
    @Test fun theCard() {
        val b = X1Battery(4000, 80, 8 or 16, 163) // 49 h
        fun left(cold: Int?, after: Long = 0, x: X1Battery = b) = Off.now(x, null, t0, t0 + after, cold) as BatteryNow.Left
        assertEquals(49, left(-5).hours); assertEquals("41 h at −5 °C today", left(-5).coldWords())
        assertEquals(39, left(-5, 10 * h).hours); assertEquals("33 h at −5 °C today", left(-5, 10 * h).coldWords()) // both counted down
        assertEquals("44 h at 0 °C today", left(0).coldWords())
        assertNull(left(20).coldWords()); assertNull(left(null).coldWords()); assertEquals(49, left(null).coldHours)
        assertEquals("empty at −5 °C today", left(-5, 48 * h).coldWords()); assertNull(left(-5, 49 * h).coldWords()) // the plain hours empty: said once
        assertTrue(Off.now(b.copy(flags = 8), null, t0, t0, -5) is BatteryNow.Off); assertTrue(Off.now(b.copy(flags = 9), null, t0, t0, -5) is BatteryNow.OnCable)
    }

    // TST-warning_by_cold_hours: 12.9 h give no warning with no forecast and one of 11 h at −5 °C. Verifies RUL-app_warning_by_cold_hours.
    @Test fun theWarning() {
        val b = X1Battery(3700, 22, 8, 170) // 12.9 h
        assertNull(X1Battery.warning(b, null, t0, t0)); assertNull(X1Battery.warning(b, null, t0, t0, 20)); assertNull(X1Battery.warning(b, null, t0, t0, 10)) // 12.3
        val w = X1Battery.warning(b, null, t0, t0, -5)!!
        assertTrue(w, w.startsWith("Charge the X1: about 11 h of logging left at −5 °C today (22 % "))
        assertNull(X1Battery.warning(b.copy(flags = 9), null, t0, t0, -5)); assertNull(X1Battery.warning(b, null, t0, t0 + 24 * h, -5))
        assertTrue(X1Battery.warning(b.copy(percent = 18), null, t0, t0, 25)!!.startsWith("Charge the X1: about 10 h of logging left (18 % "))
    }

    // MediaTek's server: what is asked of it, and what comes back.
    private class Server(val files: Map<String, ByteArray>) {
        val asked = mutableListOf<String>()
        fun get(name: String, max: Int): ByteArray {
            asked += name
            return files[name]?.also { if (it.size > max) throw IOException("too long") } ?: throw IOException("$name: HTTP 404")
        }
    }

    // TST-only_what_changed_is_downloaded: EpoServer.fetch asks for the file's .MD5 first, and for nothing else when the sum is the one held (shown for GPS + GLONASS only; the other two names would come with a test of RUL-three_epo_files). Verifies RUL-md5_files_fetched, RUL-only_changed_downloaded, RUL-epo_md5_checked, RUL-epo_md5_mismatch_dropped.
    @Test fun onlyWhatChangedIsDownloaded() {
        val hour = 411576L
        val now = GpsTime.millisOf(hour) + h
        fun gr(mark: Int) = ByteArray(12 * 4 * 72).also { d -> for (r in 0 until 48) { val x = hour + r / 4 * 6; d[r * 72] = x.toByte(); d[r * 72 + 1] = (x shr 8).toByte(); d[r * 72 + 2] = (x shr 16).toByte(); d[r * 72 + 9] = mark.toByte() } }
        val old = EpoFile(Kind.GR, gr(1))
        fun server(md5: String, data: ByteArray) = Server(mapOf("EPO_GR_3_1.MD5" to (md5 + "\r\n\u0000").toByteArray(), "EPO_GR_3_1.DAT" to data))
        // the same: its sum alone is asked for
        server(old.md5.uppercase(), old.data).let { s -> assertNull(EpoServer.fetch(Kind.GR, old.md5, now, s::get)); assertEquals(listOf("EPO_GR_3_1.MD5"), s.asked) }
        // changed, or none held: downloaded
        val new = EpoFile(Kind.GR, gr(2))
        server(new.md5, new.data).let { s -> assertEquals(new.crc, EpoServer.fetch(Kind.GR, old.md5, now, s::get)!!.crc); assertEquals(2, s.asked.size) }
        assertNotNull(EpoServer.fetch(Kind.GR, null, now, server(new.md5, new.data)::get))
        // refused: a file of another hour than its sum, no sum, no file, one run out
        fun refused(at: Long, s: Server) = try { EpoServer.fetch(Kind.GR, old.md5, at, s::get); false } catch (e: IOException) { true }
        assertTrue(refused(now, server(new.md5, old.data))); assertTrue(refused(now, server("<html>", new.data))); assertTrue(refused(now, Server(emptyMap())))
        assertTrue(refused(now + 72 * h, server(new.md5, new.data))); assertFalse(refused(now, server(new.md5, new.data)))
    }
}
