// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.text.format.DateFormat
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.Checkbox
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.IconButton
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TimePicker
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.rememberTimePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale
import kotlin.math.cos
import kotlin.math.sin

// Following the phone's light or dark setting, in its Material You colours.
@Composable
fun AppTheme(content: @Composable () -> Unit) {
    val c = LocalContext.current
    MaterialTheme(colorScheme = if (isSystemInDarkTheme()) dynamicDarkColorScheme(c) else dynamicLightColorScheme(c), content = content)
}

// One line of the sync log: a push, or a charge at its unplugging.
private sealed class LogLine(val atMillis: Long) {
    class OfPush(val p: PushRecord) : LogLine(p.atMillis)
    class OfCharge(val r: ChargeRecord) : LogLine(r.unpluggedMillis)
}

// What the screen reads from files at each look.
private class Kept(store: Store) {
    val history = store.history()
    val charges = store.charges()
    val facts = store.facts
    val battery = store.lastBattery() // the X1's battery as last told
    val charge = store.lastCharge() // and its charge
}

// The actionable first (RUL-app_actionable_first, RUL-app_synclog_last, RUL-app_cards_before_pairing): the X1's card — or, with none paired, the pairing's — and what the app still needs of
// Android; the battery's warning, the charge nag, the morning start; then the battery card, the orbit files and the
// syncs, the last 7 days' charging, and the sync log last, as it grows. Until an X1 is paired: the pairing, the needs
// and the orbit files, and the battery card when a loaded log gave it something to say.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun Screen(
    tick: Int,
    store: Store,
    pairing: Pairing,
    access: Set<Need>, // what Android allows the app
    scan: String, // Scan.start's answer: "on", or why not; "" not known yet
    pairNote: String?, // what became of the last pairing tried
    morningOnX1: MorningSetting?, // the morning start the X1 has, while a change to it waits
    onPair: () -> Unit,
    onTypePin: () -> Unit,
    onUnpair: () -> Unit,
    onAllow: (Need) -> Unit,
    onSettings: () -> Unit,
    onDownload: () -> Unit,
    onExport: () -> Unit,
    onPickLogs: () -> Unit,
    onMorning: (MorningSetting) -> Unit,
    load: LoadState?, // the loading of a file of logs, while it goes on (RUL-load_preview)
    onLoad: () -> Unit,
    onLoadClosed: () -> Unit,
    says: Says?, // a line told at the foot of the screen
    onSaid: (Says) -> Unit,
    refresh: () -> Unit,
) = AppTheme {
    // Re-read every few seconds while open: a push or a download may land meanwhile, and "now" counts down.
    LaunchedEffect(Unit) { while (true) { delay(3_000); refresh() } }
    var menu by remember { mutableStateOf(false) }
    var howTo by rememberSaveable { mutableStateOf(false) }
    var askUnpair by rememberSaveable { mutableStateOf(false) }
    var logOpen by rememberSaveable { mutableStateOf(false) }
    val scroll = rememberLazyListState() // kept while the how-to is open
    if (howTo) {
        HowToScreen { howTo = false }
        return@AppTheme
    }
    LoadDialog(load, onLoad, onLoadClosed)
    if (askUnpair) UnpairDialog(onUnpair = { askUnpair = false; onUnpair() }, onClose = { askUnpair = false })
    val bar = remember { SnackbarHostState() }
    LaunchedEffect(says) {
        if (says != null) {
            bar.showSnackbar(says.text, duration = if (says.lasting) SnackbarDuration.Indefinite else SnackbarDuration.Long)
            onSaid(says)
        }
    }
    val paired = pairing == Pairing.PAIRED || pairing == Pairing.UNKNOWN
    val now = tick.let { System.currentTimeMillis() } // read again at every tick
    // Read once at the start, so that the first look is whole; then away from the main thread.
    val kept by produceState(remember { Kept(store) }, tick) { value = withContext(Dispatchers.IO) { Kept(store) } }
    val (history, charges, facts) = Triple(kept.history, kept.charges, kept.facts)
    val battery = kept.battery
    val charge = kept.charge
    val held = remember(tick) { store.held }
    val morning = remember(tick) { store.morning }
    val lastOkPush = remember(tick) { store.lastOkPushMillis }
    val morningTaken = remember(tick) { store.morningTakenMillis }
    val nagOn = remember(tick) { store.nagOn }
    val nagChanged = remember(tick) { store.nagChangedMillis }
    val cyclesSince = remember(tick) { store.cyclesSinceMillis }
    val table = remember(tick, kept) { TableWords.lines(facts.table, store.x1Table, store.givenTables, store.loaded) + listOfNotNull(CurveWords.line(facts, store.x1Curve)) }
    val cold = Cold.lowest(remember(tick) { store.forecast }, now) // the lowest forecast of the next 12 h (RUL-cold_lowest_next_12_h)

    Scaffold(
        snackbarHost = { SnackbarHost(bar) },
        topBar = {
            TopAppBar(
                title = { Text("MeshTracker X1 Sync") },
                actions = {
                    IconButton(onClick = { menu = true }, modifier = Modifier.semantics { contentDescription = "More" }) {
                        Text("⋮", fontSize = 22.sp)
                    }
                    DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                        DropdownMenuItem(text = { Text("Download orbits now") }, onClick = { menu = false; onDownload() })
                        DropdownMenuItem(text = { Text("Export all battery logs") }, onClick = { menu = false; onExport() })
                        DropdownMenuItem(text = { Text("Load battery logs") }, onClick = { menu = false; onPickLogs() })
                        DropdownMenuItem(text = { Text("How to") }, onClick = { menu = false; howTo = true })
                        if (pairing != Pairing.NONE) DropdownMenuItem(text = { Text("Unpair the X1") }, onClick = { menu = false; askUnpair = true })
                    }
                },
            )
        },
    ) { pad ->
        LazyColumn(
            state = scroll,
            contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = pad.calculateTopPadding() + 8.dp, bottom = pad.calculateBottomPadding() + 24.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            // Keyed where a card keeps something open: a card that comes or goes above it leaves it open.
            item(key = "x1") {
                when (pairing) {
                    Pairing.NONE -> PairCard(pairNote, onPair)
                    Pairing.UNFINISHED -> UnfinishedCard(pairNote, onTypePin, onUnpair)
                    else -> Hero(held, store.address, pairing == Pairing.PAIRED, store.lastSeenMillis, lastOkPush, now, scan, store.watchFails, store.firmware, battery, cold)
                }
            }
            if (!access.containsAll(Need.entries)) item(key = "set-up") { SetUpCard(access, onAllow, onSettings) }
            if (paired) battery?.let { r -> X1Battery.warning(r.battery!!, r.charge, r.atMillis, now, cold)?.let { item { BatteryWarning(it) } } }
            if (paired) item {
                // Unticked after the X1 passed 80 % on the cable, with no push since: no window comes soon (RUL-app_nag_double_click_to_send).
                val b = battery?.battery
                val past80 = b != null && b.charging && (b.percent >= Charge.NAG_PERCENT ||
                    charge?.charge?.cause == X1Charge.CAUSE_AT_80 || charge?.charge?.cause == X1Charge.CAUSE_ASK)
                NagCard(nagOn, Words.nagOff(nagOn, b?.plugged == true), !nagOn && past80 && nagChanged > (charge?.atMillis ?: 0)) { store.setNag(it, System.currentTimeMillis()); refresh() }
            }
            if (paired) item(key = "morning") {
                MorningCard(morning, Words.morningWaits(morning, morningOnX1, morningTaken, now, ZoneId.systemDefault()), now, onMorning)
            }
            // With nothing told yet but a log loaded (RUL-load_facts_from_log_alone), what the log gave.
            item { OrbitFiles(store, now) }
            if ((paired && battery != null) || (battery == null && facts.table != null)) item(key = "battery") {
                BatteryCard(battery, charges.lastOrNull(), facts, charge?.charge, cyclesSince, table, now)
            }
            if (paired) history.firstOrNull()?.let { last ->
                item { Heading("Last sync", Modifier.padding(start = 8.dp, top = 8.dp)) }
                item { LastPush(last, now) }
            }
            if (paired) item { Heading("Last 7 days", Modifier.padding(start = 8.dp, top = 8.dp)) }
            if (paired) item { Week(history, now) }
            if (paired) item { ChargingWeek(Charge.week(charges, now)) }
            val lines = (history.map { LogLine.OfPush(it) } + charges.map { LogLine.OfCharge(it) })
                .filter { now - it.atMillis < Store.WEEK_MS }.sortedByDescending { it.atMillis }
            if (paired && lines.isNotEmpty()) item(key = "log") { SyncLog(lines, logOpen, now) { logOpen = !logOpen } }
        }
    }
}

