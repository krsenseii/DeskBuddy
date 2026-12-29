package com.deskbuddy.app.data

import java.time.DayOfWeek
import java.time.LocalDateTime
import java.time.Month
import java.time.ZoneId
import java.time.ZoneOffset
import java.time.zone.ZoneOffsetTransitionRule
import kotlin.math.abs

/**
 * Convierte la zona horaria del móvil (p. ej. "Europe/Madrid") en una cadena POSIX
 * como "CET-1CEST,M3.5.0,M10.5.0/3", que es lo que entiende el ESP32.
 * Así el robot cambia solo de hora en verano/invierno sin internet.
 */
object TimeZones {

    /** Zonas que se ofrecen en Ajustes. La primera opción es la de España peninsular. */
    val PRESETS = listOf(
        "España peninsular" to "CET-1CEST,M3.5.0,M10.5.0/3",
        "Canarias / Portugal / Reino Unido" to "WET0WEST,M3.5.0/1,M10.5.0",
        "UTC" to "UTC0",
    )

    /** Nombre legible de una zona POSIX: el del preset, el de la zona del móvil si coincide, o la cadena tal cual. */
    fun label(posix: String): String {
        if (posix.isBlank()) return "España peninsular (por defecto)"
        PRESETS.firstOrNull { it.second == posix }?.let { return it.first }
        val here = ZoneId.systemDefault()
        if (posixFor(here) == posix) return here.id.substringAfter('/').replace('_', ' ')
        return posix
    }

    fun posixFor(zone: ZoneId = ZoneId.systemDefault()): String {
        val rules = zone.rules
        val now = java.time.Instant.now()
        val std = rules.getStandardOffset(now)
        val trs = rules.transitionRules
        if (rules.isFixedOffset || trs.size < 2) {
            return name(std, false) + offset(rules.getOffset(now))
        }
        // La regla que adelanta la hora es la de inicio del horario de verano
        val (start, end) = trs.partition { it.offsetAfter.totalSeconds > it.offsetBefore.totalSeconds }
            .let { (a, b) -> (a.firstOrNull() ?: trs[0]) to (b.firstOrNull() ?: trs[1]) }
        val dst = start.offsetAfter
        return name(std, false) + offset(std) + name(dst, true) +
            (if (dst.totalSeconds - std.totalSeconds != 3600) offset(dst) else "") +
            "," + rule(start) + "," + rule(end)
    }

    /* POSIX usa el signo al revés: UTC+1 se escribe "-1". */
    private fun offset(o: ZoneOffset): String {
        val s = -o.totalSeconds
        val sign = if (s < 0) "-" else ""
        val a = abs(s)
        val h = a / 3600
        val m = (a % 3600) / 60
        return sign + h + if (m != 0) ":%02d".format(m) else ""
    }

    private fun name(o: ZoneOffset, dst: Boolean): String {
        when (o.totalSeconds) {
            3600 -> return if (dst) "BST" else "CET"
            7200 -> if (dst) return "CEST"
            0 -> return if (dst) "WEST" else "WET"
        }
        val s = o.totalSeconds
        val sign = if (s < 0) "-" else "+"
        val a = abs(s)
        val m = (a % 3600) / 60
        return "<" + sign + "%02d".format(a / 3600) + (if (m != 0) "%02d".format(m) else "") + ">"
    }

    private fun rule(r: ZoneOffsetTransitionRule): String {
        val month: Month = r.month
        val dom = r.dayOfMonthIndicator
        val dow: DayOfWeek = r.dayOfWeek ?: DayOfWeek.SUNDAY
        val len = month.length(false)
        val week = when {
            dom < 0 -> 5
            dom + 6 >= len -> 5
            else -> (dom - 1) / 7 + 1
        }
        val d = dow.value % 7 // POSIX: 0 = domingo
        // Hora local "de pared" antes del cambio
        val wall: LocalDateTime = r.createTransition(2024).dateTimeBefore
        val secs = wall.toLocalTime().toSecondOfDay() + (if (r.isMidnightEndOfDay) 0 else 0)
        val h = secs / 3600
        val m = (secs % 3600) / 60
        val time = if (h == 2 && m == 0) "" else "/" + h + (if (m != 0) ":%02d".format(m) else "")
        return "M${month.value}.$week.$d$time"
    }
}
