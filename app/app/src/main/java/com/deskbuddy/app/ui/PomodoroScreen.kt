package com.deskbuddy.app.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.deskbuddy.app.AppViewModel
import com.deskbuddy.app.UiState
import kotlinx.coroutines.delay
import java.time.LocalDate

/** Pestaña "Pomodoro": temporizador, controles, estadísticas y configuración. */
@Composable
fun PomodoroScreen(ui: UiState, vm: AppViewModel) {
    val p = ui.state?.pomodoro
    val s = ui.settings
    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        if (p != null) {
            // Cuenta atrás suave entre lecturas del robot (cada 2 s)
            var local by remember { mutableIntStateOf(p.remaining) }
            LaunchedEffect(p.remaining, p.state) {
                local = p.remaining
                while (p.state == "running" && local > 0) {
                    delay(1000); local--
                }
            }
            Section(null) {
                Box(Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
                    val frac = if (p.total > 0) local.toFloat() / p.total else 0f
                    val col = if (p.phase == "work") Eye else Blush
                    Canvas(Modifier.size(220.dp)) {
                        val sw = 14.dp.toPx()
                        val d = this.size.minDimension - sw
                        drawArc(Surface2, 0f, 360f, false, Offset(sw / 2, sw / 2), Size(d, d), style = Stroke(sw))
                        drawArc(col, -90f, 360f * frac, false, Offset(sw / 2, sw / 2), Size(d, d),
                            style = Stroke(sw, cap = StrokeCap.Round))
                    }
                    Column(horizontalAlignment = Alignment.CenterHorizontally) {
                        Text(
                            when (p.state) {
                                "idle" -> "Listo"
                                "waiting" -> "¿Seguimos?"
                                "paused" -> "En pausa"
                                else -> phaseName(p.phase)
                            },
                            color = Muted,
                        )
                        Text(
                            if (p.state == "idle") mmss((s?.pomoWork ?: 25) * 60) else mmss(local),
                            fontSize = 48.sp, fontWeight = FontWeight.Bold,
                        )
                        Text("🍅".repeat(p.doneInCycle) + "·".repeat((p.every - p.doneInCycle).coerceAtLeast(0)), color = Muted)
                    }
                }
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally)) {
                    when (p.state) {
                        "idle" -> Button(onClick = { vm.pomodoro("start") }) { Text("▶ Empezar") }
                        "running" -> FilledTonalButton(onClick = { vm.pomodoro("pause") }) { Text("⏸ Pausa") }
                        "paused" -> Button(onClick = { vm.pomodoro("resume") }) { Text("▶ Seguir") }
                        "waiting" -> Button(onClick = { vm.pomodoro("next") }) {
                            Text(if (p.phase == "work") "▶ A trabajar" else "▶ Descansar")
                        }
                    }
                    if (p.state != "idle") {
                        OutlinedButton(onClick = { vm.pomodoro("skip") }) { Text("⏭ Saltar") }
                        OutlinedButton(onClick = { vm.pomodoro("stop") }) { Text("⏹") }
                    }
                }
            }

            Section("Estadísticas") {
                Row(Modifier.fillMaxWidth()) {
                    Stat("Hoy", "${p.stats.today}", Modifier.weight(1f))
                    Stat("En total", "${p.stats.total}", Modifier.weight(1f))
                    Stat("Horas", "%.1f".format(java.util.Locale.forLanguageTag("es-ES"), p.stats.focusMinutes / 60f), Modifier.weight(1f))
                }
                WeekChart(p.stats.week)
            }
        }

        if (s != null) {
            Section("Configuración") {
                SliderRow("Concentración", s.pomoWork, 5..90, 5, { "$it min" }) {
                    vm.saveSettings(s.copy(pomoWork = it), null)
                }
                SliderRow("Descanso corto", s.pomoShort, 1..20, 1, { "$it min" }) {
                    vm.saveSettings(s.copy(pomoShort = it), null)
                }
                SliderRow("Descanso largo", s.pomoLong, 5..45, 5, { "$it min" }) {
                    vm.saveSettings(s.copy(pomoLong = it), null)
                }
                SliderRow("Descanso largo cada", s.pomoEvery, 2..8, 1, { "$it sesiones" }) {
                    vm.saveSettings(s.copy(pomoEvery = it), null)
                }
                SwitchRow("Empezar el descanso solo", s.autoBreak) { vm.saveSettings(s.copy(autoBreak = it), null) }
                SwitchRow("Volver al trabajo solo", s.autoWork, "Si no, SRAND pregunta antes") {
                    vm.saveSettings(s.copy(autoWork = it), null)
                }
            }
        }
        Text(
            "En SRAND: 2 toques empiezan un pomodoro; 1 toque pausa; 2 toques saltan de fase; 3 toques lo paran.",
            style = MaterialTheme.typography.bodySmall, color = Muted,
        )
    }
}

@Composable
private fun Stat(label: String, value: String, modifier: Modifier) {
    Column(modifier, horizontalAlignment = Alignment.CenterHorizontally) {
        Text(value, style = MaterialTheme.typography.headlineSmall, color = Eye, fontWeight = FontWeight.Bold)
        Text(label, style = MaterialTheme.typography.bodySmall, color = Muted)
    }
}

/** Barras de los últimos 7 días (week[0] = hoy, week[6] = hace 6 días). */
@Composable
private fun WeekChart(week: List<Int>) {
    val max = (week.maxOrNull() ?: 0).coerceAtLeast(1)
    val today = LocalDate.now()
    val labels = (6 downTo 0).map { listOf("L", "M", "X", "J", "V", "S", "D")[today.minusDays(it.toLong()).dayOfWeek.value - 1] }
    val values = (6 downTo 0).map { week.getOrElse(it) { 0 } }
    Column {
        Canvas(Modifier.fillMaxWidth().height(80.dp)) {
            val bw = size.width / 7
            values.forEachIndexed { i, v ->
                val h = (size.height - 4) * v / max
                drawRoundRect(
                    if (i == 6) Eye else Eye.copy(alpha = 0.45f),
                    Offset(i * bw + bw * 0.2f, size.height - h.coerceAtLeast(3f)),
                    Size(bw * 0.6f, h.coerceAtLeast(3f)),
                    CornerRadius(6f),
                )
            }
        }
        Row(Modifier.fillMaxWidth()) {
            labels.forEachIndexed { i, l ->
                Text(
                    if (values[i] > 0) "$l\n${values[i]}" else l, Modifier.weight(1f),
                    style = MaterialTheme.typography.labelSmall, color = Muted,
                    textAlign = androidx.compose.ui.text.style.TextAlign.Center,
                )
            }
        }
    }
}