@Composable
private fun Heading(text: String, modifier: Modifier = Modifier) =
    Text(text, modifier, style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.primary)

// Okabe–Ito, by system: told apart without the colour by the legend's places.
private fun ringColor(k: Kind) = when (k) {
    Kind.GAL -> Color(0xFF0072B2)
    Kind.GR -> Color(0xFFD55E00)
    Kind.BDS -> Color(0xFF009E73)
}

private fun hm(atMillis: Long, zone: ZoneId = ZoneId.systemDefault()) =
    Instant.ofEpochMilli(atMillis).atZone(zone).format(DateTimeFormatter.ofPattern("HH:mm"))

// "21:34" today, else "yesterday 21:34", "Mon 21:34", "3 Dec 21:34".
private fun whenText(atMillis: Long, now: Long): String {
    val zone = ZoneId.systemDefault()
    val same = Instant.ofEpochMilli(atMillis).atZone(zone).toLocalDate() == Instant.ofEpochMilli(now).atZone(zone).toLocalDate()
    return if (same) hm(atMillis) else Format.mid(atMillis, now)
}

@Composable
private fun Hero(held: List<HeldFile>, address: String, bonded: Boolean, seen: Long, lastSync: Long, now: Long, scan: String, watchFails: Int, firmware: String?, battery: PushRecord?, cold: Int?) {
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

// The cue that a card opens at a tap, and whether it is open.
@Composable
private fun OpenSign(open: Boolean) = Text(
    if (open) "▴" else "▾", Modifier.clearAndSetSemantics { contentDescription = if (open) "opened" else "closed" },
    fontSize = 18.sp, color = MaterialTheme.colorScheme.onSurfaceVariant,
)

// Red, and its words carry it all (colour alone tells nothing to everyone): the sign and "Charge the X1".
@Composable
private fun BatteryWarning(text: String) {
    val cs = MaterialTheme.colorScheme
    Card(colors = CardDefaults.cardColors(containerColor = cs.errorContainer, contentColor = cs.onErrorContainer)) {
        Row(Modifier.fillMaxWidth().padding(16.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("⚠", Modifier.clearAndSetSemantics {}, fontSize = 24.sp)
            Spacer(Modifier.width(12.dp))
            Text(text, style = MaterialTheme.typography.titleMedium)
        }
    }
}

@Composable
private fun Chip(text: String) = Text(
    text,
    Modifier.clip(RoundedCornerShape(8.dp)).background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f)).padding(horizontal = 12.dp, vertical = 6.dp),
    style = MaterialTheme.typography.labelLarge,
)

