// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.content.Context
import android.content.ContextWrapper
import android.content.SharedPreferences
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLConnection
import java.net.URLStreamHandler

// What goes by the times and values the phone keeps: the look at the opening, the card's hours, the forecast. Over a phone made of
// a folder and maps, and with a stand-in for the connection to Open-Meteo: nothing here goes out.
class MoreKeptOnPhoneTest {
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
    private val hour = 3_600_000L
    private val minute = 60_000L

    // TST-look_at_opening_after_6_h: At its opening the app is due a look with none made yet or the last whole check 6 h old, not with one a minute younger, and a failed look since does not count (that a push and the menu look every time needs a phone). Verifies RUL-no_limit_on_looking.
    @Test fun theLookAtTheOpening() {
        val c = phone(); val s = Store(c)
        assertTrue(Downloads.due(c))
        val now = System.currentTimeMillis()
        s.checkedMillis = now - 5 * hour; assertFalse(Downloads.due(c))
        s.checkedMillis = now - 6 * hour + minute; assertFalse(Downloads.due(c))
        s.checkedMillis = now - 6 * hour; assertTrue(Downloads.due(c))
        s.attemptedMillis = now; assertTrue(Downloads.due(c))
        s.checkedMillis = now + hour; assertTrue(Downloads.due(c)) // a look dated ahead, the clock set right since: due
    }

    // TST-next_push_sets_hours_right: The card's hours, counted down for 5 h from one push, are those of the next push's own battery as soon as it is kept. Verifies RUL-app_card_hours_set_right, RUL-app_card_percent_now.
    @Test fun theNextPushSetsTheHoursRight() {
        val s = Store.of(phone(), "AA:00:00:00:00:01"); val t0 = 1_798_000_000_000L
        fun push(at: Long, percent: Int) = s.add(PushRecord(at, 5, true, emptyList(), 0, true, false, "up to date", battery = X1Battery(3800, percent, 8 or 16, 164)))
        fun card(now: Long) = s.lastBattery()!!.let { Off.now(it.battery!!, it.charge, it.atMillis, now) }
        push(t0, 64); assertEquals(BatteryNow.Left(39, 64), card(t0))
        val later = t0 + 5 * hour
        assertEquals(BatteryNow.Left(34, 55), card(later)) // counted down by the app: 64 less 5 h at 1.64 %/h
        push(later, 60); assertEquals(BatteryNow.Left(36, 60), card(later)) // 60 / 1.64
        assertEquals(BatteryNow.Left(35, 58), card(later + hour)) // and on from there
        assertEquals(0, Hours.percentNow(10, 164, t0, t0 + 100 * hour)); assertEquals(64, Hours.percentNow(64, 164, t0, t0 - hour)) // never under 0, nor counted up
    }

    // ---- the forecast ----

    // Open-Meteo's answer, or none at all with `body` null.
    private class Answer(u: URL, val code: Int, val body: String?) : HttpURLConnection(u) {
        override fun connect() {}
        override fun disconnect() {}
        override fun usingProxy() = false
        override fun getResponseCode() = if (body == null) throw IOException("no answer") else code
        override fun getInputStream(): InputStream = body!!.byteInputStream()
    }

    private companion object {
        var standIn: ((URL) -> URLConnection)? // the one stand-in for https that all the tests share
            get() = Https.answer
            set(v) { Https.answer = v }
    }

    @After fun noStandIn() { standIn = null }

    private val now = 1_797_958_800_000L // an hour's start
    private val place = Place10(12, -34)
    private fun answer(celsius: Double) = (0 until 25).let { h -> """{"hourly":{"time":[${h.joinToString(",") { "${now / 1000 + it * 3600}" }}],"temperature_2m":[${h.joinToString(",") { "$celsius" }}]}}""" }
    private fun open(code: Int, body: String?): () -> Int { var n = 0; standIn = { n++; Answer(it, code, body) }; return { n } }

    // TST-forecast_once_an_hour: No request goes out within the hour of the last one answered and one does at the hour, while a request with no answer leaves that time as it was and is made again at once. Verifies RUL-cold_asked_once_an_hour.
    @Test fun askedOnceAnHour() {
        val s = Store(phone()); val asked = open(200, answer(7.0))
        s.forecastAskedMillis = now - 59 * minute; Cold.refresh(s, place, now); assertEquals(0, asked()); assertNull(s.forecast)
        val before = now - 60 * minute; s.forecastAskedMillis = before
        val silent = open(0, null)
        repeat(2) { assertThrows(IOException::class.java) { Cold.refresh(s, place, now) }; assertEquals(it + 1, silent()); assertEquals(before, s.forecastAskedMillis) }
        val again = open(200, answer(7.0))
        Cold.refresh(s, place, now); assertEquals(1, again()); assertEquals(now, s.forecastAskedMillis); assertEquals(Forecast(now, List(25) { 7.0 }), s.forecast)
        Cold.refresh(s, place, now + 59 * minute); assertEquals(1, again())
        Cold.refresh(s, place, now + 60 * minute); assertEquals(2, again())
    }

    // TST-forecast_held_serves: With no place, no answer or an answer that is no forecast the one held stays and serves until fewer than 12 h of it are left, and the request's waits to connect and to read are 10 s at most together. Verifies RUL-cold_held_forecast_serves.
    @Test fun theForecastHeldServes() {
        val s = Store(phone()); val held = Forecast(now, List(25) { 3.0 }); s.forecast = held
        val at = now + 2 * hour
        val asked = open(200, answer(7.0)); Cold.refresh(s, null, at); assertEquals(0, asked()); assertEquals(held, s.forecast)
        open(0, null); assertThrows(IOException::class.java) { Cold.refresh(s, place, at) }; assertEquals(held, s.forecast)
        open(500, "{}"); Cold.refresh(s, place, at); assertEquals(held, s.forecast)
        open(200, "{}"); Cold.refresh(s, place, at + hour); assertEquals(held, s.forecast)
        assertEquals(3, Cold.lowest(s.forecast, at)); assertEquals(3, Cold.lowest(s.forecast, now + 12 * hour)); assertNull(Cold.lowest(s.forecast, now + 12 * hour + 1))
        val c = Cold.request(place)
        assertTrue(c.connectTimeout > 0 && c.readTimeout > 0) // 0 would wait for ever
        assertTrue(c.connectTimeout + c.readTimeout <= 10_000)
    }
}
