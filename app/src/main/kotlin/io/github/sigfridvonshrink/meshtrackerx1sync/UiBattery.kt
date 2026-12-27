// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale

// Red, and its words carry it all (colour alone tells nothing to everyone): the sign and "Charge the X1".
@Composable
internal fun BatteryWarning(text: String) {
    val cs = MaterialTheme.colorScheme
    Card(colors = CardDefaults.cardColors(containerColor = cs.errorContainer, contentColor = cs.onErrorContainer)) {
        Row(Modifier.fillMaxWidth().padding(16.dp), verticalAlignment = Alignment.CenterVertically) {
            Text("⚠", Modifier.clearAndSetSemantics {}, fontSize = 24.sp)
            Spacer(Modifier.width(12.dp))
            Text(text, style = MaterialTheme.typography.titleMedium)
        }
    }
}

// The battery card (RUL-app_chip_percent, RUL-app_card_small_figures, RUL-app_card_from_log_alone), the battery's record, changing only at a sync: the battery as the last
// push told it; the level where the charging stopped; small, from full, its line over time, the cycles, the charge lost a month while
// off. With no battery told yet (`told` null), the small part alone, from the log's table.
@Composable
internal fun BatteryCard(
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
internal fun ChargingWeek(w: ChargeWeek) {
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
