package com.deskbuddy.app

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.deskbuddy.app.data.ApiException
import com.deskbuddy.app.data.DeskBuddyApi
import com.deskbuddy.app.data.DeviceState
import com.deskbuddy.app.data.FoundDevice
import com.deskbuddy.app.data.Prefs
import com.deskbuddy.app.data.Settings
import com.deskbuddy.app.data.Task
import com.deskbuddy.app.data.TimeZones
import com.deskbuddy.app.data.discoverDevices
import com.deskbuddy.app.data.robotText
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withTimeoutOrNull

/** Todo lo que pinta la interfaz sale de aquí. */
data class UiState(
    val paired: Boolean = false,
    val deviceName: String = "SRAND",
    val online: Boolean = false,
    val connecting: Boolean = true,
    val state: DeviceState? = null,
    val tasks: List<Task> = emptyList(),
    val settings: Settings? = null,
    val found: List<FoundDevice> = emptyList(),
    val searching: Boolean = false,
    val pairHost: String? = null,      // robot con el que estamos emparejando
    val pairName: String = "",
    val pinRequested: Boolean = false,
    val busy: Boolean = false,
)

class AppViewModel(app: Application) : AndroidViewModel(app) {
    private val prefs = Prefs(app)
    private val _ui = MutableStateFlow(UiState(paired = prefs.isPaired, deviceName = prefs.deviceName))
    val ui: StateFlow<UiState> = _ui.asStateFlow()

    /** Mensajes cortos para el usuario (se muestran en una barra abajo). */
    private val _toast = MutableStateFlow<String?>(null)
    val toast: StateFlow<String?> = _toast.asStateFlow()
    fun toastShown() { _toast.value = null }
    private fun say(s: String) { _toast.value = s }

    private var pollJob: Job? = null
    private var searchJob: Job? = null
    private var fails = 0
    private var polls = 0

    private fun api() = DeskBuddyApi(prefs.host ?: "0.0.0.0", prefs.token)

    /* ======================= Ciclo de vida ======================= */

    /** La app pasa a primer plano: sincroniza todo y empieza a refrescar el estado. */
    fun onForeground() {
        if (!prefs.isPaired) {
            startSearch()
            return
        }
        pollJob?.cancel()
        pollJob = viewModelScope.launch {
            fullRefresh()
            while (true) {
                delay(if (_ui.value.online) 2000 else 5000)
                refreshState()
            }
        }
    }

    fun onBackground() {
        pollJob?.cancel()
        searchJob?.cancel()
    }

    /** Pide todo al robot: hora, estado, tareas y ajustes. */
    fun fullRefresh() = viewModelScope.launch {
        _ui.update { it.copy(connecting = true) }
        try {
            val a = api()
            val tz = if (prefs.autoTimezone) TimeZones.posixFor() else null
            runCatching { a.syncTime(System.currentTimeMillis() / 1000, tz) }
                .onFailure { if (it is ApiException && it.code != 0) throw it }
            val st = a.state()
            val tasks = a.tasks()
            val settings = a.settings()
            prefs.deviceName = settings.name
            Reminders.reschedule(getApplication(), tasks)
            fails = 0
            _ui.update {
                it.copy(online = true, connecting = false, state = st, tasks = tasks,
                    settings = settings, deviceName = settings.name)
            }
        } catch (e: ApiException) {
            handleError(e)
        }
    }

    private suspend fun refreshState() {
        try {
            val st = api().state()
            val before = _ui.value.state
            val wasOnline = _ui.value.online
            fails = 0
            polls++
            _ui.update { it.copy(online = true, connecting = false, state = st) }
            // Si algo ha cambiado en el robot (tarea hecha desde el propio robot, etc.) recargamos
            if (before == null || !wasOnline || before.pendingTasks != st.pendingTasks || polls % 15 == 0) reloadTasks()
        } catch (e: ApiException) {
            handleError(e)
        }
    }

    private suspend fun reloadTasks() {
        runCatching { api().tasks() }.onSuccess { t ->
            _ui.update { it.copy(tasks = t) }
            Reminders.reschedule(getApplication(), t)
        }
    }

    private suspend fun handleError(e: ApiException) {
        if (e.code == 401) {
            say("SRAND ha olvidado esta app. Empareja de nuevo.")
            forgetLocal()
            return
        }
        fails++
        _ui.update { it.copy(online = false, connecting = false) }
        // Si no responde, quizá el router le ha dado otra IP: lo buscamos por la red
        if (e.code == 0 && fails % 3 == 1) relocate()
    }

    private suspend fun relocate() {
        val id = prefs.deviceId ?: return
        val dev = withTimeoutOrNull(6000) {
            discoverDevices(getApplication()).first { it.id == id }
        }
        if (dev != null && dev.host != prefs.host) prefs.host = dev.host
    }

    /* ======================= Emparejar ======================= */

    fun startSearch() {
        searchJob?.cancel()
        _ui.update { it.copy(found = emptyList(), searching = true) }
        searchJob = viewModelScope.launch {
            withTimeoutOrNull(20000) {
                discoverDevices(getApplication()).collect { d ->
                    _ui.update { s -> s.copy(found = (s.found.filter { it.id != d.id } + d)) }
                }
            }
            _ui.update { it.copy(searching = false) }
        }
    }

