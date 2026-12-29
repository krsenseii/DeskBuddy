package com.deskbuddy.app.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TimePicker
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.rememberTimePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

/* ---------- Colores: fondo oscuro como la pantalla OLED y azul "ojitos" ---------- */
val Eye = Color(0xFF8FD3FF)
val Blush = Color(0xFFFF8FB8)
val Bg = Color(0xFF101318)
val Surface1 = Color(0xFF181D25)
val Surface2 = Color(0xFF212833)
val Muted = Color(0xFF9AA6B5)

@Composable
fun DeskBuddyTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = darkColorScheme(
            primary = Eye, onPrimary = Color(0xFF00253A),
            secondary = Blush, onSecondary = Color(0xFF3A0A1E),
            background = Bg, onBackground = Color(0xFFE6EBF2),
            surface = Bg, onSurface = Color(0xFFE6EBF2),
            surfaceVariant = Surface2, onSurfaceVariant = Muted,
            surfaceContainer = Surface1, surfaceContainerHigh = Surface2,
            surfaceContainerLow = Surface1, surfaceContainerHighest = Surface2,
            primaryContainer = Color(0xFF1E3A4F), onPrimaryContainer = Eye,
            secondaryContainer = Color(0xFF253244), onSecondaryContainer = Color(0xFFDDE7F3),
        ),
        content = content,
    )
}

/** Tarjeta con título, usada en todas las pantallas. */
@Composable
fun Section(title: String?, modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    Card(
        modifier = modifier.fillMaxWidth(),
        shape = RoundedCornerShape(20.dp),
        colors = CardDefaults.cardColors(containerColor = Surface1),
    ) {
        Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            if (title != null) {
                Text(title, style = MaterialTheme.typography.titleMedium, color = Eye, fontWeight = FontWeight.SemiBold)
            }
            content()
        }
    }
}

@Composable
fun SwitchRow(label: String, checked: Boolean, sub: String? = null, onChange: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text(label)
            if (sub != null) Text(sub, style = MaterialTheme.typography.bodySmall, color = Muted)
        }
        Switch(checked = checked, onCheckedChange = onChange)
    }
}

/**
 * Deslizador que solo manda el valor al soltarlo (para no saturar al robot).
 * [format] convierte el número en el texto que se ve a la derecha.
 */
@Composable
fun SliderRow(
    label: String, value: Int, range: IntRange, step: Int = 1,
    format: (Int) -> String = { it.toString() }, onDone: (Int) -> Unit,
) {
    var v by remember { mutableFloatStateOf(value.toFloat()) }
    LaunchedEffect(value) { v = value.toFloat() }
    Column {
        Row(Modifier.fillMaxWidth()) {
            Text(label, Modifier.weight(1f))
            Text(format(v.roundToInt()), color = Eye, fontWeight = FontWeight.SemiBold)
        }
        Slider(
            value = v,
            onValueChange = { v = it },
            onValueChangeFinished = { onDone(v.roundToInt()) },
            valueRange = range.first.toFloat()..range.last.toFloat(),
            steps = ((range.last - range.first) / step - 1).coerceAtLeast(0),
        )
    }
}

@Composable
fun ConfirmDialog(title: String, text: String, ok: String, onOk: () -> Unit, onDismiss: () -> Unit) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(title) },
        text = { Text(text) },
        confirmButton = { TextButton(onClick = { onOk(); onDismiss() }) { Text(ok) } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancelar") } },
    )
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun TimeDialog(minutes: Int, onOk: (Int) -> Unit, onDismiss: () -> Unit) {
    val st = rememberTimePickerState(minutes / 60, minutes % 60, is24Hour = true)
    AlertDialog(
        onDismissRequest = onDismiss,
        confirmButton = { TextButton(onClick = { onOk(st.hour * 60 + st.minute); onDismiss() }) { Text("Aceptar") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancelar") } },
        text = { TimePicker(state = st) },
    )
}

fun hhmm(minutes: Int) = "%02d:%02d".format(minutes / 60, minutes % 60)

fun mmss(seconds: Int) = "%02d:%02d".format(seconds / 60, seconds % 60)

/** La carita del robot dibujada en la app (dos ojos redondeados). */
@Composable
fun BuddyFace(expression: String, size: Dp = 120.dp, online: Boolean = true) {
    Canvas(Modifier.size(size, size * 0.5f)) {
        val w = this.size.width
        val h = this.size.height
        val ew = w * 0.26f
        val eh = h * 0.8f
        val gap = w * 0.12f
        val c = if (online) Eye else Muted
        val x1 = w / 2 - gap / 2 - ew
        val x2 = w / 2 + gap / 2
        val y = (h - eh) / 2
        fun eye(x: Float, hh: Float = eh, yy: Float = y) =
            drawRoundRect(c, Offset(x, yy), Size(ew, hh), CornerRadius(ew * 0.35f))
        when (expression) {
            "happy", "excited" -> {
                // ojos "sonrisa": arco
                listOf(x1, x2).forEach { x ->
                    drawArc(c, 180f, 180f, false, Offset(x, y + eh * 0.2f), Size(ew, eh * 0.7f),
                        style = androidx.compose.ui.graphics.drawscope.Stroke(width = ew * 0.28f))
                }
            }
            "sleepy" -> { eye(x1, eh * 0.35f, y + eh * 0.5f); eye(x2, eh * 0.35f, y + eh * 0.5f) }
            "asleep" -> listOf(x1, x2).forEach { x ->
                drawArc(c, 0f, 180f, false, Offset(x, y + eh * 0.2f), Size(ew, eh * 0.5f),
                    style = androidx.compose.ui.graphics.drawscope.Stroke(width = ew * 0.18f))
            }
            "wink" -> {
                eye(x1)
                drawRoundRect(c, Offset(x2, y + eh * 0.45f), Size(ew, eh * 0.12f), CornerRadius(ew))
            }
            "love" -> listOf(x1, x2).forEach { x ->
                val p = androidx.compose.ui.graphics.Path().apply {
                    val cx = x + ew / 2
                    moveTo(cx, y + eh * 0.95f)
                    cubicTo(x - ew * 0.4f, y + eh * 0.45f, x + ew * 0.1f, y - eh * 0.1f, cx, y + eh * 0.25f)
                    cubicTo(x + ew * 0.9f, y - eh * 0.1f, x + ew * 1.4f, y + eh * 0.45f, cx, y + eh * 0.95f)
                    close()
                }
                drawPath(p, Blush)
            }
            "sad" -> { eye(x1, eh * 0.75f, y + eh * 0.25f); eye(x2, eh * 0.75f, y + eh * 0.25f) }
            "surprised" -> { eye(x1 - ew * 0.05f, eh * 1.1f, y - eh * 0.05f); eye(x2 + ew * 0.05f, eh * 1.1f, y - eh * 0.05f) }
            "suspicious", "focused" -> { eye(x1, eh * 0.5f, y + eh * 0.3f); eye(x2, eh * 0.5f, y + eh * 0.3f) }
            "curious" -> { eye(x1); eye(x2 + ew * 0.1f, eh * 0.7f, y + eh * 0.15f) }
            else -> { eye(x1); eye(x2) }
        }
    }
}

@Composable
fun Gap(h: Dp = 8.dp) = Spacer(Modifier.size(h))

@Composable
fun HGap(w: Dp = 8.dp) = Spacer(Modifier.width(w))
