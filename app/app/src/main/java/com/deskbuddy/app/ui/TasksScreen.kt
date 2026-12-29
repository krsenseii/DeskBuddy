package com.deskbuddy.app.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Checkbox
import androidx.compose.material3.DatePicker
import androidx.compose.material3.DatePickerDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExtendedFloatingActionButton
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.SegmentedButton
import androidx.compose.material3.SegmentedButtonDefaults
import androidx.compose.material3.SingleChoiceSegmentedButtonRow
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberDatePickerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.unit.dp
import com.deskbuddy.app.AppViewModel
import com.deskbuddy.app.UiState
import com.deskbuddy.app.data.Task
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneOffset

private val DAY_SHORT = listOf("L", "M", "X", "J", "V", "S", "D")
private val DAY_LONG = listOf("lun", "mar", "mié", "jue", "vie", "sáb", "dom")

/** Pestaña "Tareas": lista, crear, editar, marcar como hecha y posponer. */
@Composable
fun TasksScreen(ui: UiState, vm: AppViewModel) {
    var editing by remember { mutableStateOf<Task?>(null) }
    Box(Modifier.fillMaxSize()) {
        val open = ui.tasks.filter { !it.done }
            .sortedWith(compareBy<Task>({ !it.pending }, { it.next ?: Long.MAX_VALUE }, { it.title }))
        val done = ui.tasks.filter { it.done }
        LazyColumn(
            Modifier.fillMaxSize(),
            contentPadding = androidx.compose.foundation.layout.PaddingValues(16.dp, 16.dp, 16.dp, 96.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            if (ui.tasks.isEmpty()) {
                item {
                    Column(Modifier.fillMaxWidth().padding(top = 48.dp), horizontalAlignment = Alignment.CenterHorizontally) {
                        BuddyFace("happy", 120.dp)
                        Gap(16.dp)
                        Text("No hay tareas", style = MaterialTheme.typography.titleMedium)
                        Text(
                            "Añade recordatorios, cosas por hacer o estudiar un poquito de TSO...\nSRAND te avisará a su hora.",
                            color = Muted, style = MaterialTheme.typography.bodySmall,
                        )
                    }
                }
            }
            items(open, key = { it.id }) { t -> TaskRow(t, vm) { editing = t } }
            if (done.isNotEmpty()) {
                item { Text("Hechas", color = Muted, modifier = Modifier.padding(top = 12.dp)) }
                items(done, key = { it.id }) { t -> TaskRow(t, vm) { editing = t } }
            }
        }
        ExtendedFloatingActionButton(
            onClick = { editing = Task() },
            modifier = Modifier.align(Alignment.BottomEnd).padding(16.dp),
        ) { Text("＋ Nueva tarea") }
    }
    editing?.let { t ->
        TaskEditor(t, onDismiss = { editing = null }, onSave = { vm.saveTask(it); editing = null },
            onDelete = if (t.id != 0) ({ vm.deleteTask(t.id); editing = null }) else null)
    }
}

@Composable
private fun TaskRow(t: Task, vm: AppViewModel, onEdit: () -> Unit) {
    var menu by remember { mutableStateOf(false) }
    Section(null, Modifier.clickable(onClick = onEdit)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Checkbox(checked = t.done, onCheckedChange = { if (it) vm.completeTask(t.id) else vm.reopenTask(t) })
            Column(Modifier.weight(1f)) {
                Text(
                    t.title, fontWeight = FontWeight.Medium,
                    textDecoration = if (t.done) TextDecoration.LineThrough else null,
                    color = if (t.done) Muted else MaterialTheme.colorScheme.onSurface,
                )
                Text(describe(t), style = MaterialTheme.typography.bodySmall, color = if (t.pending) Blush else Muted)
            }
            if (!t.done && t.type != "todo") {
                Box {
                    TextButton(onClick = { menu = true }) { Text("⏰") }
                    DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                        listOf(10, 30, 60).forEach { m ->
                            DropdownMenuItem(
                                text = { Text("Recuérdamelo en ${if (m == 60) "1 hora" else "$m min"}") },
                                onClick = { menu = false; vm.snoozeTask(t.id, m) },
                            )
                        }
                    }
                }
            }
        }
    }
}