// A checkbox and its words, the whole line its target.
@Composable
private fun CheckLine(checked: Boolean, label: AnnotatedString, onChange: (Boolean) -> Unit) = Row(
    Modifier.fillMaxWidth().heightIn(min = 48.dp).toggleable(value = checked, role = Role.Checkbox, onValueChange = onChange),
    verticalAlignment = Alignment.CenterVertically,
) {
    Checkbox(checked = checked, onCheckedChange = null)
    Spacer(Modifier.width(12.dp))
    Text(label, style = MaterialTheme.typography.bodyLarge)
}

private fun emphasised(before: String, bold: String, after: String) = buildAnnotatedString {
    append(before)
    withStyle(SpanStyle(fontWeight = FontWeight.Bold)) { append(bold) }
    append(after)
}

// "Charge: nag when over 80 %" (RUL-app_nag_checkbox).
@Composable
private fun NagCard(on: Boolean, offFor: String?, sendIt: Boolean, onChange: (Boolean) -> Unit) {
    val cs = MaterialTheme.colorScheme
    Card(colors = CardDefaults.cardColors(containerColor = cs.surfaceContainer)) {
        Column(Modifier.padding(horizontal = 16.dp, vertical = 8.dp)) {
            CheckLine(on, emphasised("Charge: ", "nag", " when over 80 %"), onChange)
            offFor?.let { Text(it, Modifier.padding(start = 36.dp, bottom = 8.dp), style = MaterialTheme.typography.bodyMedium, color = cs.onSurfaceVariant) }
            if (sendIt) Text(
                "Double-click the X1 to send it", Modifier.padding(start = 36.dp, bottom = 8.dp),
                style = MaterialTheme.typography.bodyMedium, color = cs.onSurfaceVariant,
            )
        }
    }
}

