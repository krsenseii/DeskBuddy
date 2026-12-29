package com.deskbuddy.app.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.deskbuddy.app.AppViewModel
import com.deskbuddy.app.UiState
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale

private val ES = Locale.forLanguageTag("es-ES")

/** Pestaña "Inicio": cómo está el robot y accesos rápidos. */
@Composable
fun HomeScreen(ui: UiState, vm: AppViewModel, goTo: (Int) -> Unit) {
    val st = ui.state
    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Section(null) {
            Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
                BuddyFace(st?.expression ?: "neutral", 150.dp, ui.online)
                Gap()
                Text(ui.deviceName, style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold)
                Text(
                    when {
                        ui.online && st?.night == true -> "Durmiendo 💤"
                        ui.online -> "Conectado · ${moodText(st?.expression)}"
                        ui.connecting -> "Conectando…"
                        else -> "Sin conexión. ¿Estáis en la misma WiFi?"
                    },
                    color = if (ui.online) Muted else Blush, textAlign = TextAlign.Center,
                )
                if (!ui.online && !ui.connecting) {
                    Gap()
                    OutlinedButton(onClick = { vm.fullRefresh() }) { Text("Reintentar") }
                }
            }
        }

        if (st != null) {
            // Pomodoro en curso
            val p = st.pomodoro
            Section("Pomodoro") {
                if (p.state == "idle") {
                    Text("Parado · hoy llevas ${p.stats.today} 🍅", color = Muted)
                    Button(onClick = { vm.pomodoro("start"); goTo(2) }) { Text("Empezar a concentrarse") }
                } else {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Text(phaseName(p.phase), Modifier.weight(1f))
                        Text(
                            if (p.state == "waiting") "esperando" else mmss(p.remaining),
                            style = MaterialTheme.typography.titleLarge, color = Eye,
                        )
                    }
                    LinearProgressIndicator(
                        progress = { if (p.total > 0) 1f - p.remaining.toFloat() / p.total else 0f },
                        modifier = Modifier.fillMaxWidth(),
                    )
                    FilledTonalButton(onClick = { goTo(2) }) { Text("Ver pomodoro") }
                }
            }

            // Tareas
            Section("Tareas") {
                val pending = ui.tasks.filter { it.pending }
                val next = ui.tasks.filter { !it.done && it.next != null }.minByOrNull { it.next!! }
                if (pending.isNotEmpty()) {
                    Text("⏰ Avisando ahora: ${pending.joinToString { it.title }}", color = Blush)
                }
                val todo = ui.tasks.count { !it.done && it.type == "todo" }
                Text(
                    "$todo por hacer" + (next?.let { " · próxima: ${it.title} (${whenText(it.next!!)})" } ?: ""),
                    color = Muted,
                )
                FilledTonalButton(onClick = { goTo(1) }) { Text("Ver tareas") }
            }

            // Mensaje en pantalla
            if (st.message != null) {
                Section("Mensaje en la pantalla") {
                    Text("“${st.message}”")
                    OutlinedButton(onClick = vm::clearMessage) { Text("Quitar mensaje") }
                }
            }

            // Tiempo
            st.weather?.let { w ->
                Section("El tiempo") {
                    Text(
                        "${w.temp.toInt()}°  ${w.desc}",
                        style = MaterialTheme.typography.titleLarge,
                    )
                    Text("Máx ${w.tmax.toInt()}° · mín ${w.tmin.toInt()}° · lluvia ${w.rainProb}%", color = Muted)
                }
            }

            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                FilledTonalButton(onClick = vm::identify, Modifier.weight(1f)) { Text("👀 ¿Dónde estás?") }
                FilledTonalButton(onClick = { goTo(3) }, Modifier.weight(1f)) { Text("💌 Mensaje") }
            }
        }
    }
}

fun phaseName(p: String) = when (p) {
    "work" -> "Concentración"
    "short_break" -> "Descanso corto"
    "long_break" -> "Descanso largo"
    else -> p
}

private fun moodText(e: String?) = when (e) {
    "happy" -> "contento"; "love" -> "enamorado"; "excited" -> "emocionado"; "sad" -> "tristón"
    "sleepy" -> "con sueño"; "asleep" -> "dormido"; "focused" -> "concentrado"; "curious" -> "curioso"
    "surprised" -> "sorprendido"; "suspicious" -> "desconfiado"; "wink" -> "pícaro"; else -> "tranquilo"
}

/** "hoy 18:30", "mañana 09:00", "vie 12 dic 10:00" */
fun whenText(epoch: Long): String {
    val zone = ZoneId.systemDefault()
    val t = Instant.ofEpochSecond(epoch).atZone(zone)
    val today = java.time.LocalDate.now(zone)
    val hm = DateTimeFormatter.ofPattern("HH:mm").format(t)
    return when (t.toLocalDate()) {
        today -> "hoy $hm"
        today.plusDays(1) -> "mañana $hm"
        else -> DateTimeFormatter.ofPattern("EEE d MMM", ES).format(t) + " " + hm
    }
}
