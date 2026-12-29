package com.deskbuddy.app.data

import org.json.JSONArray
import org.json.JSONObject

/* Modelos de datos que viajan entre la app y el robot (ver docs/API.md). */

data class DeviceInfo(val name: String, val id: String, val fw: String, val authorized: Boolean)

data class PomoStats(
    val today: Int = 0,
    val total: Int = 0,
    val focusMinutes: Int = 0,
    val week: List<Int> = List(7) { 0 },
)

data class PomoState(
    val state: String = "idle",       // idle | running | paused | waiting
    val phase: String = "work",       // work | short_break | long_break
    val remaining: Int = 0,           // segundos
    val total: Int = 0,
    val doneInCycle: Int = 0,
    val every: Int = 4,
    val stats: PomoStats = PomoStats(),
)

data class WeatherNow(
    val temp: Double, val tmax: Double, val tmin: Double,
    val code: Int, val desc: String, val rainProb: Int,
)

data class DeviceState(
    val name: String = "",
    val fw: String = "",
    val time: Long = 0,
    val timeValid: Boolean = false,
    val uptime: Long = 0,
    val freeHeap: Long = 0,
    val expression: String = "neutral",
    val screen: String = "",
    val night: Boolean = false,
    val message: String? = null,
    val pendingTasks: Int = 0,
    val ssid: String = "",
    val ip: String = "",
    val rssi: Int = 0,
    val pomodoro: PomoState = PomoState(),
    val weather: WeatherNow? = null,
)

data class Task(
    val id: Int = 0,
    val title: String = "",
    val type: String = "todo",        // todo | once | daily | weekly
    val date: String? = null,         // "YYYY-MM-DD" (solo "once")
    val time: String? = null,         // "HH:MM" (todo excepto "todo")
    val days: List<Int> = emptyList(),// 1 = lunes ... 7 = domingo (solo "weekly")
    val done: Boolean = false,
    val remind: Boolean = true,
    val pending: Boolean = false,
    val next: Long? = null,           // próxima vez que avisará (epoch) o null
) {
    fun toJson(): JSONObject = JSONObject().apply {
        put("title", title)
        put("type", type)
        if (type == "once" && date != null) put("date", date)
        if (type != "todo" && time != null) put("time", time)
        if (type == "weekly") put("days", JSONArray(days))
        put("remind", remind)
        put("done", done)
    }
}

data class Countdown(val name: String, val date: String)

data class Settings(
    val name: String = "SRAND",
    val pomoWork: Int = 25,
    val pomoShort: Int = 5,
    val pomoLong: Int = 15,
    val pomoEvery: Int = 4,
    val autoBreak: Boolean = true,
    val autoWork: Boolean = false,
    val brightness: Int = 70,
    val flip: Boolean = false,
    val cardTimeout: Int = 15,
    val showSeconds: Boolean = false,
    val nightEnabled: Boolean = true,
    val nightStart: Int = 23 * 60,
    val nightEnd: Int = 7 * 60 + 30,
    val nightScreenOff: Boolean = false,
    val liveliness: Int = 60,
    val weatherEnabled: Boolean = false,
    val lat: Double = 40.4168,
    val lon: Double = -3.7038,
    val city: String = "",
    val tz: String = "",
    val countdowns: List<Countdown> = emptyList(),
) {
    fun toJson(): JSONObject = JSONObject().apply {
        put("name", name)
        put("pomodoro", JSONObject().apply {
            put("work", pomoWork); put("short", pomoShort); put("long", pomoLong)
            put("every", pomoEvery); put("auto_break", autoBreak); put("auto_work", autoWork)
        })
        put("display", JSONObject().apply {
            put("brightness", brightness); put("flip", flip)
            put("card_timeout", cardTimeout); put("show_seconds", showSeconds)
        })
        put("night", JSONObject().apply {
            put("enabled", nightEnabled); put("start", nightStart)
            put("end", nightEnd); put("screen_off", nightScreenOff)
        })
        put("liveliness", liveliness)
        put("weather", JSONObject().apply {
            put("enabled", weatherEnabled); put("lat", lat); put("lon", lon); put("city", city)
        })
        if (tz.isNotBlank()) put("tz", tz)
        put("countdowns", JSONArray().apply {
            countdowns.forEach { put(JSONObject().put("name", it.name).put("date", it.date)) }
        })
    }
}