// The X1 switches itself on at a time each morning for the next N days and syncs then (RUL-app_morning_checkbox, RUL-app_morning_days, RUL-app_morning_unticked_line). Unticked: the
// checkbox's line only, and under it what a change waits for (Words.morningWaits): the X1 has the setting once a push that
// worked started after it changed.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun MorningCard(s: MorningSetting, waits: List<String>, now: Long, onChange: (MorningSetting) -> Unit) {
    val cs = MaterialTheme.colorScheme
    val zone = ZoneId.systemDefault()
    val n = Morning.remaining(s, now, zone)
    val on = n >= 1 // a schedule whose last start has passed reads as off
    var picking by rememberSaveable { mutableStateOf(false) }
    Card(colors = CardDefaults.cardColors(containerColor = cs.surfaceContainer)) {
        Column(Modifier.padding(horizontal = 16.dp, vertical = 8.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            CheckLine(on, emphasised("Morning start: ", "switch on", " and sync")) { want ->
                val t = System.currentTimeMillis()
                onChange(if (want) Morning.switchOn(s, t, zone) else Morning.switchOff(s, t))
            }
            if (on) Column(Modifier.padding(start = 36.dp, bottom = 8.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                // One box a line, each the card's width: with the phone's text large, nothing beside the buttons is cut.
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Column(
                        Modifier.fillMaxWidth().heightIn(min = 64.dp).clip(RoundedCornerShape(16.dp)).background(cs.surface)
                            .clickable(onClickLabel = "Change the start time") { picking = true }.padding(horizontal = 16.dp, vertical = 8.dp),
                        verticalArrangement = Arrangement.Center,
                    ) {
                        Text("Start at", fontSize = 12.sp, color = cs.onSurfaceVariant)
                        Text(Format.ofMinute(s.startMinute), fontSize = 28.sp, maxLines = 1, softWrap = false)
                    }
                    Row(
                        Modifier.fillMaxWidth().heightIn(min = 64.dp).clip(RoundedCornerShape(16.dp)).background(cs.surface)
                            .padding(start = 16.dp, end = 10.dp, top = 8.dp, bottom = 8.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Column(Modifier.weight(1f)) {
                            Text("For the next", fontSize = 12.sp, color = cs.onSurfaceVariant)
                            Text(if (n == 1) "1 day" else "$n days", fontSize = 28.sp)
                        }
                        Step("−", "One day less", n > Morning.MIN_DAYS) { onChange(Morning.withDays(s, n - 1, System.currentTimeMillis(), zone)) }
                        Spacer(Modifier.width(8.dp))
                        Step("+", "One day more", n < Morning.MAX_DAYS) { onChange(Morning.withDays(s, n + 1, System.currentTimeMillis(), zone)) }
                    }
                }
                Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
                    val next = Morning.next(s.startMinute, now, zone).toInstant().toEpochMilli()
                    val last = Morning.lastStart(s, zone).toInstant().toEpochMilli()
                    Text(
                        buildAnnotatedString {
                            append("Next: ")
                            withStyle(SpanStyle(fontWeight = FontWeight.Medium)) { append(Format.start(next, now, weekday = true, zone)) }
                        },
                        style = MaterialTheme.typography.bodyMedium,
                    )
                    Text("Last: ${Format.start(last, now, weekday = false, zone)} · follows the phone's time zone", style = MaterialTheme.typography.bodyMedium, color = cs.onSurfaceVariant)
                }
            }
            if (waits.isNotEmpty()) Column(Modifier.padding(start = 36.dp, bottom = 8.dp)) {
                waits.forEach { Text(it, style = MaterialTheme.typography.bodyMedium, color = cs.onSurfaceVariant) }
            }
        }
    }
    if (picking) {
        val state = rememberTimePickerState(s.startMinute / 60, s.startMinute % 60, DateFormat.is24HourFormat(LocalContext.current))
        AlertDialog(
            onDismissRequest = { picking = false },
            title = { Text("Start at") },
            text = { TimePicker(state) },
            confirmButton = {
                TextButton(onClick = {
                    picking = false
                    onChange(Morning.withMinute(s, state.hour * 60 + state.minute, System.currentTimeMillis(), zone))
                }) { Text("OK") }
            },
            dismissButton = { TextButton(onClick = { picking = false }) { Text("Cancel") } },
        )
    }
}

