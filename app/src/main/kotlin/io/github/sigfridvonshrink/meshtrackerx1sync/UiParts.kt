// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.Checkbox
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter

@Composable
internal fun Heading(text: String, modifier: Modifier = Modifier) =
    Text(text, modifier, style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.primary)

internal fun hm(atMillis: Long, zone: ZoneId = ZoneId.systemDefault()) =
    Instant.ofEpochMilli(atMillis).atZone(zone).format(DateTimeFormatter.ofPattern("HH:mm"))

// "21:34" today, else "yesterday 21:34", "Mon 21:34", "3 Dec 21:34".
internal fun whenText(atMillis: Long, now: Long): String {
    val zone = ZoneId.systemDefault()
    val same = Instant.ofEpochMilli(atMillis).atZone(zone).toLocalDate() == Instant.ofEpochMilli(now).atZone(zone).toLocalDate()
    return if (same) hm(atMillis) else Format.mid(atMillis, now)
}

// The cue that a card opens at a tap, and whether it is open.
@Composable
internal fun OpenSign(open: Boolean) = Text(
    if (open) "▴" else "▾", Modifier.clearAndSetSemantics { contentDescription = if (open) "opened" else "closed" },
    fontSize = 18.sp, color = MaterialTheme.colorScheme.onSurfaceVariant,
)

@Composable
internal fun Chip(text: String) = Text(
    text,
    Modifier.clip(RoundedCornerShape(8.dp)).background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f)).padding(horizontal = 12.dp, vertical = 6.dp),
    style = MaterialTheme.typography.labelLarge,
)

// A checkbox and its words, the whole line its target.
@Composable
internal fun CheckLine(checked: Boolean, label: AnnotatedString, onChange: (Boolean) -> Unit) = Row(
    Modifier.fillMaxWidth().heightIn(min = 48.dp).toggleable(value = checked, role = Role.Checkbox, onValueChange = onChange),
    verticalAlignment = Alignment.CenterVertically,
) {
    Checkbox(checked = checked, onCheckedChange = null)
    Spacer(Modifier.width(12.dp))
    Text(label, style = MaterialTheme.typography.bodyLarge)
}

internal fun emphasised(before: String, bold: String, after: String) = buildAnnotatedString {
    append(before)
    withStyle(SpanStyle(fontWeight = FontWeight.Bold)) { append(bold) }
    append(after)
}

@Composable
internal fun InfoCard(title: String, body: String, action: (@Composable () -> Unit)? = null) {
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
internal fun Note(text: String?) {
    if (text != null) Text(text, Modifier.padding(top = 4.dp), style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Bold)
}

@Composable
internal fun Small(text: String, modifier: Modifier = Modifier) =
    Text(text, modifier, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)

@Composable
internal fun Line(k: String, v: String) = Row(Modifier.fillMaxWidth()) {
    Text(k, Modifier.width(120.dp), style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
    Text(v, Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium)
}

@Composable
internal fun Tile(k: String, v: String, modifier: Modifier) = Column(
    modifier.clip(RoundedCornerShape(12.dp)).background(MaterialTheme.colorScheme.surfaceContainerHigh).padding(horizontal = 12.dp, vertical = 10.dp),
) {
    Small(k)
    Text(v, style = MaterialTheme.typography.titleSmall)
}
