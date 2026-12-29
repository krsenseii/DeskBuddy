package com.deskbuddy.app.ui

import android.app.AlarmManager
import android.content.Intent
import android.os.Build
import android.provider.Settings as AndroidSettings
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DatePicker
import androidx.compose.material3.DatePickerDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberDatePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.deskbuddy.app.AppViewModel
import com.deskbuddy.app.UiState
import com.deskbuddy.app.data.Countdown
import com.deskbuddy.app.data.Place
import com.deskbuddy.app.data.Settings
import com.deskbuddy.app.data.TimeZones
import com.deskbuddy.app.data.searchPlaces
import kotlinx.coroutines.launch
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneOffset

/** Pestaña "Ajustes": todo lo configurable del robot y de la app. */
@Composable
fun SettingsScreen(ui: UiState, vm: AppViewModel, requestNotifPermission: () -> Unit) {
    val s = ui.settings
    val ctx = LocalContext.current
    var confirm by remember { mutableStateOf<String?>(null) }

    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        if (s == null) {
            Section(null) {
                Text(if (ui.connecting) "Cargando ajustes de SRAND…" else "Conecta con SRAND para ver sus ajustes.", color = Muted)
            }
        } else {
            NameSection(s, vm)
            Section("Pantalla") {
                SliderRow("Brillo", s.brightness, 0..100, 5, { "$it %" }) { vm.saveSettings(s.copy(brightness = it), null) }
                SliderRow("Volver a los ojos tras", s.cardTimeout, 5..120, 5, { "$it s" }) {
                    vm.saveSettings(s.copy(cardTimeout = it), null)
                }
                SwitchRow("Reloj con segundos", s.showSeconds) { vm.saveSettings(s.copy(showSeconds = it), null) }
                SwitchRow("Girar pantalla 180°", s.flip, "Si SRAND está montado al revés") {
                    vm.saveSettings(s.copy(flip = it), null)
                }
            }
            Section("Personalidad") {
                SliderRow("Vitalidad", s.liveliness, 0..100, 10, {
                    when {
                        it < 25 -> "tranquilo"; it < 60 -> "normal"; it < 85 -> "juguetón"; else -> "hiperactivo"
                    }
                }) { vm.saveSettings(s.copy(liveliness = it), null) }
                Text(
                    "Cuánto mira a los lados, guiña, bosteza y hace tonterías cuando nadie le hace caso.",
                    style = MaterialTheme.typography.bodySmall, color = Muted,
                )
            }
            NightSection(s, vm)
            WeatherSection(s, vm)
            CountdownSection(s, vm)
            Section("Hora") {
                SwitchRow("Usar la zona horaria del móvil", vm.autoTimezone, "Se envía a SRAND al conectar") {
                    vm.autoTimezone = it
                }
                if (!vm.autoTimezone) {
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        TimeZones.PRESETS.forEach { (label, tz) ->
                            FilterChip(s.tz == tz, { vm.saveSettings(s.copy(tz = tz)) }, { Text(label) })
                        }
                    }
                }
                Text("Zona actual de SRAND: ${TimeZones.label(s.tz)}", style = MaterialTheme.typography.bodySmall, color = Muted)
            }
        }

        Section("Avisos en el móvil") {
            SwitchRow(
                "Notificar también en el móvil", vm.phoneReminders,
                "Cuando una tarea con aviso llegue a su hora",
            ) {
                vm.phoneReminders = it
                if (it) requestNotifPermission()
            }
            if (Build.VERSION.SDK_INT >= 31) {
                val am = ctx.getSystemService(AlarmManager::class.java)
                if (!am.canScheduleExactAlarms()) {
                    TextButton(onClick = {
                        ctx.startActivity(Intent(AndroidSettings.ACTION_REQUEST_SCHEDULE_EXACT_ALARM))
                    }) { Text("Permitir avisos a la hora exacta") }
                }
            }
        }

        Section("SRAND") {
            ui.state?.let { st ->
                InfoRow("Versión", st.fw)
                InfoRow("WiFi", "${st.ssid} (${signal(st.rssi)})")
                InfoRow("Dirección", vm.host ?: "-")
                InfoRow("Encendido desde hace", uptime(st.uptime))
                InfoRow("Memoria libre", "${st.freeHeap / 1024} KB")
            }
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                FilledTonalButton(onClick = vm::identify) { Text("👀 Identificar") }
                OutlinedButton(onClick = { confirm = "reboot" }) { Text("Reiniciar") }
                OutlinedButton(onClick = { confirm = "wifi" }) { Text("Cambiar WiFi") }
            }
            HorizontalDivider()
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                TextButton(onClick = { confirm = "unpair" }) { Text("Desemparejar app") }
                TextButton(onClick = { confirm = "factory" }) { Text("Restaurar de fábrica", color = Blush) }
            }
        }
        Text(
            "SRAND · app 1.0.0",
            style = MaterialTheme.typography.bodySmall, color = Muted,
            modifier = Modifier.align(Alignment.CenterHorizontally),
        )
    }

    when (confirm) {
        "reboot" -> ConfirmDialog("¿Reiniciar SRAND?", "Tardará unos segundos en volver.", "Reiniciar", vm::reboot) { confirm = null }
        "wifi" -> ConfirmDialog(
            "¿Cambiar de WiFi?",
            "SRAND olvidará la WiFi actual y enseñará un código QR para configurar la nueva. " +
                "Hasta entonces la app no podrá hablar con él.",
            "Olvidar WiFi", vm::forgetWifi,
        ) { confirm = null }
        "unpair" -> ConfirmDialog(
            "¿Desemparejar?",
            "Todas las apps emparejadas perderán el acceso y tendréis que emparejar otra vez con el código.",
            "Desemparejar", vm::unpair,
        ) { confirm = null }
        "factory" -> ConfirmDialog(
            "¿Restaurar de fábrica?",
            "Se borrarán tareas, ajustes, estadísticas y la WiFi. SRAND volverá a estar como nuevo.",
            "Borrar todo", vm::factoryReset,
        ) { confirm = null }
    }
}