/* ---------- Lectura de JSON (tolerante: si falta un campo se usa el valor por defecto) ---------- */

private fun JSONObject.str(k: String, def: String = "") = if (has(k) && !isNull(k)) optString(k, def) else def

fun parseInfo(o: JSONObject) = DeviceInfo(
    o.str("name", "SRAND"), o.str("id"), o.str("fw"), o.optBoolean("authorized"),
)

fun parseState(o: JSONObject): DeviceState {
    val wifi = o.optJSONObject("wifi") ?: JSONObject()
    val p = o.optJSONObject("pomodoro") ?: JSONObject()
    val st = p.optJSONObject("stats") ?: JSONObject()
    val week = st.optJSONArray("week")
    val w = o.optJSONObject("weather")
    return DeviceState(
        name = o.str("name"),
        fw = o.str("fw"),
        time = o.optLong("time"),
        timeValid = o.optBoolean("time_valid"),
        uptime = o.optLong("uptime"),
        freeHeap = o.optLong("free_heap"),
        expression = o.str("expression", "neutral"),
        screen = o.str("screen"),
        night = o.optBoolean("night"),
        message = o.str("message").ifBlank { null },
        pendingTasks = o.optInt("pending_tasks"),
        ssid = wifi.str("ssid"),
        ip = wifi.str("ip"),
        rssi = wifi.optInt("rssi"),
        pomodoro = PomoState(
            state = p.str("state", "idle"),
            phase = p.str("phase", "work"),
            remaining = p.optInt("remaining"),
            total = p.optInt("total"),
            doneInCycle = p.optInt("done_in_cycle"),
            every = p.optInt("every", 4),
            stats = PomoStats(
                today = st.optInt("today"),
                total = st.optInt("total"),
                focusMinutes = st.optInt("focus_minutes"),
                week = List(7) { i -> week?.optInt(i) ?: 0 },
            ),
        ),
        weather = w?.let {
            WeatherNow(
                it.optDouble("temp"), it.optDouble("tmax"), it.optDouble("tmin"),
                it.optInt("code"), it.str("desc"), it.optInt("rain_prob"),
            )
        },
    )
}

fun parseTask(o: JSONObject): Task {
    val d = o.optJSONArray("days")
    return Task(
        id = o.optInt("id"),
        title = o.str("title"),
        type = o.str("type", "todo"),
        date = o.str("date").ifBlank { null },
        time = o.str("time").ifBlank { null },
        days = if (d == null) emptyList() else List(d.length()) { d.optInt(it) },
        done = o.optBoolean("done"),
        remind = o.optBoolean("remind", true),
        pending = o.optBoolean("pending"),
        next = if (o.has("next") && !o.isNull("next")) o.optLong("next") else null,
    )
}

fun parseTasks(a: JSONArray) = List(a.length()) { parseTask(a.getJSONObject(it)) }