// A 44 dp outlined round button with a sign in it; read out by its description.
@Composable
private fun Step(sign: String, description: String, enabled: Boolean, onClick: () -> Unit) {
    val cs = MaterialTheme.colorScheme
    Box(
        Modifier.size(44.dp).clip(CircleShape).border(1.dp, if (enabled) cs.outline else cs.outline.copy(alpha = 0.38f), CircleShape)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick).semantics { contentDescription = description },
        contentAlignment = Alignment.Center,
    ) {
        Text(sign, Modifier.clearAndSetSemantics {}, fontSize = 20.sp, color = if (enabled) cs.onSurface else cs.onSurface.copy(alpha = 0.38f))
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

// The battery card (RUL-app_chip_percent, RUL-app_card_small_figures, RUL-app_card_from_log_alone), the battery's record, changing only at a sync: the battery as the last
// push told it; the level where the charging stopped; small, from full, its line over time, the cycles, the charge lost a month while
// off. With no battery told yet (`told` null), the small part alone, from the log's table.
@Composable
private fun BatteryCard(
    told: PushRecord?, last: ChargeRecord?, facts: BatteryFacts, charge: X1Charge?, cyclesSince: Long,
    table: List<String>, now: Long,
) {
    val cs = MaterialTheme.colorScheme
    val zone = ZoneId.systemDefault()
    val b = told?.battery
    val drainHundredths = b?.drainHundredths ?: facts.table?.curve?.drainHundredths ?: X1Battery.DRAIN_DEFAULT
    val est = if (b?.drainLearnt ?: (facts.table?.estimated == false)) "about " else "~"
    Card(colors = CardDefaults.cardColors(containerColor = cs.surfaceContainer)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("Battery", style = MaterialTheme.typography.titleMedium)
            if (told != null && b != null) Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp)).background(cs.surface).padding(14.dp)) {
                Small("At the last sync")
                Text(X1Battery.chip(b, told.atMillis, now), fontSize = 17.sp, fontWeight = FontWeight.SemiBold)
                last?.let { r ->
                    HorizontalDivider(Modifier.padding(vertical = 10.dp))
                    Text(
                        "Unplugged ${whenText(r.unpluggedMillis, now)} at ${if (r.endEstimate) "~" else ""}${r.end} % · ${Hours.words(Hours.of(r.end, b.drainHundredths), est)} then",
                        fontSize = 15.sp, fontWeight = FontWeight.SemiBold,
                    )
                }
            }
            val today = Instant.ofEpochMilli(now).atZone(zone).toLocalDate().toEpochDay()
            val drain = "%.2f".format(Locale.ROOT, drainHundredths / 100.0)
            Small(
                if (facts.table != null) {
                    val day = Format.localDay(facts.table.lastUtc, zone) // the day here, as "today" is: not the UTC day
                    val measured = day.toEpochDay()
                    val on = day.format(DateTimeFormatter.ofPattern("d MMM yyyy", Locale.getDefault()))
                    "From full: $est${Hours.fromFull(drainHundredths)} h · drain $drain %/h, last measured " + if (facts.table.lastUtc == 0L) "on a date not known" else "on $on — ${Charge.age(measured, today)}. A day's logging at home before a trip refreshes it"
                } else "From full: ~${Hours.fromFull(drainHundredths)} h · drain $drain %/h, an estimate until the battery log has measured enough",
            )
            table.forEach { Small(it) }
            if (facts.days.size >= 2) DrainChart(facts.days)
            charge?.let { c ->
                val since = if (cyclesSince > 0) " since " + Instant.ofEpochMilli(cyclesSince).atZone(zone).format(DateTimeFormatter.ofPattern("d MMM yyyy", Locale.getDefault())) else ""
                Small("%.1f cycles".format(Locale.ROOT, c.cyclesHundredths / 100.0) + since)
            }
            Off.perMonth(facts.off)?.let { m -> Small(Off.words(m, facts.off.days, facts.off.times)) }
        }
    }
}

// The hours from full, one value a day the drain was learnt.
@Composable
private fun DrainChart(days: List<DrainDay>) {
    val cs = MaterialTheme.colorScheme
    val hours = days.map { Hours.fromFull(it.drainHundredths) }
    val first = LocalDate.ofEpochDay(days.first().epochDay).format(DateTimeFormatter.ofPattern("MMM yyyy", Locale.getDefault()))
    val line = cs.primary
    Column(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(cs.surface)
            .clearAndSetSemantics { contentDescription = "Logging hours from full, per learnt day since $first: from ${hours.first()} to ${hours.last()} hours" },
    ) {
        // The line keeps its height; the words under it take what the phone's font size asks for.
        Canvas(Modifier.fillMaxWidth().padding(start = 8.dp, end = 8.dp, top = 8.dp).height(26.dp)) {
            val x0 = days.first().epochDay
            val xs = (days.last().epochDay - x0).coerceAtLeast(1).toFloat()
            val (lo, hi) = Format.chartRange(hours)
            val hs = (hi - lo).coerceAtLeast(1f)
            val p = Path()
            days.forEachIndexed { i, d ->
                val o = Offset((d.epochDay - x0) / xs * size.width, size.height - (hours[i] - lo) / hs * size.height)
                if (i == 0) p.moveTo(o.x, o.y) else p.lineTo(o.x, o.y)
            }
            drawPath(p, line, style = Stroke(2.5.dp.toPx()))
        }
        Row(Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 4.dp)) {
            Small("from full · $first · ${hours.first()} h", Modifier.weight(1f))
            Small("${hours.last()} h")
        }
    }
}

