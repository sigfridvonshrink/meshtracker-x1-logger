// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.Manifest
import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.PackageManager
import android.location.LocationManager
import kotlin.math.roundToInt

// The phone's place for the receiver (RUL-position_rounded_before_leaving, RUL-position_from_coarse_location, RUL-no_recent_position_time_alone): Android's approximate location only, rounded here to tenths of a
// degree before anything else sees it. None without the permission, or with nothing known from the last 12 hours.
object Place {
    private const val MAX_AGE_MS = 12 * 3_600_000L

    @SuppressLint("MissingPermission")
    fun rounded(c: Context, nowMillis: Long): Place10? {
        if (c.checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) != PackageManager.PERMISSION_GRANTED) return null
        val lm = c.getSystemService(LocationManager::class.java) ?: return null
        val best = listOf(LocationManager.FUSED_PROVIDER, LocationManager.NETWORK_PROVIDER, LocationManager.PASSIVE_PROVIDER)
            .mapNotNull { p -> try { lm.getLastKnownLocation(p) } catch (_: Exception) { null } }
            .filter { nowMillis - it.time < MAX_AGE_MS }
            .maxByOrNull { it.time } ?: return null
        return round(best.latitude, best.longitude)
    }

    fun round(lat: Double, lon: Double) = Place10((lat * 10).roundToInt().coerceIn(-900, 900), (lon * 10).roundToInt().coerceIn(-1800, 1800))
}
