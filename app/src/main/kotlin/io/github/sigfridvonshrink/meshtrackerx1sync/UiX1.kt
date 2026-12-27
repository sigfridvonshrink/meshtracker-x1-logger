// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.cos
import kotlin.math.sin

// Okabe–Ito, by system: told apart without the colour by the legend's places.
private fun ringColor(k: Kind) = when (k) {
    Kind.GAL -> Color(0xFF0072B2)
    Kind.GR -> Color(0xFFD55E00)
    Kind.BDS -> Color(0xFF009E73)
}

@Composable
internal fun Hero(held: List<HeldFile>, address: String, bonded: Boolean, seen: Long, lastSync: Long, now: Long, scan: String, watchFails: Int, firmware: String?, battery: PushRecord?, cold: Int?) {
    val cover = held.map { it.coverage }
    val first = Dial.firstStop(cover)
    val left = (first ?: 0) - now
    val rings = Dial.rings(cover, now)
    val places = Dial.places(rings.size)
    val cs = MaterialTheme.colorScheme
    var legendOpen by rememberSaveable { mutableStateOf(false) }
    Card(shape = RoundedCornerShape(28.dp), colors = CardDefaults.cardColors(containerColor = cs.primaryContainer, contentColor = cs.onPrimaryContainer)) {
        Column(Modifier.padding(18.dp), verticalArrangement = Arrangement.spacedBy(14.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                val big = when { first == null -> "—"; left <= 0 -> "0"; left >= Dial.DAY_MS -> "${left / Dial.DAY_MS} d"; else -> "${left / 3_600_000} h" }
                val small = when { first == null || left <= 0 -> ""; left >= Dial.DAY_MS -> "${left / 3_600_000 % 24} h"; else -> "${left / 60_000 % 60} min" }
                val description = if (rings.isEmpty()) "No orbits known on the X1" else
                    "Orbit coverage on a ${Format.left(cover.maxOf { it.spanMillis })} dial. " + rings.mapIndexed { i, r ->
                        "${places[i]}, ${r.kind.label}: until ${Format.until(r.stopMillis, now)}, ${Format.left(r.stopMillis - now)}${if (r.stopMillis > now) " left" else ""}"
                    }.joinToString(". ")
                DialView(rings, Dial.nowDeg(cover, now), big, small, description)
                Spacer(Modifier.width(14.dp))
                Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                    Text("ON THE X1", style = MaterialTheme.typography.labelMedium, color = cs.primary)
                    Text(Words.orbitsTitle(first, left, lastSync), style = MaterialTheme.typography.titleLarge)
                    Text(Words.orbitsText(first, left, lastSync, now), style = MaterialTheme.typography.bodyMedium)
                    if (lastSync > 0) Text("As of the last sync, ${whenText(lastSync, now)}", style = MaterialTheme.typography.bodySmall)
                }
            }
            if (rings.isNotEmpty()) Legend(rings, places, legendOpen, now) { legendOpen = !legendOpen }
            battery?.let { NowBlock(it, cold, now) }
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Chip(if (bonded) "Paired · $address" else "X1 · $address") // as the export names it (RUL-own_address_on_card)
                firmware?.let { Chip("Firmware $it") }
                if (seen > 0) Chip("Last seen ${Format.mid(seen, now)}")
                Words.wake(scan)?.let { Chip(it) } // the fallback wake (RUL-fallback_scan), shown when it is not running
                Words.watch(watchFails)?.let { Chip(it) }
            }
        }
    }
}

// The dial (RUL-app_dial_arc_per_file, RUL-app_dial_longest_outside, RUL-app_dial_past_faint): one ring per file, the longest outside; time runs counterclockwise, the top the latest stop; each
// ring solid for what is left, faint for what is used; a hand at now, a dashed mark at the top.
@Composable
private fun DialView(rings: List<Ring>, nowDeg: Float?, big: String, small: String, description: String) {
    val cs = MaterialTheme.colorScheme
    val ink = cs.onSurface
    Box(
        Modifier.size(128.dp).clip(CircleShape).background(cs.surface).clearAndSetSemantics { contentDescription = description },
        contentAlignment = Alignment.Center,
    ) {
        Canvas(Modifier.fillMaxSize()) {
            val u = size.minDimension / 120f // the mock-up's 120 units
            val c = Offset(size.width / 2, size.height / 2)
            rings.forEachIndexed { i, r ->
                val rad = (52f - 10f * i) * u
                val tl = Offset(c.x - rad, c.y - rad)
                val sz = Size(rad * 2, rad * 2)
                val col = ringColor(r.kind)
                if (r.leftSweep > 0f) drawArc(col, -90f + r.stopDeg, r.leftSweep, false, tl, sz, style = Stroke(7f * u))
                if (r.usedSweep > 0f) drawArc(col.copy(alpha = 0.28f), -90f + r.nowDeg, r.usedSweep, false, tl, sz, style = Stroke(7f * u))
            }
            drawLine(ink, Offset(c.x, 2f * u), Offset(c.x, 24f * u), strokeWidth = 1f * u, pathEffect = PathEffect.dashPathEffect(floatArrayOf(2f * u, 2f * u)))
            nowDeg?.let { d ->
                val a = Math.toRadians(d.toDouble())
                fun at(r: Float) = Offset(c.x + r * u * sin(a).toFloat(), c.y - r * u * cos(a).toFloat())
                drawLine(ink, at(24f), at(59f), strokeWidth = 1.5f * u)
            }
        }
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            DialText(big, 17.dp, 20.dp, FontWeight.Bold)
            if (small.isNotEmpty()) DialText(small, 12.dp, 14.dp, FontWeight.Normal)
        }
    }
}