// The last 7 days' charging (RUL-app_week_charging_card): the fixed before the long.
@Composable
private fun ChargingWeek(w: ChargeWeek) {
    val cs = MaterialTheme.colorScheme
    val cells = listOf(
        "Charges" to "${w.charges} · +${"%.1f".format(Locale.ROOT, w.cycles)} cycles",
        "Median rate" to (w.medianMinutesPerPercent?.let { "%.1f min/%%".format(Locale.ROOT, it) } ?: "—"),
        "Unplugged at" to w.endWords,
        "Past 80 %" to w.past80Words,
    )
    Card(colors = CardDefaults.cardColors(containerColor = cs.surfaceContainer)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Charging, last 7 days", style = MaterialTheme.typography.titleMedium)
            cells.chunked(2).forEach { row ->
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    row.forEach { (k, v) ->
                        Column(Modifier.weight(1f).clip(RoundedCornerShape(12.dp)).background(cs.surface).padding(horizontal = 12.dp, vertical = 10.dp)) {
                            Small(k)
                            Text(v, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                        }
                    }
                }
            }
        }
    }
}

// What opened a push's window, as the log reads it: the X1's cause when it told one, else what woke the phone.
private fun causeText(p: PushRecord): String? = when (p.charge?.cause) {
    X1Charge.CAUSE_BUTTON -> "double-click or switch-on"
    X1Charge.CAUSE_MORNING -> "at the morning start"
    X1Charge.CAUSE_PLUG -> "at the plug"
    X1Charge.CAUSE_UNPLUG -> "at the unplugging"
    X1Charge.CAUSE_AT_80 -> "at 80 %"
    X1Charge.CAUSE_ASK -> "asked past 80 %"
    X1Charge.CAUSE_SWITCH_OFF -> "at the switch-off"
    X1Charge.CAUSE_FULL -> "at full"
    else -> byText(p.by)
}

// What started a push, as the log reads it; null when not kept.
private fun byText(by: String) = when (by) {
    "" -> null
    PushService.BY_OPEN_APP -> "found by the open app"
    PushService.BY_PAIRING -> "after pairing"
    PushService.BY_MORNING -> "at the morning start"
    PushService.BY_WINDOW_AFTER -> "right after the one before"
    else -> null // Android or the scan: of no use to the reader
}

@Composable
private fun InfoCard(title: String, body: String, action: (@Composable () -> Unit)? = null) {
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainer)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Text(title, style = MaterialTheme.typography.titleMedium)
            Text(body, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
            action?.invoke()
        }
    }
}

// The last pairing's outcome, in words, over the button that tries again.
@Composable
private fun Note(text: String?) {
    if (text != null) Text(text, Modifier.padding(top = 4.dp), style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Bold)
}

@Composable
private fun PairCard(note: String?, onPair: () -> Unit) = InfoCard(
    "Pair the X1",
    "1. Plug the X1 into a computer and switch it on.\n" +
        "2. Read its PIN: the six digits in the name of the X1_PIN file on its USB drive. It is new at every start " +
        "and after every pairing tried.\n" +
        "3. Double-click the X1 (it shows itself for 60 s), tap Pair here and choose it; type the PIN when Android asks.",
) {
    Note(note)
    Button(onClick = onPair, modifier = Modifier.padding(top = 8.dp)) { Text("Pair") }
}

// Associated, but not bonded: the PIN refused or never typed, or the bond removed in Android's own settings (RUL-app_pairing_not_finished, RUL-app_pairing_type_or_restart).
@Composable
private fun UnfinishedCard(note: String?, onTypePin: () -> Unit, onStartOver: () -> Unit) = InfoCard(
    "The pairing is not finished",
    "The app does not sync until the PIN is typed. It is the six digits in the name of the X1_PIN_… file on the X1's drive. Every try changes it: read it again.\n" +
        "Double-click the X1 on its cable first, then tap Type the PIN. Android asks for it in a window or a notification.",
) {
    Note(note)
    FlowRow(Modifier.padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Button(onClick = onTypePin) { Text("Type the PIN") }
        TextButton(onClick = onStartOver) { Text("Start over") }
    }
}