fun parseSettings(o: JSONObject): Settings {
    val p = o.optJSONObject("pomodoro") ?: JSONObject()
    val d = o.optJSONObject("display") ?: JSONObject()
    val n = o.optJSONObject("night") ?: JSONObject()
    val w = o.optJSONObject("weather") ?: JSONObject()
    val c = o.optJSONArray("countdowns") ?: JSONArray()
    val def = Settings()
    return Settings(
        name = o.str("name", def.name),
        pomoWork = p.optInt("work", def.pomoWork),
        pomoShort = p.optInt("short", def.pomoShort),
        pomoLong = p.optInt("long", def.pomoLong),
        pomoEvery = p.optInt("every", def.pomoEvery),
        autoBreak = p.optBoolean("auto_break", def.autoBreak),
        autoWork = p.optBoolean("auto_work", def.autoWork),
        brightness = d.optInt("brightness", def.brightness),
        flip = d.optBoolean("flip", def.flip),
        cardTimeout = d.optInt("card_timeout", def.cardTimeout),
        showSeconds = d.optBoolean("show_seconds", def.showSeconds),
        nightEnabled = n.optBoolean("enabled", def.nightEnabled),
        nightStart = n.optInt("start", def.nightStart),
        nightEnd = n.optInt("end", def.nightEnd),
        nightScreenOff = n.optBoolean("screen_off", def.nightScreenOff),
        liveliness = o.optInt("liveliness", def.liveliness),
        weatherEnabled = w.optBoolean("enabled", def.weatherEnabled),
        lat = w.optDouble("lat", def.lat),
        lon = w.optDouble("lon", def.lon),
        city = w.str("city"),
        tz = o.str("tz"),
        countdowns = List(c.length()) {
            val e = c.getJSONObject(it)
            Countdown(e.str("name"), e.str("date"))
        },
    )
}

/** Expresiones que entiende el robot, con su nombre en castellano para la interfaz. */
val EXPRESSIONS = listOf(
    "neutral" to "Normal", "happy" to "Feliz", "love" to "Enamorado", "excited" to "Emocionado",
    "wink" to "Guiño", "surprised" to "Sorprendido", "curious" to "Curioso", "focused" to "Concentrado",
    "suspicious" to "Sospechoso", "sad" to "Triste", "sleepy" to "Con sueño", "asleep" to "Dormido",
)

/** Emoji aproximado de cada expresión (solo para los botones de la app). */
fun expressionEmoji(e: String) = when (e) {
    "happy" -> "😊"; "love" -> "😍"; "excited" -> "🤩"; "wink" -> "😉"
    "surprised" -> "😮"; "curious" -> "🧐"; "focused" -> "😤"; "suspicious" -> "🤨"
    "sad" -> "😢"; "sleepy" -> "🥱"; "asleep" -> "😴"; else -> "🙂"
}

/** Letras que sabe dibujar la pantalla del robot (fuente 5x7 propia). */
private const val ROBOT_EXTRA = "áéíóúñüÑÁÉÍÓÚ¿¡°º·…♥→"

/**
 * Adapta un texto a lo que puede pintar el robot: cambia comillas y corazones
 * "raros" por sus equivalentes y quita lo que no sabe dibujar (emojis, etc.).
 */
fun robotText(s: String): String {
    val sb = StringBuilder()
    var i = 0
    while (i < s.length) {
        val cp = s.codePointAt(i)
        i += Character.charCount(cp)
        val c: String? = when {
            cp in 32..126 -> String(Character.toChars(cp))
            ROBOT_EXTRA.contains(String(Character.toChars(cp))) -> String(Character.toChars(cp))
            cp == 0x2764 || cp == 0x1F496 || cp == 0x1F495 || cp == 0x1F497 || cp == 0x1F49E || cp == 0x1F970 || cp == 0x1F60D -> "♥"
            cp == 0x2018 || cp == 0x2019 -> "'"
            cp == 0x201C || cp == 0x201D || cp == 0xAB || cp == 0xBB -> "\""
            cp == 0x2013 || cp == 0x2014 -> "-"
            cp == '\n'.code -> " "
            cp == 0xE0 || cp == 0xE4 || cp == 0xE2 -> "a"
            cp == 0xE8 || cp == 0xEB || cp == 0xEA -> "e"
            cp == 0xEC || cp == 0xEF || cp == 0xEE -> "i"
            cp == 0xF2 || cp == 0xF6 || cp == 0xF4 -> "o"
            cp == 0xF9 || cp == 0xFB -> "u"
            cp == 0xE7 -> "c"
            cp == 0xDC -> "U"
            else -> null
        }
        if (c != null) sb.append(c)
    }
    return sb.toString().replace(Regex(" {2,}"), " ").trim()
}