@Composable
private fun NameSection(s: Settings, vm: AppViewModel) {
    var name by remember(s.name) { mutableStateOf(s.name) }
    Section("Nombre") {
        Row(verticalAlignment = Alignment.CenterVertically) {
            OutlinedTextField(name, { name = it.take(23) }, Modifier.weight(1f), singleLine = true)
            HGap()
            Button(onClick = { vm.saveSettings(s.copy(name = name)) }, enabled = name.isNotBlank() && name != s.name) {
                Text("Guardar")
            }
        }
    }
}

@Composable
private fun NightSection(s: Settings, vm: AppViewModel) {
    var pick by remember { mutableStateOf<String?>(null) }
    Section("Modo noche") {
        SwitchRow("Dormir por la noche", s.nightEnabled, "Baja el brillo y pone cara de dormido") {
            vm.saveSettings(s.copy(nightEnabled = it), null)
        }
        if (s.nightEnabled) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("De")
                OutlinedButton(onClick = { pick = "start" }) { Text(hhmm(s.nightStart)) }
                Text("a")
                OutlinedButton(onClick = { pick = "end" }) { Text(hhmm(s.nightEnd)) }
            }
            SwitchRow("Apagar la pantalla del todo", s.nightScreenOff, "Un toque la enciende un momento") {
                vm.saveSettings(s.copy(nightScreenOff = it), null)
            }
        }
    }
    when (pick) {
        "start" -> TimeDialog(s.nightStart, { vm.saveSettings(s.copy(nightStart = it), null) }) { pick = null }
        "end" -> TimeDialog(s.nightEnd, { vm.saveSettings(s.copy(nightEnd = it), null) }) { pick = null }
    }
}

@Composable
private fun WeatherSection(s: Settings, vm: AppViewModel) {
    var searching by remember { mutableStateOf(false) }
    Section("El tiempo") {
        SwitchRow("Mostrar el tiempo", s.weatherEnabled, "Datos de Open-Meteo, sin registro") {
            if (it && s.city.isBlank()) searching = true
            else vm.saveSettings(s.copy(weatherEnabled = it), null)
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                if (s.city.isBlank()) "Sin ciudad elegida" else "📍 ${s.city}",
                Modifier.weight(1f), color = if (s.city.isBlank()) Muted else MaterialTheme.colorScheme.onSurface,
            )
            TextButton(onClick = { searching = true }) { Text("Cambiar") }
        }
    }
    if (searching) {
        CityDialog(onDismiss = { searching = false }) { p ->
            vm.saveSettings(s.copy(weatherEnabled = true, city = p.name.take(31), lat = p.lat, lon = p.lon))
            searching = false
        }
    }
}

