package com.deskbuddy.app.data

import android.content.Context
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo
import android.net.wifi.WifiManager
import android.os.Build
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.callbackFlow
import java.net.Inet4Address
import java.util.concurrent.Executors

/** Un robot encontrado en la red. */
data class FoundDevice(val name: String, val id: String, val host: String)

/**
 * Busca robots en la WiFi de casa usando mDNS/DNS-SD (servicio "_deskbuddy._tcp").
 * Emite cada robot que encuentra. Se para sola cuando nadie escucha el Flow.
 */
fun discoverDevices(context: Context): Flow<FoundDevice> = callbackFlow {
    val nsd = context.getSystemService(Context.NSD_SERVICE) as NsdManager
    // Algunos móviles filtran el tráfico multicast si no se pide este "candado"
    val wifi = context.applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager
    val lock = wifi.createMulticastLock("deskbuddy-mdns").apply { setReferenceCounted(false); acquire() }
    val executor = Executors.newSingleThreadExecutor()

    fun publish(info: NsdServiceInfo) {
        val addr = if (Build.VERSION.SDK_INT >= 34) {
            info.hostAddresses.firstOrNull { it is Inet4Address } ?: info.hostAddresses.firstOrNull()
        } else {
            @Suppress("DEPRECATION") info.host
        } ?: return
        val attrs = info.attributes
        val name = attrs["name"]?.toString(Charsets.UTF_8) ?: info.serviceName
        val id = attrs["id"]?.toString(Charsets.UTF_8) ?: info.serviceName
        val port = if (info.port == 80 || info.port == 0) "" else ":${info.port}"
        trySend(FoundDevice(name, id, (addr.hostAddress ?: return) + port))
    }

    fun resolve(info: NsdServiceInfo) {
        if (Build.VERSION.SDK_INT >= 34) {
            val cb = object : NsdManager.ServiceInfoCallback {
                override fun onServiceInfoCallbackRegistrationFailed(errorCode: Int) {}
                override fun onServiceUpdated(si: NsdServiceInfo) {
                    publish(si)
                    quiet { nsd.unregisterServiceInfoCallback(this) }
                }
                override fun onServiceLost() {}
                override fun onServiceInfoCallbackUnregistered() {}
            }
            quiet { nsd.registerServiceInfoCallback(info, executor, cb) }
        } else {
            @Suppress("DEPRECATION")
            nsd.resolveService(info, object : NsdManager.ResolveListener {
                override fun onResolveFailed(si: NsdServiceInfo, errorCode: Int) {}
                override fun onServiceResolved(si: NsdServiceInfo) = publish(si)
            })
        }
    }

    val listener = object : NsdManager.DiscoveryListener {
        override fun onStartDiscoveryFailed(serviceType: String, errorCode: Int) {}
        override fun onStopDiscoveryFailed(serviceType: String, errorCode: Int) {}
        override fun onDiscoveryStarted(serviceType: String) {}
        override fun onDiscoveryStopped(serviceType: String) {}
        override fun onServiceFound(info: NsdServiceInfo) = resolve(info)
        override fun onServiceLost(info: NsdServiceInfo) {}
    }
    nsd.discoverServices("_deskbuddy._tcp", NsdManager.PROTOCOL_DNS_SD, listener)

    awaitClose {
        quiet { nsd.stopServiceDiscovery(listener) }
        quiet { lock.release() }
        executor.shutdown()
    }
}

/** Ejecuta algo ignorando errores (p. ej. parar una búsqueda que ya estaba parada). */
private inline fun quiet(f: () -> Unit) {
    try { f() } catch (_: Exception) { }
}
