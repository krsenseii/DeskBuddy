package com.deskbuddy.app

import android.Manifest
import android.app.AlarmManager
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import androidx.core.content.ContextCompat
import com.deskbuddy.app.data.Prefs
import com.deskbuddy.app.data.Task

/**
 * Recordatorios en el móvil: cuando una tarea con aviso llega a su hora,
 * el robot se pone a avisar y el móvil también muestra una notificación.
 * Las alarmas se programan con la lista de tareas que nos da el robot.
 */
object Reminders {
    const val CHANNEL = "tareas"
    private const val MAX_ALARMS = 40

    fun createChannel(ctx: Context) {
        val ch = NotificationChannel(CHANNEL, "Tareas y recordatorios", NotificationManager.IMPORTANCE_HIGH)
        ch.description = "Avisos de las tareas de SRAND"
        ctx.getSystemService(NotificationManager::class.java).createNotificationChannel(ch)
    }

    private fun intentFor(ctx: Context, id: Int, task: Task?): PendingIntent {
        val i = Intent(ctx, ReminderReceiver::class.java).setAction("com.deskbuddy.REMIND.$id")
        if (task != null) i.putExtra("id", id).putExtra("title", task.title).putExtra("time", task.time)
        return PendingIntent.getBroadcast(
            ctx, id, i, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE,
        )
    }

    /** Vuelve a programar todas las alarmas a partir de la lista de tareas. */
    fun reschedule(ctx: Context, tasks: List<Task>) {
        val prefs = Prefs(ctx)
        prefs.cachedTasks = tasks
        val am = ctx.getSystemService(AlarmManager::class.java)
        // Cancelamos las anteriores (los ids de tarea del robot van de 1 a 65535; guardamos los usados)
        val sp = ctx.getSharedPreferences("alarms", Context.MODE_PRIVATE)
        sp.getStringSet("ids", emptySet())?.forEach { am.cancel(intentFor(ctx, it.toInt(), null)) }
        if (!prefs.phoneReminders) {
            sp.edit().putStringSet("ids", emptySet()).apply()
            return
        }
        val now = System.currentTimeMillis()
        val used = mutableSetOf<String>()
        tasks.filter { it.remind && !it.done && it.next != null && it.next * 1000 > now }
            .sortedBy { it.next }
            .take(MAX_ALARMS)
            .forEach { t ->
                val at = t.next!! * 1000
                val pi = intentFor(ctx, t.id, t)
                val exact = Build.VERSION.SDK_INT < 31 || am.canScheduleExactAlarms()
                if (exact) am.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, pi)
                else am.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, pi)
                used += t.id.toString()
            }
        sp.edit().putStringSet("ids", used).apply()
    }

    fun show(ctx: Context, id: Int, title: String, time: String?) {
        if (Build.VERSION.SDK_INT >= 33 &&
            ContextCompat.checkSelfPermission(ctx, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) return
        val open = PendingIntent.getActivity(
            ctx, 0, Intent(ctx, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
            PendingIntent.FLAG_IMMUTABLE,
        )
        val n = NotificationCompat.Builder(ctx, CHANNEL)
            .setSmallIcon(R.drawable.ic_notif)
            .setContentTitle(title)
            .setContentText(if (time != null) "Son las $time · ${Prefs(ctx).deviceName} te lo recuerda" else "${Prefs(ctx).deviceName} te lo recuerda")
            .setPriority(NotificationCompat.PRIORITY_HIGH)
            .setCategory(NotificationCompat.CATEGORY_REMINDER)
            .setContentIntent(open)
            .setAutoCancel(true)
            .build()
        NotificationManagerCompat.from(ctx).notify(id, n)
    }
}

/** Salta cuando llega la hora de una tarea. */
class ReminderReceiver : BroadcastReceiver() {
    override fun onReceive(ctx: Context, intent: Intent) {
        val id = intent.getIntExtra("id", 0)
        val title = intent.getStringExtra("title") ?: return
        Reminders.show(ctx, id, title, intent.getStringExtra("time"))
        // Las tareas que se repiten se reprograman la próxima vez que la app hable con el robot;
        // mientras tanto calculamos la siguiente aproximada con la copia local.
        val prefs = Prefs(ctx)
        val tasks = prefs.cachedTasks.map { t ->
            if (t.id == id && t.next != null) t.copy(next = nextApprox(t)) else t
        }
        Reminders.reschedule(ctx, tasks)
    }

    private fun nextApprox(t: Task): Long? = when (t.type) {
        "daily" -> t.next!! + 24 * 3600
        "weekly" -> {
            var n = t.next!!
            val zone = java.time.ZoneId.systemDefault()
            repeat(7) {
                n += 24 * 3600
                val dow = java.time.Instant.ofEpochSecond(n).atZone(zone).dayOfWeek.value
                if (dow in t.days) return n
            }
            null
        }
        else -> null
    }
}

/** Tras reiniciar el móvil hay que volver a programar las alarmas. */
class BootReceiver : BroadcastReceiver() {
    override fun onReceive(ctx: Context, intent: Intent) {
        Reminders.reschedule(ctx, Prefs(ctx).cachedTasks)
    }
}
