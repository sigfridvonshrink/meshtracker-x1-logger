// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

// One line of the sync log: a push, or a charge at its unplugging.
internal sealed class LogLine(val atMillis: Long) {
    class OfPush(val p: PushRecord) : LogLine(p.atMillis)
    class OfCharge(val r: ChargeRecord) : LogLine(r.unpluggedMillis)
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

// The orbit files on the phone: when last looked at on MediaTek's server, and when the newest was downloaded (RUL-app_files_last_checked, RUL-app_files_downloaded, RUL-app_files_look_failed).
@Composable
internal fun OrbitFiles(store: Store, now: Long) {
    Card(colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainer)) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Text("Orbit files on the phone", style = MaterialTheme.typography.titleMedium)
            Line("Last checked", if (store.checkedMillis > 0) Format.ago(store.checkedMillis, now) else "not yet")
            Line("Downloaded", if (store.downloadedMillis > 0) Format.ago(store.downloadedMillis, now) else "not yet")
            store.downloadProblem?.let { Line("Last attempt", Words.lastAttempt(it, store.attemptedMillis.takeIf { t -> t > 0 }?.let { t -> whenText(t, now) })) }
        }
    }
}

private val BAD = Color(0xFF9A4600) // orange, not red: blue against orange reads better than green against red

@Composable
internal fun LastPush(p: PushRecord, now: Long) {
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
internal fun Week(history: List<PushRecord>, now: Long) {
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
internal fun SyncLog(lines: List<LogLine>, open: Boolean, now: Long, onToggle: () -> Unit) {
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
