// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import java.time.ZoneId

// Following the phone's light or dark setting, in its Material You colours.
@Composable
fun AppTheme(content: @Composable () -> Unit) {
    val c = LocalContext.current
    MaterialTheme(colorScheme = if (isSystemInDarkTheme()) dynamicDarkColorScheme(c) else dynamicLightColorScheme(c), content = content)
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
