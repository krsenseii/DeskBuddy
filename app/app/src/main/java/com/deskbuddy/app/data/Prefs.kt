package com.deskbuddy.app.data

import android.content.Context
import org.json.JSONArray

/** Datos guardados en el móvil: a qué robot nos conectamos y con qué llave (token). */
class Prefs(context: Context) {
    private val sp = context.getSharedPreferences("deskbuddy", Context.MODE_PRIVATE)

    var host: String?
        get() = sp.getString("host", null)
        set(v) = sp.edit().putString("host", v).apply()

    /** Identificador del robot (sufijo de su MAC), para reencontrarlo si cambia de IP. */
    var deviceId: String?
        get() = sp.getString("device_id", null)
        set(v) = sp.edit().putString("device_id", v).apply()

    var deviceName: String
        get() = sp.getString("device_name", "SRAND") ?: "SRAND"
        set(v) = sp.edit().putString("device_name", v).apply()

    var token: String?
        get() = sp.getString("token", null)
        set(v) = sp.edit().putString("token", v).apply()

    /** Si es true, la app manda al robot la zona horaria del móvil al conectar. */
    var autoTimezone: Boolean
        get() = sp.getBoolean("auto_tz", true)
        set(v) = sp.edit().putBoolean("auto_tz", v).apply()

    /** Avisos en el móvil además de en el robot. */
    var phoneReminders: Boolean
        get() = sp.getBoolean("phone_reminders", true)
        set(v) = sp.edit().putBoolean("phone_reminders", v).apply()

    /** Copia de las tareas para poder reprogramar las alarmas tras reiniciar el móvil. */
    var cachedTasks: List<Task>
        get() = runCatching { parseTasks(JSONArray(sp.getString("tasks", "[]"))) }.getOrDefault(emptyList())
        set(v) {
            val a = JSONArray()
            v.forEach { t -> a.put(t.toJson().put("id", t.id).also { o -> t.next?.let { o.put("next", it) } }) }
            sp.edit().putString("tasks", a.toString()).apply()
        }

    /** Mensajes rápidos favoritos para enviar al robot. */
    var quickMessages: List<String>
        get() = runCatching {
            val a = JSONArray(sp.getString("quick", null) ?: DEFAULT_QUICK)
            List(a.length()) { a.getString(it) }
        }.getOrDefault(emptyList())
        set(v) = sp.edit().putString("quick", JSONArray(v).toString()).apply()

    fun forgetDevice() {
        sp.edit().remove("host").remove("token").remove("device_id").remove("tasks").apply()
    }

    /** Si ya se ha enseñado el mensaje de bienvenida (no se borra al desemparejar). */
    var welcomeSeen: Boolean
        get() = sp.getBoolean("welcome_seen", false)
        set(v) = sp.edit().putBoolean("welcome_seen", v).apply()

    val isPaired get() = host != null && token != null

    companion object {
        private val DEFAULT_QUICK = JSONArray(
            listOf("Te quiero ♥", "¡Mucho ánimo!", "¡Bien hecho!", "Bebe agua", "Descansa un poco", "¡Buenas noches!")
        ).toString()
    }
}
