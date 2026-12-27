// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
package io.github.sigfridvonshrink.meshtrackerx1sync

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameMillis
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.LinkAnnotation
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextLinkStyles
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.withLink
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

// The how-to (RUL-app_howto_in_app, RUL-app_howto_sections), in place of the one screen until Back: its sections, each opening at a tap.
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun HowToScreen(onClose: () -> Unit) {
    BackHandler(onBack = onClose)
    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text("How to") },
                navigationIcon = {
                    IconButton(onClick = onClose, modifier = Modifier.semantics { contentDescription = "Back" }) { Text("←", Modifier.clearAndSetSemantics {}, fontSize = 22.sp) }
                },
            )
        },
    ) { pad ->
        LazyColumn(
            contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = pad.calculateTopPadding() + 8.dp, bottom = pad.calculateBottomPadding() + 24.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            HowTo.sections.forEach { s -> item(key = s.title) { SectionCard(s) } }
        }
    }
}

@Composable
private fun SectionCard(s: Section) {
    val cs = MaterialTheme.colorScheme
    var open by rememberSaveable { mutableStateOf(false) }
    Card(colors = CardDefaults.cardColors(containerColor = cs.surfaceContainer)) {
        Row(
            Modifier.fillMaxWidth().heightIn(min = 56.dp)
                .clickable(role = Role.Button, onClickLabel = if (open) "Close" else "Open") { open = !open }.padding(horizontal = 16.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(s.title, Modifier.weight(1f).semantics { heading() }, style = MaterialTheme.typography.titleMedium)
            Text(if (open) "▴" else "▾", Modifier.clearAndSetSemantics {}, fontSize = 18.sp, color = cs.onSurfaceVariant)
        }
        if (open) Column(Modifier.padding(start = 16.dp, end = 16.dp, bottom = 16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            s.blocks.forEach { BlockView(it) }
        }
    }
}

@Composable
private fun BlockView(b: Block) {
    val cs = MaterialTheme.colorScheme
    val body = MaterialTheme.typography.bodyMedium
    when (b) {
        is Block.Head -> Text(b.text, Modifier.padding(top = 4.dp).semantics { heading() }, style = MaterialTheme.typography.titleSmall, color = cs.primary)
        is Block.Para -> Text(b.text, style = body)
        is Block.Item -> Column {
            Text(b.lead, style = body, fontWeight = FontWeight.Bold)
            Text(b.text, style = body, color = cs.onSurfaceVariant)
        }
        is Block.Light -> Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Column {
                Text(b.name, style = body, fontWeight = FontWeight.Bold)
                Text(b.text, style = body, color = cs.onSurfaceVariant)
            }
            LightPicture(b.pattern)
            // How long the strip is: a flashing at five a second and one at four look alike without it.
            Text("The strip is ${b.pattern.spanWords} long", Modifier.align(Alignment.End), style = MaterialTheme.typography.labelSmall, color = cs.onSurfaceVariant)
        }
        is Block.Link -> Text(
            buildAnnotatedString {
                withLink(LinkAnnotation.Url(b.url, TextLinkStyles(SpanStyle(color = cs.primary, textDecoration = TextDecoration.Underline)))) { append(b.text) }
            },
            Modifier.heightIn(min = 32.dp), style = body,
        )
    }
}

private fun lampColor(l: Lamp) = when (l) {
    Lamp.DARK -> Color.Transparent
    Lamp.RED -> Color(0xFFFF5A4D)
    Lamp.GREEN -> Color(0xFF3DDC84)
    Lamp.BLUE -> Color(0xFF5AA9FF)
    Lamp.WHITE -> Color.White
}

// The light as a dot at its true pace, and the pattern as a strip in time with a line at now; always on black, as the
// light is seen. Two colours in turn run on two heights, so the strip needs no colour. The words beside it say it all
// to a screen reader. The clock is read while drawing only: nothing is laid out again.
@Composable
private fun LightPicture(p: Pattern) {
    val clock = produceState(0L, p) {
        val t0 = withFrameMillis { it }
        while (true) withFrameMillis { value = it - t0 }
    }
    val stretches = remember(p) { p.stretches() }
    val two = remember(p) { stretches.map { it.lamp }.distinct().size > 1 }
    Canvas(Modifier.fillMaxWidth().height(36.dp).clip(RoundedCornerShape(10.dp)).background(Color(0xFF15161A)).clearAndSetSemantics {}) {
        val t = clock.value
        val mid = size.height / 2
        val dot = Offset(22.dp.toPx(), mid)
        val r = 8.dp.toPx()
        val g = p.at(t)
        drawCircle(Color.White.copy(alpha = 0.35f), r, dot, style = Stroke(1.dp.toPx()))
        if (g.lamp != Lamp.DARK) {
            drawCircle(lampColor(g.lamp).copy(alpha = 0.25f * g.level), r * 1.7f, dot)
            drawCircle(lampColor(g.lamp).copy(alpha = g.level), r, dot)
        }
        val x0 = 46.dp.toPx()
        val w = size.width - 14.dp.toPx() - x0
        val top = 9.dp.toPx()
        val base = size.height - top
        fun x(ms: Int) = x0 + w * ms / p.spanMs
        drawLine(Color.White.copy(alpha = 0.35f), Offset(x0, base), Offset(x0 + w, base), 1.dp.toPx())
        for (s in stretches) {
            val a = x(s.startMs)
            val b = maxOf(x(s.endMs), a + 2.dp.toPx())
            if (p.swells) drawPath(Path().apply { moveTo(a, base); lineTo((a + b) / 2, top); lineTo(b, base); close() }, lampColor(s.lamp))
            else {
                val low = two && s.lamp == Lamp.GREEN
                val high = two && s.lamp == Lamp.BLUE
                val from = if (low) mid else top
                drawRect(lampColor(s.lamp), Offset(a, from), Size(b - a, (if (high) mid else base) - from))
            }
        }
        val now = x((t % p.spanMs).toInt())
        drawLine(Color.White, Offset(now, 4.dp.toPx()), Offset(now, size.height - 4.dp.toPx()), 1.5.dp.toPx())
    }
}
