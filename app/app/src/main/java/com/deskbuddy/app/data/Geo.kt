package com.deskbuddy.app.data

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder

data class Place(val name: String, val region: String, val lat: Double, val lon: Double)

/** Busca ciudades con el geocodificador gratuito de Open-Meteo (el mismo servicio del tiempo). */
suspend fun searchPlaces(query: String): List<Place> = withContext(Dispatchers.IO) {
    val q = URLEncoder.encode(query.trim(), "UTF-8")
    val url = URL("https://geocoding-api.open-meteo.com/v1/search?name=$q&count=8&language=es&format=json")
    val conn = url.openConnection() as HttpURLConnection
    try {
        conn.connectTimeout = 6000
        conn.readTimeout = 8000
        val text = conn.inputStream.bufferedReader().use { it.readText() }
        val arr = JSONObject(text).optJSONArray("results") ?: return@withContext emptyList()
        List(arr.length()) {
            val o = arr.getJSONObject(it)
            Place(
                o.optString("name"),
                listOf(o.optString("admin1"), o.optString("country")).filter { s -> s.isNotBlank() }.joinToString(", "),
                o.optDouble("latitude"), o.optDouble("longitude"),
            )
        }
    } finally {
        conn.disconnect()
    }
}