    /** Elegimos un robot (encontrado o escrito a mano) y pedimos que enseñe un PIN. */
    fun choose(host: String) = viewModelScope.launch {
        val h = host.trim().removePrefix("http://").trimEnd('/')
        if (h.isBlank()) return@launch
        _ui.update { it.copy(busy = true) }
        try {
            val a = DeskBuddyApi(h, null)
            val info = a.info()
            a.requestPin()
            prefs.deviceId = info.id
            _ui.update { it.copy(pairHost = h, pairName = info.name, pinRequested = true, busy = false) }
        } catch (e: ApiException) {
            _ui.update { it.copy(busy = false) }
            say(if (e.code == 0) "No encuentro a SRAND en $h" else e.friendly)
        }
    }

    fun newPin() = _ui.value.pairHost?.let { choose(it) }

    fun cancelPairing() = _ui.update { it.copy(pairHost = null, pinRequested = false) }

    fun pair(pin: String) = viewModelScope.launch {
        val host = _ui.value.pairHost ?: return@launch
        _ui.update { it.copy(busy = true) }
        try {
            val token = DeskBuddyApi(host, null).pair(pin.trim())
            prefs.host = host
            prefs.token = token
            prefs.deviceName = _ui.value.pairName
            searchJob?.cancel()
            _ui.update { it.copy(paired = true, busy = false, pairHost = null, pinRequested = false, deviceName = prefs.deviceName) }
            say("¡Emparejado! Hola, ${prefs.deviceName} 👋")
            onForeground()
        } catch (e: ApiException) {
            _ui.update { it.copy(busy = false) }
            say(e.friendly)
            if (e.error == "too_many_attempts" || e.error == "pin_expired") {
                _ui.update { it.copy(pinRequested = false) }
            }
        }
    }

    private fun forgetLocal() {
        pollJob?.cancel()
        prefs.forgetDevice()
        Reminders.reschedule(getApplication(), emptyList())
        _ui.value = UiState(paired = false, connecting = false)
        startSearch()
    }

    /* ======================= Acciones ======================= */

    /** Ejecuta una llamada al robot mostrando errores de forma amable. */
    private fun act(ok: String? = null, block: suspend (DeskBuddyApi) -> Unit) = viewModelScope.launch {
        try {
            block(api())
            ok?.let(::say)
            refreshState()
        } catch (e: ApiException) {
            say(e.friendly)
            if (e.code == 401) forgetLocal()
        }
    }

    fun pomodoro(action: String) = act { it.pomodoro(action) }

    fun sendMessage(text: String, expr: String) {
        val t = robotText(text)
        if (t.isBlank()) { say("Escribe algo que SRAND pueda mostrar"); return }
        act("Mensaje enviado 💌") { it.sendMessage(t.take(150), expr) }
    }

    fun clearMessage() = act("Mensaje quitado") { it.clearMessage() }
    fun expression(e: String, seconds: Int) = act { it.expression(e, seconds) }
    fun identify() = act("Mira a SRAND 👀") { it.identify() }

    fun saveTask(t: Task) = act(if (t.id == 0) "Tarea creada" else "Tarea guardada") { a ->
        val clean = t.copy(title = robotText(t.title).take(63))
        if (clean.id == 0) a.addTask(clean) else a.updateTask(clean)
        reloadTasks()
    }

    fun deleteTask(id: Int) = act("Tarea borrada") { it.deleteTask(id); reloadTasks() }
    fun completeTask(id: Int) = act { it.completeTask(id); reloadTasks() }
    fun reopenTask(t: Task) = act { it.updateTask(t.copy(done = false)); reloadTasks() }
    fun snoozeTask(id: Int, min: Int) = act("Te lo recuerdo en $min min") { it.snoozeTask(id, min); reloadTasks() }

    fun saveSettings(s: Settings, msg: String? = "Guardado") = act(msg) { a ->
        val saved = a.saveSettings(s.copy(name = robotText(s.name).take(23).ifBlank { "SRAND" }))
        prefs.deviceName = saved.name
        _ui.update { it.copy(settings = saved, deviceName = saved.name) }
    }

    /** Cambio local inmediato (p. ej. mientras se arrastra un deslizador) sin enviarlo aún. */
    fun editSettings(f: (Settings) -> Settings) = _ui.update { s -> s.copy(settings = s.settings?.let(f)) }

    var autoTimezone: Boolean
        get() = prefs.autoTimezone
        set(v) { prefs.autoTimezone = v; if (v) fullRefresh() }

    var phoneReminders: Boolean
        get() = prefs.phoneReminders
        set(v) { prefs.phoneReminders = v; Reminders.reschedule(getApplication(), _ui.value.tasks) }

    var quickMessages: List<String>
        get() = prefs.quickMessages
        set(v) { prefs.quickMessages = v }

    val host get() = prefs.host

    fun reboot() = act("Reiniciando…") { it.reboot() }
    fun forgetWifi() = act("SRAND olvidará la WiFi y abrirá su asistente") { it.forgetWifi() }

    fun unpair() = viewModelScope.launch {
        try { api().unpair() } catch (_: ApiException) { }
        forgetLocal()
    }

    fun factoryReset() = viewModelScope.launch {
        val ok = runCatching { api().factoryReset() }.isSuccess
        forgetLocal()
        say(if (ok) "SRAND restaurado de fábrica" else "No he podido hablar con SRAND; se ha olvidado en la app")
    }
}
