package com.deskbuddy.app.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AssistChip
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import com.deskbuddy.app.AppViewModel
import com.deskbuddy.app.UiState
import com.deskbuddy.app.data.EXPRESSIONS
import com.deskbuddy.app.data.robotText

/** Pestaña "Mensajes": escribir algo en la pantalla del robot y cambiarle la cara. */
@Composable
fun MessageScreen(ui: UiState, vm: AppViewModel) {
    var text by remember { mutableStateOf("") }
    var expr by remember { mutableStateOf("love") }
    var quick by remember { mutableStateOf(vm.quickMessages) }
    var seconds by remember { mutableIntStateOf(10) }

    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Section("Enviar un mensaje") {
            Text(
                "Se queda en la pantalla de SRAND hasta que lo lean y lo toquen.",
                style = MaterialTheme.typography.bodySmall, color = Muted,
            )
            OutlinedTextField(
                text, { text = it.take(150) }, Modifier.fillMaxWidth(),
                label = { Text("Mensaje") }, minLines = 2,
                supportingText = { Text("${text.length}/150") },
            )
            val preview = robotText(text)
            if (text.isNotBlank() && preview != text.trim()) {
                Text(
                    "SRAND no sabe dibujar emojis; se verá así: “$preview”",
                    style = MaterialTheme.typography.bodySmall, color = Blush,
                )
            }
            Text("Con cara de…", color = Muted)
            ExpressionPicker(expr) { expr = it }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(onClick = { vm.sendMessage(text, expr); text = "" }, enabled = text.isNotBlank() && ui.online) {
                    Text("Enviar 💌")
                }
                if (ui.state?.message != null) OutlinedButton(onClick = vm::clearMessage) { Text("Quitar el actual") }
            }
        }

        Section("Mensajes rápidos") {
            FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                quick.forEach { q ->
                    AssistChip(onClick = { vm.sendMessage(q, expr) }, label = { Text(q) })
                }
            }
            Row {
                TextButton(onClick = {
                    val t = robotText(text)
                    if (t.isNotBlank() && t !in quick) { quick = quick + t; vm.quickMessages = quick }
                }, enabled = text.isNotBlank()) { Text("Guardar el texto como rápido") }
                if (quick.isNotEmpty()) TextButton(onClick = {
                    quick = quick.dropLast(1); vm.quickMessages = quick
                }) { Text("Quitar el último") }
            }
        }

        Section("Ponerle una cara") {
            Text("Toca una cara y SRAND la pondrá durante unos segundos.", style = MaterialTheme.typography.bodySmall, color = Muted)
            SliderRow("Duración", seconds, 3..60, 1, { "$it s" }) { seconds = it }
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                EXPRESSIONS.forEach { (k, label) ->
                    Column(
                        Modifier.width(96.dp).background(Surface2, RoundedCornerShape(14.dp))
                            .clickable(enabled = ui.online) { vm.expression(k, seconds) }.padding(8.dp),
                        horizontalAlignment = Alignment.CenterHorizontally,
                    ) {
                        BuddyFace(k, 64.dp)
                        Text(label, style = MaterialTheme.typography.labelSmall)
                    }
                }
            }
        }
    }
}

@Composable
fun ExpressionPicker(selected: String, onPick: (String) -> Unit) {
    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        EXPRESSIONS.forEach { (k, label) ->
            val sel = k == selected
            Column(
                Modifier.width(72.dp)
                    .border(BorderStroke(if (sel) 2.dp else 1.dp, if (sel) Eye else Surface2), RoundedCornerShape(12.dp))
                    .clickable { onPick(k) }.padding(6.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                BuddyFace(k, 44.dp)
                Text(label, style = MaterialTheme.typography.labelSmall, fontFamily = FontFamily.Default, maxLines = 1)
            }
        }
    }
}
