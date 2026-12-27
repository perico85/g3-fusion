package com.g3fusion.pedritapps.protocol

import android.content.ContentValues
import android.content.Context
import android.os.Environment
import android.provider.MediaStore
import com.g3fusion.pedritapps.model.DvrClip
import com.g3fusion.pedritapps.model.GogglesInfo
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.io.BufferedInputStream
import java.net.HttpURLConnection
import java.net.URL

/**
 * Talks to pcdisplay_bridge's read-only HTTP companion server (:4178) on DJI Goggles 3
 * to read live battery/CPU/SD telemetry and save microSD DVR clips straight into Android Gallery.
 */
object DvrCompanionClient {
    suspend fun fetchInfo(context: Context, host: String, httpPort: Int = 4178): Result<GogglesInfo> =
        withContext(Dispatchers.IO) {
            runCatching {
                val body = httpGetText(context, "http://$host:$httpPort/api/info")
                val j = JSONObject(body)
                GogglesInfo(
                    model = j.optString("model", "DJI Goggles 3"),
                    battery = j.optInt("battery", -1),
                    cpuC = j.optInt("cpu_c", -1),
                    sdFreeMb = j.optLong("sd_free_mb", 0L),
                    sdTotalMb = j.optLong("sd_total_mb", 0L),
                )
            }
        }

    suspend fun fetchClips(context: Context, host: String, httpPort: Int = 4178): Result<List<DvrClip>> =
        withContext(Dispatchers.IO) {
            runCatching {
                val body = httpGetText(context, "http://$host:$httpPort/api/dvr")
                val arr = JSONObject(body).optJSONArray("clips") ?: return@runCatching emptyList()
                buildList {
                    for (i in 0 until arr.length()) {
                        val c = arr.getJSONObject(i)
                        add(
                            DvrClip(
                                id = c.getInt("id"),
                                name = c.getString("name"),
                                sizeBytes = c.optLong("size", 0L),
                                mtimeSec = c.optLong("mtime", 0L),
                            )
                        )
                    }
                }
            }
        }

    suspend fun downloadClipToGallery(
        context: Context,
        host: String,
        httpPort: Int = 4178,
        clip: DvrClip,
        onProgress: (Float) -> Unit,
    ): Result<String> = withContext(Dispatchers.IO) {
        runCatching {
            val conn = WifiNetworkBinder.openHttpConnection(
                context,
                URL("http://$host:$httpPort/api/dvr/${clip.id}"),
            ).apply {
                connectTimeout = 5000
                readTimeout = 30_000
                requestMethod = "GET"
            }
            try {
                if (conn.responseCode != 200) error("HTTP ${conn.responseCode}")
                val total = conn.contentLengthLong.takeIf { it > 0 } ?: clip.sizeBytes.coerceAtLeast(1L)
                val mime = if (clip.name.endsWith(".mov", ignoreCase = true)) "video/quicktime" else "video/mp4"
                val values = ContentValues().apply {
                    put(MediaStore.Video.Media.DISPLAY_NAME, clip.name)
                    put(MediaStore.Video.Media.MIME_TYPE, mime)
                    put(MediaStore.Video.Media.RELATIVE_PATH, "${Environment.DIRECTORY_MOVIES}/G3Fusion")
                    put(MediaStore.Video.Media.IS_PENDING, 1)
                }
                val resolver = context.contentResolver
                val uri = resolver.insert(MediaStore.Video.Media.EXTERNAL_CONTENT_URI, values)
                    ?: error("No se pudo crear archivo en la galería")
                try {
                    BufferedInputStream(conn.inputStream, 65536).use { inp ->
                        resolver.openOutputStream(uri)?.use { out ->
                            val buf = ByteArray(65536)
                            var copied = 0L
                            while (true) {
                                val r = inp.read(buf)
                                if (r <= 0) break
                                out.write(buf, 0, r)
                                copied += r
                                onProgress((copied.toFloat() / total.toFloat()).coerceIn(0f, 1f))
                            }
                        } ?: error("Error al abrir salida en galería")
                    }
                    values.clear()
                    values.put(MediaStore.Video.Media.IS_PENDING, 0)
                    resolver.update(uri, values, null, null)
                    "Guardado en Galería → Movies/G3Fusion/${clip.name}"
                } catch (e: Exception) {
                    resolver.delete(uri, null, null)
                    throw e
                }
            } finally {
                conn.disconnect()
            }
        }
    }

    private fun httpGetText(context: Context, urlStr: String): String {
        val conn = WifiNetworkBinder.openHttpConnection(context, URL(urlStr)).apply {
            connectTimeout = 2500
            readTimeout = 3500
            requestMethod = "GET"
        }
        return try {
            if (conn.responseCode != 200) error("HTTP ${conn.responseCode}")
            conn.inputStream.bufferedReader(Charsets.UTF_8).use { it.readText() }
        } finally {
            conn.disconnect()
        }
    }
}
