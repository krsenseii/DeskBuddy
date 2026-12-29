package com.deskbuddy.app.data

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL

/** Error devuelto por el robot ({"ok":false,"error":"..."}) o de red (code = 0). */
class ApiException(val code: Int, val error: String) : IOException(error) {
    /** Texto amable para enseñar al usuario. */
    val friendly: String
        get() = when (error) {
            "not_paired" -> "La app ya no está emparejada. Vuelve a emparejarla."
            "wrong_pin" -> "Código incorrecto. Revisa la pantalla de SRAND."
            "pin_expired" -> "El código ha caducado. Pide uno nuevo."
            "too_many_attempts" -> "Demasiados intentos. Pide un código nuevo."
            "too_many_tasks" -> "SRAND ya tiene el máximo de tareas (40)."
            "missing_title" -> "La tarea necesita un título."
            "missing_date" -> "Elige una fecha."
            "missing_days" -> "Elige al menos un día de la semana."
            "network" -> "No encuentro a SRAND. ¿Estáis en la misma WiFi?"
            else -> "Error: $error"
        }
}

/**
 * Cliente HTTP muy sencillo para la API REST del robot.
 * Usa solo lo que trae Android (HttpURLConnection + org.json): sin librerías extra.
 */
class DeskBuddyApi(private val host: String, private val token: String?) {

    private suspend fun call(method: String, path: String, body: JSONObject? = null): String =
        withContext(Dispatchers.IO) {
            val conn = try {
                (URL("http://$host$path").openConnection() as HttpURLConnection)
            } catch (e: Exception) {
                throw ApiException(0, "network")
            }
            try {
                conn.requestMethod = method
                conn.connectTimeout = 4000
                conn.readTimeout = 6000
                conn.setRequestProperty("Accept", "application/json")
                if (token != null) conn.setRequestProperty("Authorization", "Bearer $token")
                if (body != null) {
                    val bytes = body.toString().toByteArray(Charsets.UTF_8)
                    conn.doOutput = true
                    conn.setRequestProperty("Content-Type", "application/json; charset=utf-8")
                    conn.setFixedLengthStreamingMode(bytes.size)
                    conn.outputStream.use { it.write(bytes) }
                }
                val code = conn.responseCode
                val stream = if (code in 200..299) conn.inputStream else conn.errorStream
                val text = stream?.bufferedReader(Charsets.UTF_8)?.use { it.readText() } ?: ""
                if (code !in 200..299) {
                    val err = runCatching { JSONObject(text).optString("error") }.getOrNull()
                    throw ApiException(code, if (err.isNullOrBlank()) "http_$code" else err)
                }
                text
            } catch (e: ApiException) {
                throw e
            } catch (e: Exception) {
                throw ApiException(0, "network")
            } finally {
                conn.disconnect()
            }
        }

    private suspend fun obj(method: String, path: String, body: JSONObject? = null) =
        JSONObject(call(method, path, body).ifBlank { "{}" })

    /* --- Sin emparejar --- */
    suspend fun info() = parseInfo(obj("GET", "/api/info"))
    suspend fun requestPin() { obj("POST", "/api/pair", JSONObject()) }
    suspend fun pair(pin: String): String = obj("POST", "/api/pair", JSONObject().put("pin", pin)).getString("token")

    /* --- Estado y ajustes --- */
    suspend fun state() = parseState(obj("GET", "/api/state"))
    suspend fun settings() = parseSettings(obj("GET", "/api/settings"))
    suspend fun saveSettings(s: Settings) = parseSettings(obj("PUT", "/api/settings", s.toJson()))

    /* --- Tareas --- */
    suspend fun tasks() = parseTasks(JSONArray(call("GET", "/api/tasks")))
    suspend fun addTask(t: Task) = parseTask(obj("POST", "/api/tasks", t.toJson()))
    suspend fun updateTask(t: Task) = parseTask(obj("PUT", "/api/tasks/${t.id}", t.toJson()))
    suspend fun deleteTask(id: Int) { obj("DELETE", "/api/tasks/$id") }
    suspend fun completeTask(id: Int) = parseTask(obj("POST", "/api/tasks/$id/done", JSONObject()))
    suspend fun snoozeTask(id: Int, minutes: Int) =
        parseTask(obj("POST", "/api/tasks/$id/snooze", JSONObject().put("minutes", minutes)))

    /* --- Pomodoro --- */
    suspend fun pomodoro(action: String) { obj("POST", "/api/pomodoro", JSONObject().put("action", action)) }

    /* --- Mensajes y caritas --- */
    suspend fun sendMessage(text: String, expression: String) {
        obj("POST", "/api/message", JSONObject().put("text", text).put("expression", expression))
    }
    suspend fun clearMessage() { obj("DELETE", "/api/message") }
    suspend fun expression(expr: String, seconds: Int) {
        obj("POST", "/api/expression", JSONObject().put("expression", expr).put("seconds", seconds))
    }

    /* --- Sistema --- */
    suspend fun syncTime(epoch: Long, tz: String?) {
        val o = JSONObject().put("epoch", epoch)
        if (!tz.isNullOrBlank()) o.put("tz", tz)
        obj("POST", "/api/time", o)
    }
    suspend fun identify() { obj("POST", "/api/identify", JSONObject()) }
    suspend fun reboot() { obj("POST", "/api/reboot", JSONObject()) }
    suspend fun forgetWifi() { obj("POST", "/api/wifi/forget", JSONObject()) }
    suspend fun factoryReset() { obj("POST", "/api/factory_reset", JSONObject()) }
    suspend fun unpair() { obj("POST", "/api/unpair", JSONObject()) }
}