@Composable
private fun CityDialog(onDismiss: () -> Unit, onPick: (Place) -> Unit) {
    var q by remember { mutableStateOf("") }
    var results by remember { mutableStateOf<List<Place>>(emptyList()) }
    var loading by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    LaunchedEffect(q) {
        if (q.trim().length < 2) { results = emptyList(); return@LaunchedEffect }
        kotlinx.coroutines.delay(400)
        loading = true
        error = null
        results = runCatching { searchPlaces(q) }.getOrElse { error = "Sin conexión a internet"; emptyList() }
        loading = false
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Buscar ciudad") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                OutlinedTextField(q, { q = it }, singleLine = true, placeholder = { Text("p. ej. Sevilla") },
                    trailingIcon = { if (loading) CircularProgressIndicator(Modifier.padding(8.dp), strokeWidth = 2.dp) })
                error?.let { Text(it, color = Blush) }
                results.forEach { p ->
                    Column(Modifier.fillMaxWidth().clickable { onPick(p) }.padding(vertical = 8.dp)) {
                        Text(p.name, fontWeight = FontWeight.SemiBold)
                        Text(p.region, style = MaterialTheme.typography.bodySmall, color = Muted)
                    }
                }
            }
        },
        confirmButton = {},
        dismissButton = { TextButton(onClick = { scope.launch { onDismiss() } }) { Text("Cancelar") } },
    )
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun CountdownSection(s: Settings, vm: AppViewModel) {
    var adding by remember { mutableStateOf(false) }
    Section("Cuentas atrás") {
        Text(
            "Días que faltan para algo especial (cumpleaños, vacaciones…). Salen en las tarjetas de SRAND.",
            style = MaterialTheme.typography.bodySmall, color = Muted,
        )
        s.countdowns.forEach { c ->
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(c.name)
                    Text(daysText(c.date), style = MaterialTheme.typography.bodySmall, color = Muted)
                }
                TextButton(onClick = { vm.saveSettings(s.copy(countdowns = s.countdowns - c)) }) { Text("Quitar") }
            }
        }
        if (s.countdowns.size < 3) OutlinedButton(onClick = { adding = true }) { Text("＋ Añadir") }
    }
    if (adding) {
        var name by remember { mutableStateOf("") }
        var date by remember { mutableStateOf<LocalDate?>(null) }
        var pick by remember { mutableStateOf(false) }
        AlertDialog(
            onDismissRequest = { adding = false },
            title = { Text("Nueva cuenta atrás") },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(name, { name = it.take(23) }, label = { Text("¿Para qué?") }, singleLine = true)
                    OutlinedButton(onClick = { pick = true }) { Text("📅 " + (date?.toString() ?: "Elegir fecha")) }
                }
            },
            confirmButton = {
                TextButton(enabled = name.isNotBlank() && date != null, onClick = {
                    vm.saveSettings(s.copy(countdowns = s.countdowns + Countdown(name.trim(), date.toString())))
                    adding = false
                }) { Text("Añadir") }
            },
            dismissButton = { TextButton(onClick = { adding = false }) { Text("Cancelar") } },
        )
        if (pick) {
            val st = rememberDatePickerState()
            DatePickerDialog(
                onDismissRequest = { pick = false },
                confirmButton = {
                    TextButton(onClick = {
                        st.selectedDateMillis?.let { date = Instant.ofEpochMilli(it).atZone(ZoneOffset.UTC).toLocalDate() }
                        pick = false
                    }) { Text("Aceptar") }
                },
            ) { DatePicker(st) }
        }
    }
}

private fun daysText(date: String): String {
    val d = runCatching { LocalDate.parse(date) }.getOrNull() ?: return date
    val n = java.time.temporal.ChronoUnit.DAYS.between(LocalDate.now(), d)
    return when {
        n == 0L -> "¡Es hoy!"
        n == 1L -> "Mañana"
        n > 0 -> "Faltan $n días"
        else -> "Hace ${-n} días"
    }
}

@Composable
private fun InfoRow(label: String, value: String) {
    Row(Modifier.fillMaxWidth()) {
        Text(label, Modifier.weight(1f), color = Muted)
        Text(value)
    }
}

private fun signal(rssi: Int) = when {
    rssi == 0 -> "?"
    rssi > -55 -> "señal excelente"
    rssi > -67 -> "buena señal"
    rssi > -78 -> "señal regular"
    else -> "señal débil"
}

private fun uptime(s: Long): String {
    val d = s / 86400
    val h = (s % 86400) / 3600
    val m = (s % 3600) / 60
    return if (d > 0) "$d d $h h" else if (h > 0) "$h h $m min" else "$m min"
}