// Sized in dp, whatever the phone's font size: the dial's hole does not grow with it. The two lines are 34 dp high in a hole
// 57 dp across; the same is read in full beside the dial and by a screen reader.
@Composable
private fun DialText(text: String, size: Dp, line: Dp, weight: FontWeight) = with(LocalDensity.current) {
    Text(text, fontSize = size.toSp(), lineHeight = line.toSp(), letterSpacing = 0.sp, fontWeight = weight, color = MaterialTheme.colorScheme.onSurface, maxLines = 1, softWrap = false)
}

// Three lines of colour and system; tapped, each ring by its place with its stop and time left, so no colour is
// needed to read it.
@Composable
private fun Legend(rings: List<Ring>, places: List<String>, open: Boolean, now: Long, onToggle: () -> Unit) {
    val cs = MaterialTheme.colorScheme
    Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(cs.surface)
            .clickable(role = Role.Button, onClickLabel = if (open) "Show the systems only" else "Show each ring's stop", onClick = onToggle)
            .padding(horizontal = 12.dp, vertical = 10.dp),
    ) {
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            rings.forEachIndexed { i, r ->
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.width(22.dp).height(6.dp).clip(RoundedCornerShape(3.dp)).background(ringColor(r.kind)))
                    Spacer(Modifier.width(8.dp))
                    val text = if (!open) AnnotatedString(r.kind.label) else buildAnnotatedString {
                        withStyle(SpanStyle(fontWeight = FontWeight.Bold)) { append("${places[i]} · ${r.kind.label}") }
                        append(" · until ${Format.until(r.stopMillis, now)} · ")
                        append(if (r.stopMillis > now) "${Format.left(r.stopMillis - now)} left" else "run out")
                    }
                    Text(text, style = MaterialTheme.typography.bodyMedium, color = cs.onSurface)
                }
            }
        }
        OpenSign(open)
    }
}

// What the X1 is doing now, as far as the app can tell (RUL-app_card_leads_with_now), in the X1's card: the percent and the hours left if it has
// been logging since its last push, counted down — or, after a push at the switch-off, off since then, nothing counted — or on the cable.
@Composable
private fun NowBlock(told: PushRecord, cold: Int?, now: Long) {
    val cs = MaterialTheme.colorScheme
    val b = told.battery ?: return
    val est = if (b.drainLearnt) "about " else "~"
    Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(cs.surface).padding(14.dp)) {
        CompositionLocalProvider(LocalContentColor provides cs.onSurface) {
            when (val n = Off.now(b, told.charge, told.atMillis, now, cold)) {
                is BatteryNow.Off -> {
                    Text("Off since ${whenText(n.sinceMillis, now)} at ${n.percent} %", fontSize = 22.sp, fontWeight = FontWeight.Bold)
                }
                is BatteryNow.OnCable -> {
                    Small("Now, ${hm(now)}")
                    Text(if (n.charging) "charging" else "charged", fontSize = 28.sp, fontWeight = FontWeight.Bold)
                    Small("on the cable at ${b.percentWords}, ${whenText(told.atMillis, now)}")
                }
                is BatteryNow.Left -> {
                    Small("Now, ${hm(now)}")
                    val inCold = n.coldWords()
                    // Two lines of one size, the one to go by in bold: the cold's when there is one, else the plain.
                    Text(if (n.hours < 1) "empty" else "~${n.percent} % · $est${n.hours} h left", fontSize = 20.sp, fontWeight = if (inCold == null) FontWeight.Bold else FontWeight.Normal)
                    inCold?.let { Text(it, fontSize = 20.sp, fontWeight = FontWeight.Bold) }
                    Small("until it switches off, if it has been logging since the last sync, ${whenText(told.atMillis, now)}" + if (cold == null) " · no forecast" else "")
                }
            }
        }
    }
}