@Composable
private fun UnpairDialog(onUnpair: () -> Unit, onClose: () -> Unit) = AlertDialog(
    onDismissRequest = onClose,
    title = { Text("Unpair the X1?") },
    text = {
        Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text("The app forgets which orbits the X1 holds, when it was last seen and synced, and which battery table and charging curve it uses. The pairing goes from the phone's Bluetooth settings too.")
            Text("The battery log, the charges and the sync log stay on the phone: the same X1 paired again finds them.")
            Text("Pairing again takes the X1's cable, a computer and a new PIN.")
        }
    },
    confirmButton = { TextButton(onClick = onUnpair) { Text("Unpair") } },
    dismissButton = { TextButton(onClick = onClose) { Text("Cancel") } },
)

// What the app needs of Android, while any of it is missing: each with its state in words. Android stops showing a request
// refused twice, so the app's settings page is always offered beside it.
@Composable
private fun SetUpCard(access: Set<Need>, onAllow: (Need) -> Unit, onSettings: () -> Unit) {
    val cs = MaterialTheme.colorScheme
    Card(colors = CardDefaults.cardColors(containerColor = cs.surfaceContainer)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("Set-up", style = MaterialTheme.typography.titleMedium)
            Need.entries.forEach { n ->
                val allowed = n in access
                Column {
                    Text(
                        buildAnnotatedString {
                            withStyle(SpanStyle(fontWeight = FontWeight.Bold)) { append(n.title) }
                            append(" · ${Words.state(allowed)}")
                        },
                        style = MaterialTheme.typography.bodyMedium,
                    )
                    if (!allowed) {
                        Text(n.why, style = MaterialTheme.typography.bodyMedium, color = cs.onSurfaceVariant)
                        // Android takes the request for all the time only once the approximate one is allowed.
                        if (n == Need.PLACE_ALWAYS && Need.PLACE !in access) Small("After the approximate location")
                        else FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            TextButton(onClick = { onAllow(n) }) { Text("Allow") }
                            TextButton(onClick = onSettings) { Text("Open settings") }
                        }
                    }
                }
            }
        }
    }
}

// The orbit files on the phone: when last looked at on MediaTek's server, and when the newest was downloaded (RUL-app_files_last_checked, RUL-app_files_downloaded, RUL-app_files_look_failed).
@Composable
private fun OrbitFiles(store: Store, now: Long) {
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainer)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Orbit files on the phone", style = MaterialTheme.typography.titleMedium)
            Line("Last checked", if (store.checkedMillis > 0) Format.ago(store.checkedMillis, now) else "not yet")
            Line("Downloaded", if (store.downloadedMillis > 0) Format.ago(store.downloadedMillis, now) else "not yet")
            store.downloadProblem?.let { Line("Last attempt", Words.lastAttempt(it, store.attemptedMillis.takeIf { t -> t > 0 }?.let { t -> whenText(t, now) })) }
        }
    }
}

@Composable
private fun Small(text: String, modifier: Modifier = Modifier) =
    Text(text, modifier, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)

@Composable
private fun Line(k: String, v: String) = Row(Modifier.fillMaxWidth()) {
    Text(k, Modifier.width(120.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
    Text(v, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
}

private val BAD = Color(0xFF9A4600) // orange, not red: blue against orange reads better than green against red

@Composable
private fun LastPush(p: PushRecord, now: Long) {
    val cs = MaterialTheme.colorScheme
    Card(colors = CardDefaults.cardColors(containerColor = cs.surfaceContainer)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(40.dp).clip(CircleShape).background(if (p.ok) MaterialTheme.colorScheme.primary else BAD), contentAlignment = Alignment.Center) {
                    Text(if (p.ok) "✓" else "!", color = if (p.ok) cs.onPrimary else Color.White, fontSize = 20.sp, fontWeight = FontWeight.Bold)
                }
                Spacer(Modifier.width(12.dp))
                Column {
                    Text("${Format.ago(p.atMillis, now)} · ${p.detail}", style = MaterialTheme.typography.titleMedium)
                    Small(
                        (if (p.bytes > 0) "${p.files.size} file${if (p.files.size == 1) "" else "s"}, ${Format.size(p.bytes.toLong())} in ${Format.seconds(p.durationMillis)}" else "in ${Format.seconds(p.durationMillis)}") +
                            (causeText(p)?.let { " · $it" } ?: ""),
                    )
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Tile("Time", Words.time(p), Modifier.weight(1f))
                Tile("Place", Words.place(p), Modifier.weight(1f))
                Tile("Files", Words.files(p), Modifier.weight(1f))
            }
        }
    }
}

@Composable
private fun Tile(k: String, v: String, modifier: Modifier) = Column(
    modifier.clip(RoundedCornerShape(12.dp)).background(MaterialTheme.colorScheme.surfaceContainerHigh).padding(horizontal = 12.dp, vertical = 10.dp),
) {
    Small(k)
    Text(v, style = MaterialTheme.typography.titleSmall)
}

@Composable
private fun Week(history: List<PushRecord>, now: Long) {
    val week = history.filter { now - it.atMillis < Store.WEEK_MS }
    val ok = week.filter { it.ok }
    val median = ok.map { it.durationMillis }.sorted().let { if (it.isEmpty()) null else it[it.size / 2] }
    val cells = listOf(
        "${week.size}" to if (week.size == 1) "sync" else "syncs",
        "${week.size - ok.size}" to "failed",
        Format.size(week.sumOf { it.bytes.toLong() }) to "sent",
        (median?.let { Format.seconds(it) } ?: "—") to "median",
    )
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        cells.chunked(2).forEach { row ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                row.forEach { (v, k) ->
                    Card(Modifier.weight(1f), colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainer)) {
                        Column(Modifier.padding(12.dp)) { Text(v, style = MaterialTheme.typography.headlineSmall); Small(k) }
                    }
                }
            }
        }
    }
}

