// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import android.content.Context
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import java.time.LocalDate
import java.time.format.DateTimeFormatter
import java.util.Locale

// Battery logs loaded back (RUL-load_all_checked_first, RUL-load_preview, RUL-load_lines_to_own_x1): the file checked, a preview, then each X1's lines joined with those held.
sealed class LoadState {
    data object Working : LoadState()
    class Found(val come: List<LogFile.OfX1>, val new: List<Int>) : LoadState()
    class Told(val text: String) : LoadState()
}

// A line told at the foot of the screen; `lasting`: until the next one takes its place.
data class Says(val text: String, val lasting: Boolean = false)

// What the screen is in the middle of, the app's and not the activity's: a rotation or a change of theme makes a new
// activity, which finds here what was begun in the one before, and its result.
object Session {
    var load by mutableStateOf<LoadState?>(null) // a file of logs being loaded (RUL-load_preview)
    var says by mutableStateOf<Says?>(null)
    var pairNote by mutableStateOf<String?>(null) // what became of the last pairing tried, on its card
}

object Logs {
    // Every X1's lines kept, then all that is worked out from them. Returns how many lines were new.
    fun load(c: Context, come: List<LogFile.OfX1>): Int = come.sumOf { x ->
        val s = Store.of(c, x.address, paired = false)
        val new = s.log.load(x.segments)
        if (x.cyclesSinceMillis > 0 && (s.cyclesSinceMillis == 0L || x.cyclesSinceMillis < s.cyclesSinceMillis)) s.cyclesSinceMillis = x.cyclesSinceMillis
        if (new > 0) s.loaded = true
        BatteryKeeper(s).work()
        new
    }
}

object LoadWords {
    private fun day(utc: Long) = Format.localDay(utc).format(DateTimeFormatter.ofPattern("d MMM yyyy", Locale.getDefault()))
    fun lines(n: Int) = if (n == 1) "1 line" else "$n lines"

    fun of(x: LogFile.OfX1, new: Int): String {
        val dates = x.span()?.let { (a, b) -> if (day(a) == day(b)) ", ${day(a)}" else ", ${day(a)} to ${day(b)}" } ?: ""
        return "X1 ${x.address}\n${lines(x.lines)}$dates\n" + when (new) { 0 -> "nothing new here"; x.lines -> "all new here"; else -> "$new new here" }
    }
}

@Composable
fun LoadDialog(state: LoadState?, onLoad: () -> Unit, onClose: () -> Unit) {
    if (state == null) return
    val some = state is LoadState.Found && state.come.isNotEmpty()
    AlertDialog(
        onDismissRequest = { if (state != LoadState.Working) onClose() },
        title = { Text("Load battery logs") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                when (state) {
                    LoadState.Working -> Text("Working…")
                    is LoadState.Told -> Text(state.text)
                    is LoadState.Found -> {
                        if (state.come.isEmpty()) Text("The file holds no battery log.")
                        state.come.forEachIndexed { i, x -> Text(LoadWords.of(x, state.new[i])) }
                        if (some) Text("New lines are added to those here; none is deleted. The battery table is then worked out again.")
                    }
                }
            }
        },
        confirmButton = { if (some) TextButton(onClick = onLoad) { Text("Load") } },
        dismissButton = { if (state != LoadState.Working) TextButton(onClick = onClose) { Text(if (some) "Cancel" else "Close") } },
    )
}
