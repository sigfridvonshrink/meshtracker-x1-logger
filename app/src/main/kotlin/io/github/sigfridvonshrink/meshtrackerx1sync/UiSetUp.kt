// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp

@Composable
internal fun PairCard(note: String?, onPair: () -> Unit) = InfoCard(
    "Pair the X1",
    "1. Plug the X1 into a computer and switch it on.\n" +
        "2. Read its PIN: the six digits in the name of the X1_PIN file on its USB drive. It is new at every start " +
        "and after every pairing tried.\n" +
        "3. Double-click the X1 (it shows itself for 60 s), tap Pair here and choose it; type the PIN when Android asks, " +
        "in a window or a notification.\n" +
        "A phone paired with this X1 before answers it first: unpair it there.",
) {
    Note(note)
    Button(onClick = onPair, modifier = Modifier.padding(top = 8.dp)) { Text("Pair") }
}

// Associated, but not bonded: the PIN refused or never typed, or the bond removed in Android's own settings (RUL-app_pairing_not_finished, RUL-app_pairing_type_or_restart).
@Composable
internal fun UnfinishedCard(note: String?, onTypePin: () -> Unit, onStartOver: () -> Unit) = InfoCard(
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
internal fun UnpairDialog(onUnpair: () -> Unit, onClose: () -> Unit) = AlertDialog(
    onDismissRequest = onClose,
    title = { Text("Unpair the X1?") },
    text = {
        Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text("The app forgets which orbits the X1 holds, when it was last seen and synced, and which battery table and charging curve it uses. ${Words.unpairBond(Words.REMOVES_BOND)}")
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
internal fun SetUpCard(access: Set<Need>, onAllow: (Need) -> Unit, onSettings: () -> Unit) {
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
