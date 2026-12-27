// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync
import android.text.format.DateFormat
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
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TimePicker
import androidx.compose.material3.rememberTimePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.time.ZoneId

// "Charge: nag when over 80 %" (RUL-app_nag_checkbox).
@Composable
internal fun NagCard(on: Boolean, offFor: String?, sendIt: Boolean, onChange: (Boolean) -> Unit) {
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
internal fun MorningCard(s: MorningSetting, waits: List<String>, now: Long, onChange: (MorningSetting) -> Unit) {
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
