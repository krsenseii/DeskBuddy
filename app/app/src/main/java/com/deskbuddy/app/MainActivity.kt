package com.deskbuddy.app

import android.Manifest
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import com.deskbuddy.app.data.Prefs
import com.deskbuddy.app.ui.WelcomeScreen
import androidx.compose.ui.text.font.FontWeight
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.deskbuddy.app.ui.Bg
import com.deskbuddy.app.ui.Blush
import com.deskbuddy.app.ui.DeskBuddyTheme
import com.deskbuddy.app.ui.Eye
import com.deskbuddy.app.ui.HomeScreen
import com.deskbuddy.app.ui.MessageScreen
import com.deskbuddy.app.ui.Muted
import com.deskbuddy.app.ui.PomodoroScreen
import com.deskbuddy.app.ui.SettingsScreen
import com.deskbuddy.app.ui.SetupScreen
import com.deskbuddy.app.ui.TasksScreen

class MainActivity : ComponentActivity() {
    private val vm: AppViewModel by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        setContent { DeskBuddyTheme { Root(vm) } }
    }

    override fun onStart() {
        super.onStart()
        vm.onForeground()
    }

    override fun onStop() {
        vm.onBackground()
        super.onStop()
    }
}

private val TABS = listOf("🏠" to "Inicio", "✅" to "Tareas", "🍅" to "Pomodoro", "💌" to "Mensajes", "⚙️" to "Ajustes")

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun Root(vm: AppViewModel) {
    // Primera vez que se abre la app: mensaje de bienvenida (textos en res/values/strings.xml)
    val ctx = LocalContext.current.applicationContext
    val prefs = remember { Prefs(ctx) }
    var welcome by rememberSaveable { mutableStateOf(!prefs.welcomeSeen) }
    if (welcome) {
        WelcomeScreen { prefs.welcomeSeen = true; welcome = false }
        return
    }
    val ui by vm.ui.collectAsStateWithLifecycle()
    val toast by vm.toast.collectAsStateWithLifecycle()
    val snack = remember { SnackbarHostState() }
    var tab by rememberSaveable { mutableIntStateOf(0) }

    val notifLauncher = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {}
    val askNotif = {
        if (Build.VERSION.SDK_INT >= 33) notifLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
    }
    // Al emparejar por primera vez pedimos permiso para las notificaciones
    LaunchedEffect(ui.paired) { if (ui.paired) askNotif() }
    LaunchedEffect(toast) {
        toast?.let { snack.showSnackbar(it); vm.toastShown() }
    }

    Scaffold(
        containerColor = Bg,
        snackbarHost = { SnackbarHost(snack) },
        topBar = {
            if (ui.paired) TopAppBar(
                title = {
                    Text(
                        if (tab == 0) ui.deviceName else TABS[tab].second,
                        fontWeight = FontWeight.Bold,
                    )
                },
                actions = {
                    Text(
                        if (ui.online) "● en línea  " else if (ui.connecting) "○ conectando  " else "○ sin conexión  ",
                        color = if (ui.online) Eye else if (ui.connecting) Muted else Blush,
                        style = MaterialTheme.typography.labelMedium,
                    )
                },
                colors = TopAppBarDefaults.topAppBarColors(containerColor = Bg),
            )
        },
        bottomBar = {
            if (ui.paired) NavigationBar {
                TABS.forEachIndexed { i, (icon, label) ->
                    NavigationBarItem(
                        selected = tab == i, onClick = { tab = i },
                        icon = { Text(icon) }, label = { Text(label) },
                    )
                }
            }
        },
    ) { pad ->
        Box(Modifier.padding(pad)) {
            if (!ui.paired) {
                SetupScreen(ui, vm)
            } else when (tab) {
                0 -> HomeScreen(ui, vm) { tab = it }
                1 -> TasksScreen(ui, vm)
                2 -> PomodoroScreen(ui, vm)
                3 -> MessageScreen(ui, vm)
                else -> SettingsScreen(ui, vm, askNotif)
            }
        }
    }
}