private fun describe(t: Task): String {
    val rep = when (t.type) {
        "todo" -> "Por hacer"
        "once" -> t.date?.let { d ->
            runCatching {
                val ld = LocalDate.parse(d)
                "${ld.dayOfMonth}/${ld.monthValue}/${ld.year}"
            }.getOrDefault(d)
        }.orEmpty() + " · " + (t.time ?: "")
        "daily" -> "Cada día · ${t.time}"
        "weekly" -> t.days.sorted().joinToString(" ") { DAY_LONG[(it - 1).coerceIn(0, 6)] } + " · ${t.time}"
        else -> t.type
    }
    val tail = when {
        t.pending -> " · ¡avisando ahora!"
        !t.done && t.next != null && t.type != "once" -> " · próxima ${whenText(t.next)}"
        else -> ""
    }
    return rep + (if (t.type != "todo" && !t.remind) " · sin aviso" else "") + tail
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun TaskEditor(task: Task, onDismiss: () -> Unit, onSave: (Task) -> Unit, onDelete: (() -> Unit)?) {
    var t by remember { mutableStateOf(task) }
    var pickDate by remember { mutableStateOf(false) }
    var pickTime by remember { mutableStateOf(false) }
    var confirmDelete by remember { mutableStateOf(false) }
    val types = listOf("todo" to "Sin hora", "once" to "Un día", "daily" to "Diaria", "weekly" to "Semanal")

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(if (task.id == 0) "Nueva tarea" else "Editar tarea") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                OutlinedTextField(
                    t.title, { t = t.copy(title = it.take(63)) },
                    label = { Text("¿Qué hay que hacer?") }, modifier = Modifier.fillMaxWidth(),
                )
                SingleChoiceSegmentedButtonRow(Modifier.fillMaxWidth()) {
                    types.forEachIndexed { i, (k, label) ->
                        SegmentedButton(
                            selected = t.type == k,
                            onClick = {
                                t = t.copy(
                                    type = k,
                                    time = if (k != "todo") t.time ?: "09:00" else t.time,
                                    date = if (k == "once") t.date ?: LocalDate.now().toString() else t.date,
                                    days = if (k == "weekly" && t.days.isEmpty()) listOf(LocalDate.now().dayOfWeek.value) else t.days,
                                )
                            },
                            shape = SegmentedButtonDefaults.itemShape(i, types.size),
                            icon = {}, // sin el ✓: no cabe el texto
                            label = { Text(label, style = MaterialTheme.typography.labelSmall, maxLines = 1) },
                        )
                    }
                }
                if (t.type == "weekly") {
                    FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                        (1..7).forEach { d ->
                            FilterChip(
                                selected = d in t.days,
                                onClick = { t = t.copy(days = if (d in t.days) t.days - d else t.days + d) },
                                label = { Text(DAY_SHORT[d - 1]) },
                            )
                        }
                    }
                }
                if (t.type != "todo") {
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        if (t.type == "once") {
                            OutlinedButton(onClick = { pickDate = true }) { Text("📅 " + (t.date ?: "Fecha")) }
                        }
                        OutlinedButton(onClick = { pickTime = true }) { Text("🕑 " + (t.time ?: "Hora")) }
                    }
                    SwitchRow("Avisar a esa hora", t.remind, "SRAND pondrá cara de sorpresa y te lo enseñará") {
                        t = t.copy(remind = it)
                    }
                }
                if (onDelete != null) {
                    TextButton(onClick = { confirmDelete = true }) { Text("Borrar tarea", color = Blush) }
                }
            }
        },
        confirmButton = {
            TextButton(
                onClick = { onSave(t) },
                enabled = t.title.isNotBlank() && !(t.type == "weekly" && t.days.isEmpty()),
            ) { Text("Guardar") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancelar") } },
    )

    if (pickDate) {
        val init = t.date?.let { runCatching { LocalDate.parse(it) }.getOrNull() } ?: LocalDate.now()
        val st = rememberDatePickerState(initialSelectedDateMillis = init.atStartOfDay(ZoneOffset.UTC).toInstant().toEpochMilli())
        DatePickerDialog(
            onDismissRequest = { pickDate = false },
            confirmButton = {
                TextButton(onClick = {
                    st.selectedDateMillis?.let {
                        t = t.copy(date = Instant.ofEpochMilli(it).atZone(ZoneOffset.UTC).toLocalDate().toString())
                    }
                    pickDate = false
                }) { Text("Aceptar") }
            },
            dismissButton = { TextButton(onClick = { pickDate = false }) { Text("Cancelar") } },
        ) { DatePicker(st) }
    }
    if (pickTime) {
        val cur = t.time?.split(":")?.let { (it[0].toIntOrNull() ?: 9) * 60 + (it.getOrNull(1)?.toIntOrNull() ?: 0) } ?: 540
        TimeDialog(cur, onOk = { t = t.copy(time = hhmm(it)) }, onDismiss = { pickTime = false })
    }
    if (confirmDelete && onDelete != null) {
        ConfirmDialog("¿Borrar la tarea?", "“${t.title}” desaparecerá de SRAND.", "Borrar", onDelete) { confirmDelete = false }
    }
}
