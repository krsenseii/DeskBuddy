package com.deskbuddy.app.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.deskbuddy.app.AppViewModel
import com.deskbuddy.app.UiState

/** Primera vez: buscar el robot en la WiFi y emparejar con el PIN que sale en su pantalla. */
@Composable
fun SetupScreen(ui: UiState, vm: AppViewModel) {
    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(20.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Gap(24.dp)
        BuddyFace(if (ui.pinRequested) "curious" else "happy", 160.dp)
        Text("¡Hola!", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold)
        if (ui.pinRequested) PinStep(ui, vm) else SearchStep(ui, vm)
    }
}

@Composable
private fun SearchStep(ui: UiState, vm: AppViewModel) {
    Text(
        "Vamos a buscar a SRAND. El móvil tiene que estar conectado a la misma WiFi que SRAND.",
        textAlign = TextAlign.Center, color = Muted,
    )
    Section("SRAND en tu WiFi") {
        if (ui.found.isEmpty()) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (ui.searching) {
                    CircularProgressIndicator(Modifier.size(20.dp), strokeWidth = 2.dp)
                    HGap(12.dp)
                    Text("Buscando…", color = Muted)
                } else {
                    Text("Todavía no encuentro a SRAND.", color = Muted)
                }
            }
        }
        ui.found.forEach { d ->
            Row(
                Modifier.fillMaxWidth().clickable(enabled = !ui.busy) { vm.choose(d.host) }.padding(vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                BuddyFace("neutral", 40.dp)
                HGap(12.dp)
                Column(Modifier.weight(1f)) {
                    Text(d.name, fontWeight = FontWeight.SemiBold)
                    Text(d.host, style = MaterialTheme.typography.bodySmall, color = Muted)
                }
                Text("Conectar ›", color = Eye)
            }
            HorizontalDivider()
        }
        if (!ui.searching) TextButton(onClick = vm::startSearch) { Text("Buscar otra vez") }
    }

    var manual by remember { mutableStateOf("") }
    Section("¿No aparece?") {
        Text(
            "Toca a SRAND una vez y ve tocando para pasar tarjetas: la última enseña su IP. Escríbela aquí:",
            style = MaterialTheme.typography.bodySmall, color = Muted,
        )
        Row(verticalAlignment = Alignment.CenterVertically) {
            OutlinedTextField(
                manual, { manual = it }, Modifier.weight(1f),
                placeholder = { Text("192.168.1.50") }, singleLine = true,
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Uri),
            )
            HGap()
            Button(onClick = { vm.choose(manual) }, enabled = manual.isNotBlank() && !ui.busy) { Text("Ir") }
        }
    }
    Section("¿SRAND enseña un código QR?") {
        Text(
            "Eso es que todavía no conoce tu WiFi. Escanea el QR con la cámara del móvil, " +
                "elige tu red, escribe la contraseña y espera a que SRAND sonría. Después vuelve aquí.",
            style = MaterialTheme.typography.bodySmall, color = Muted,
        )
    }
}

@Composable
private fun PinStep(ui: UiState, vm: AppViewModel) {
    var pin by remember { mutableStateOf("") }
    Text(
        "${ui.pairName} está enseñando un código de 6 cifras en su pantalla. Escríbelo aquí:",
        textAlign = TextAlign.Center, color = Muted,
    )
    OutlinedTextField(
        pin, { pin = it.filter(Char::isDigit).take(6) },
        textStyle = MaterialTheme.typography.headlineMedium.copy(textAlign = TextAlign.Center, letterSpacing = 8.sp),
        singleLine = true,
        keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.NumberPassword),
        modifier = Modifier.fillMaxWidth(),
    )
    Button(
        onClick = { vm.pair(pin) }, enabled = pin.length == 6 && !ui.busy,
        modifier = Modifier.fillMaxWidth(),
    ) { Text(if (ui.busy) "Comprobando…" else "Emparejar") }
    Row {
        OutlinedButton(onClick = { pin = ""; vm.newPin() }) { Text("Pedir otro código") }
        HGap()
        TextButton(onClick = vm::cancelPairing) { Text("Volver") }
    }
}
