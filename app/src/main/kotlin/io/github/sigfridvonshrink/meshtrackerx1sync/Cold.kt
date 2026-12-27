// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import java.net.HttpURLConnection
import java.net.URL
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToInt

// The hourly temperatures ahead of a sync's place (RUL-cold_24_h_kept): the first hour's start, then one value an hour. Nothing of
// the place is kept.
data class Forecast(val fromMillis: Long, val celsius: List<Double>) {
    fun text() = (listOf(fromMillis.toString()) + celsius.map { it.toString() }).joinToString(",")

    companion object {
        fun of(text: String?): Forecast? {
            val p = text?.split(',') ?: return null
            val from = p[0].toLongOrNull() ?: return null
            val t = p.drop(1).map { it.toDoubleOrNull() ?: return null }
            return if (t.isEmpty()) null else Forecast(from, t)
        }
    }
}

// The hours left in the cold (RUL-cold_lowest_next_12_h, RUL-cold_factor_table, RUL-cold_air_taken_as_x1): derated by the lowest forecast of the next 12 h, the air's temperature taken as
// the X1's own.
object Cold {
    const val HOUR_MS = 3_600_000L
    const val AHEAD_MS = 12 * HOUR_MS
    const val AGAIN_MS = HOUR_MS // at most one request an hour
    const val WAIT_MS = 10_000L
    private const val POINTS = 25 // 24 h, both ends
    private const val MAX_BYTES = 16 * 1024

    private val FACTORS = listOf(-10.0 to 0.8, 0.0 to 0.9, 10.0 to 0.95, 20.0 to 1.0)

    // Straight between the points; below the first, the slope before it; never under 0.
    fun factor(celsius: Double): Double {
        if (celsius >= FACTORS.last().first) return 1.0
        val i = FACTORS.indexOfLast { it.first <= celsius }.coerceAtLeast(0)
        val (t0, f0) = FACTORS[i]
        val (t1, f1) = FACTORS[i + 1]
        return maxOf(0.0, f0 + (celsius - t0) * (f1 - f0) / (t1 - t0))
    }

    // The lowest of the next 12 h from now, to the degree shown; null when the forecast does not reach that far.
    fun lowest(f: Forecast?, nowMillis: Long): Int? {
        if (f == null || nowMillis < f.fromMillis) return null
        val first = ((nowMillis - f.fromMillis) / HOUR_MS).toInt()
        val last = ((nowMillis + AHEAD_MS - f.fromMillis + HOUR_MS - 1) / HOUR_MS).toInt()
        if (last >= f.celsius.size) return null
        return f.celsius.subList(first, last + 1).min().roundToInt()
    }

    fun words(celsius: Int) = (if (celsius < 0) "−" else "") + "${abs(celsius)} °C"

    // The request: the place in tenths of a degree, as rounded for the X1 (RUL-position_rounded_before_leaving), and nothing else of the phone: Android's own
    // User-Agent would name its model and build.
    fun url(p: Place10) = "https://api.open-meteo.com/v1/forecast?latitude=${tenths(p.lat10)}&longitude=${tenths(p.lon10)}" +
        "&hourly=temperature_2m&forecast_hours=$POINTS&timeformat=unixtime&timezone=GMT"

    fun request(p: Place10) = (URL(url(p)).openConnection() as HttpURLConnection).apply {
        setRequestProperty("User-Agent", "X1Sync")
        connectTimeout = 5_000
        readTimeout = 5_000
        instanceFollowRedirects = false
    }

    private fun tenths(v: Int) = "%.1f".format(Locale.ROOT, v / 10.0)

    // Its answer: an array of Unix hours and one of temperatures, hour after hour with none missing; else null.
    fun parse(json: String): Forecast? {
        val hourly = json.substringAfter("\"hourly\":", "")
        fun array(name: String) = Regex("\"$name\"\\s*:\\s*\\[([^\\]]*)]").find(hourly)?.groupValues?.get(1)?.split(',')?.map { it.trim() }
        val at = array("time")?.map { it.toLongOrNull() ?: return null } ?: return null
        val t = array("temperature_2m")?.map { it.toDoubleOrNull() ?: return null } ?: return null
        if (at.size != t.size || at.isEmpty() || at.zipWithNext().any { (a, b) -> b - a != 3600L } || t.any { it !in -90.0..60.0 }) return null
        return Forecast(at.first() * 1000, t)
    }

    // One request when the last one answered is an hour old or more; the forecast held stays when it fails.
    fun refresh(store: Store, place: Place10?, nowMillis: Long) {
        if (place == null || nowMillis - store.forecastAskedMillis in 0 until AGAIN_MS) return
        val c = request(place)
        try {
            val code = c.responseCode
            store.forecastAskedMillis = nowMillis
            if (code != 200) return
            val b = c.inputStream.use { s -> s.readNBytes(MAX_BYTES) }
            parse(String(b))?.let { store.forecast = it }
        } finally {
            c.disconnect()
        }
    }
}
