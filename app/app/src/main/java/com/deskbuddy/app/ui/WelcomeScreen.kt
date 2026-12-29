package com.deskbuddy.app.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.deskbuddy.app.R

/**
 * Mensaje de bienvenida que sale solo la primera vez que se abre la app.
 * Los textos están en res/values/strings.xml (welcome_title, welcome_text, welcome_button).
 */
@Composable
fun WelcomeScreen(onDone: () -> Unit) {
    Column(
        Modifier.fillMaxSize().safeDrawingPadding().verticalScroll(rememberScrollState()).padding(28.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        BuddyFace("happy", 160.dp)
        Gap(28.dp)
        Text(
            stringResource(R.string.welcome_title),
            style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Bold,
            color = Blush, textAlign = TextAlign.Center,
        )
        Gap(20.dp)
        Text(
            stringResource(R.string.welcome_text),
            style = MaterialTheme.typography.bodyLarge, textAlign = TextAlign.Center,
        )
        Gap(36.dp)
        Button(onClick = onDone, Modifier.fillMaxWidth()) { Text(stringResource(R.string.welcome_button)) }
    }
}