private const val LOG_SHORT = 3 // the sync log's lines shown until its title is tapped

// The sync log, last: its last 3 lines, opening by a tap on its title to every line of the last 7 days under day
// headings.
@Composable
private fun SyncLog(lines: List<LogLine>, open: Boolean, now: Long, onToggle: () -> Unit) {
    val cs = MaterialTheme.colorScheme
    Card(colors = CardDefaults.cardColors(containerColor = cs.surfaceContainer)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(
                Modifier.fillMaxWidth().heightIn(min = 44.dp)
                    .clickable(role = Role.Button, onClickLabel = if (open) "Show the last $LOG_SHORT only" else "Show the last 7 days", onClick = onToggle),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("Sync log", Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
                if (open || lines.size > LOG_SHORT) OpenSign(open)
            }
            if (!open) lines.take(LOG_SHORT).forEach { LogRow(it, whenText(it.atMillis, now)) }
            else lines.groupBy { Format.dayHeading(it.atMillis, now) }.forEach { (day, rows) ->
                Text(day, Modifier.padding(top = 6.dp), style = MaterialTheme.typography.labelLarge, color = cs.onSurfaceVariant)
                rows.forEach { LogRow(it, hm(it.atMillis)) }
            }
        }
    }
}

// A line, told apart by its sign as well as its colour (colour alone tells nothing to everyone): ✓ files taken, ! failed, an
// empty ring up to date, ⚡ a charge.
@Composable
private fun LogRow(l: LogLine, time: String) {
    val cs = MaterialTheme.colorScheme
    Row(
        Modifier.fillMaxWidth().clip(RoundedCornerShape(12.dp)).background(cs.surface).padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        when (l) {
            is LogLine.OfCharge -> {
                Column(Modifier.weight(1f)) {
                    Text(Charge.logTitle(l.r, time), style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
                    Small(Charge.summary(l.r, withRate = true))
                }
            }
            is LogLine.OfPush -> {
                val p = l.p
                val mark = when { !p.ok -> "!"; p.files.isEmpty() -> ""; else -> "✓" }
                val fill = when { !p.ok -> BAD; p.files.isEmpty() -> Color.Transparent; else -> cs.primary }
                Box(
                    Modifier.size(20.dp).clip(CircleShape).background(fill).border(2.dp, if (p.files.isEmpty() && p.ok) cs.outline else fill, CircleShape),
                    contentAlignment = Alignment.Center,
                ) { if (mark.isNotEmpty()) Text(mark, color = if (p.ok) cs.onPrimary else Color.White, fontSize = 12.sp, fontWeight = FontWeight.Bold) }
                Spacer(Modifier.width(12.dp))
                Column(Modifier.weight(1f)) {
                    val title = listOfNotNull(time, causeText(p), p.battery?.percentWords).joinToString(" · ")
                    Text(title, style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
                    val eta = p.charge?.takeIf { it.cause == X1Charge.CAUSE_PLUG }?.let { c ->
                        Charge.etaMillis(Charge.plugMillis(c, p.atMillis), c.before, c.rateSeconds)?.let { "80 % expected ${hm(it)}" }
                    }
                    Small(listOfNotNull(if (p.ok) p.detail else "failed: ${p.detail}", Format.seconds(p.durationMillis), eta).joinToString(" · "))
                }
            }
        }
    }
}
