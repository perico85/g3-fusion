package com.g3fusion.pedritapps.protocol

import android.content.Context
import android.hardware.usb.UsbManager
import android.util.Log
import com.g3fusion.pedritapps.model.GogglesDevice
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.NetworkInterface
import java.net.Socket

object G3Discovery {
    private const val TAG = "G3Discovery"
    const val DJI_VENDOR_ID = 0x2CA3
    const val DEFAULT_HOST = "192.168.4.1"
    const val DEFAULT_STREAM_PORT = 4175
    const val DEFAULT_UDP_DISCOVERY_PORT = 4176
    const val DEFAULT_HTTP_PORT = 4178
    const val SCREENCAST_UDP_PORT = 47801
    const val SCREENCAST_TCP_PORT = 47800

    fun isDjiUsbAttached(context: Context): Boolean {
        val usb = context.getSystemService(Context.USB_SERVICE) as? UsbManager ?: return false
        return usb.deviceList.values.any { it.vendorId == DJI_VENDOR_ID }
    }

    /**
     * Discovers Goggles 3 running `pcdisplay_bridge -p 4175 -A` explicitly bound to Android's
     * TRANSPORT_WIFI network (even when the hotspot has NO internet / NO gateway!).
     */
    suspend fun discoverGoggles(
        context: Context,
        preferredHost: String = DEFAULT_HOST,
        preferredPort: Int = DEFAULT_STREAM_PORT,
    ): GogglesDevice = withContext(Dispatchers.IO) {
        val usbAttached = isDjiUsbAttached(context)
        val wifi = WifiNetworkBinder.getSnapshot(context)
        val localIp = wifi.localIp
        Log.i(TAG, "Discovery start: wifiConnected=${wifi.connected} localIp=$localIp guessedAp=${wifi.guessedApIp}")

        // Build candidate hosts prioritized by the active Wi-Fi link
        val candidates = linkedSetOf<String>()
        if (localIp != null && localIp.startsWith("192.168.4.")) {
            candidates.add(DEFAULT_HOST)
        }
        wifi.guessedApIp?.let { candidates.add(it) }
        if (preferredHost.isNotBlank() && preferredHost != "127.0.0.1") {
            candidates.add(preferredHost)
        }
        candidates.add(DEFAULT_HOST)

        // 1. UDP discovery bound explicitly to Wi-Fi network + MulticastLock
        if (wifi.connected) {
            udpDiscoverPcDisplay(context, wifi, candidates)?.let { found ->
                return@withContext found.copy(
                    viaUsb = usbAttached,
                    wifiIp = localIp,
                    diagnosticHint = "Wi-Fi vinculado ($localIp) · Remote Display activo en :${found.streamPort}",
                    pcDisplayMissing = false,
                )
            }

            // 2. Direct TCP probe on Wi-Fi bound socket (works even if AP filters UDP broadcast)
            for (host in candidates) {
                if (probeTcp(context, host, preferredPort, 750)) {
                    return@withContext GogglesDevice(
                        host = host,
                        streamPort = preferredPort,
                        httpPort = DEFAULT_HTTP_PORT,
                        label = "DJI Goggles 3 (Wi-Fi 5G)",
                        viaUsb = usbAttached,
                        reachable = true,
                        wifiIp = localIp,
                        diagnosticHint = "Wi-Fi vinculado (${localIp ?: "OK"}) · Remote Display activo en $host:$preferredPort",
                        pcDisplayMissing = false,
                    )
                }
            }
        }

        // 3. Localhost (USB ADB forward)
        if (probeTcpLocal("127.0.0.1", preferredPort, 250)) {
            return@withContext GogglesDevice(
                host = "127.0.0.1",
                streamPort = preferredPort,
                httpPort = DEFAULT_HTTP_PORT,
                label = "DJI Goggles 3 (USB-C)",
                viaUsb = true,
                reachable = true,
                wifiIp = localIp,
                diagnosticHint = "Conectado por túnel USB-C local",
                pcDisplayMissing = false,
            )
        }

        // 4. Smart diagnosis so the user knows IMMEDIATELY what step is missing!
        val (label, hint, missingPcDisplay) = when {
            !wifi.connected -> Triple(
                "Sin Wi-Fi conectado",
                "Pulsa «Wi-Fi» y conéctate al hotspot «G3Fusion» de tus Goggles 3 (clave por defecto: g3fusion123).",
                false,
            )
            localIp != null && localIp.startsWith("192.168.4.") -> Triple(
                "Wi-Fi Goggles 3 conectado ($localIp)",
                "¡Ya estás en el Wi-Fi de las gafas! Ahora abre «Remote Display» en las Goggles 3 (en G3 Boot Launcher o More → G3 Fusion Settings → Mods) y pulsa Buscar.",
                true,
            )
            localIp != null && localIp.startsWith("192.168.2.") -> Triple(
                "Estás en el Wi-Fi original de DJI ($localIp)",
                "Apaga el Wi-Fi oficial de DJI en las gafas y activa More → G3 Fusion Settings → Mods → Network (red «G3Fusion» 5 GHz) + abre Remote Display.",
                false,
            )
            else -> Triple(
                "Wi-Fi activo (${localIp ?: "sin IP"})",
                "No responde Remote Display en esta red. Conéctate al hotspot «G3Fusion» de las Goggles 3 (o si las gafas están en tu router, escribe su IP en Conexión manual) y abre Remote Display.",
                false,
            )
        }

        GogglesDevice(
            host = if (localIp?.startsWith("192.168.4.") == true) DEFAULT_HOST else preferredHost.ifBlank { DEFAULT_HOST },
            streamPort = preferredPort,
            httpPort = DEFAULT_HTTP_PORT,
            label = label,
            viaUsb = usbAttached,
            reachable = false,
            wifiIp = localIp,
            diagnosticHint = hint,
            pcDisplayMissing = missingPcDisplay,
        )
    }

    private fun udpDiscoverPcDisplay(
        context: Context,
        wifi: WifiLinkSnapshot,
        candidates: Set<String>,
    ): GogglesDevice? {
        var sock: DatagramSocket? = null
        val lock = WifiNetworkBinder.acquireMulticastLock(context)
        return try {
            sock = WifiNetworkBinder.createBoundUdpSocket(context).apply {
                broadcast = true
                soTimeout = 900
            }
            val query = "G3CAST?".toByteArray(Charsets.US_ASCII)
            val targets = linkedSetOf<InetAddress>()
            for (h in candidates) runCatching { targets.add(InetAddress.getByName(h)) }
            wifi.broadcastIp?.let { b -> runCatching { targets.add(InetAddress.getByName(b)) } }
            collectBroadcastAddresses().forEach { targets.add(it) }
            runCatching { targets.add(InetAddress.getByName("255.255.255.255")) }

            // Send twice spaced 120 ms apart so a single lost Wi-Fi beacon never misses discovery
            repeat(2) { attempt ->
                for (addr in targets) {
                    runCatching {
                        sock.send(DatagramPacket(query, query.size, addr, DEFAULT_UDP_DISCOVERY_PORT))
                    }
                }
                if (attempt == 0) Thread.sleep(100)
            }

            val buf = ByteArray(128)
            val pkt = DatagramPacket(buf, buf.size)
            sock.receive(pkt)
            val line = String(pkt.data, 0, pkt.length, Charsets.US_ASCII).trim()
            if (line.startsWith("G3CAST!")) {
                val parts = line.split(" ")
                val streamPort = parts.getOrNull(1)?.toIntOrNull() ?: DEFAULT_STREAM_PORT
                val httpPort = parts.getOrNull(2)?.toIntOrNull() ?: DEFAULT_HTTP_PORT
                val model = parts.getOrNull(3) ?: "DJI Goggles 3"
                val host = pkt.address.hostAddress ?: DEFAULT_HOST
                Log.i(TAG, "Discovered $model at $host:$streamPort (http:$httpPort)")
                GogglesDevice(
                    host = host,
                    streamPort = streamPort,
                    httpPort = httpPort,
                    label = "$model (Wi-Fi 5G)",
                    reachable = true,
                )
            } else {
                null
            }
        } catch (_: Exception) {
            null
        } finally {
            runCatching { sock?.close() }
            runCatching { if (lock?.isHeld == true) lock.release() }
        }
    }

    /**
     * Discovers `screencast_bridge` over Wi-Fi bound explicitly to TRANSPORT_WIFI
     * ("TGD?" -> "TGD! <ip> <port>" on port 47801).
     */
    suspend fun discoverScreencast(
        context: Context,
        fallbackHost: String = DEFAULT_HOST,
    ): Pair<String, Int>? = withContext(Dispatchers.IO) {
        val wifi = WifiNetworkBinder.getSnapshot(context)
        var sock: DatagramSocket? = null
        val lock = WifiNetworkBinder.acquireMulticastLock(context)
        try {
            sock = WifiNetworkBinder.createBoundUdpSocket(context).apply {
                broadcast = true
                soTimeout = 1000
            }
            val query = "TGD?".toByteArray(Charsets.US_ASCII)
            val targets = linkedSetOf<InetAddress>()
            runCatching { targets.add(InetAddress.getByName(fallbackHost.ifBlank { DEFAULT_HOST })) }
            wifi.guessedApIp?.let { runCatching { targets.add(InetAddress.getByName(it)) } }
            wifi.broadcastIp?.let { runCatching { targets.add(InetAddress.getByName(it)) } }
            collectBroadcastAddresses().forEach { targets.add(it) }
            runCatching { targets.add(InetAddress.getByName("255.255.255.255")) }

            for (addr in targets) {
                runCatching {
                    sock.send(DatagramPacket(query, query.size, addr, SCREENCAST_UDP_PORT))
                }
            }
            val buf = ByteArray(128)
            val pkt = DatagramPacket(buf, buf.size)
            sock.receive(pkt)
            val line = String(pkt.data, 0, pkt.length, Charsets.US_ASCII).trim()
            if (line.startsWith("TGD!")) {
                val parts = line.split(" ")
                val ip = parts.getOrNull(1) ?: pkt.address.hostAddress ?: fallbackHost
                val port = parts.getOrNull(2)?.toIntOrNull() ?: SCREENCAST_TCP_PORT
                return@withContext ip to port
            }
        } catch (_: Exception) {
            // fallback to direct TCP probe below
        } finally {
            runCatching { sock?.close() }
            runCatching { if (lock?.isHeld == true) lock.release() }
        }
        val target = fallbackHost.ifBlank { DEFAULT_HOST }
        if (probeTcp(context, target, SCREENCAST_TCP_PORT, 600)) {
            return@withContext target to SCREENCAST_TCP_PORT
        }
        null
    }

    private fun probeTcp(context: Context, host: String, port: Int, timeoutMs: Int): Boolean {
        var s: Socket? = null
        return try {
            s = WifiNetworkBinder.createTcpSocket(context)
            s.connect(InetSocketAddress(host, port), timeoutMs)
            true
        } catch (_: Exception) {
            false
        } finally {
            runCatching { s?.close() }
        }
    }

    private fun probeTcpLocal(host: String, port: Int, timeoutMs: Int): Boolean {
        var s: Socket? = null
        return try {
            s = Socket()
            s.connect(InetSocketAddress(host, port), timeoutMs)
            true
        } catch (_: Exception) {
            false
        } finally {
            runCatching { s?.close() }
        }
    }

    private fun collectBroadcastAddresses(): List<InetAddress> {
        val list = mutableListOf<InetAddress>()
        runCatching {
            val ifaces = NetworkInterface.getNetworkInterfaces() ?: return list
            while (ifaces.hasMoreElements()) {
                val nif = ifaces.nextElement()
                if (!nif.isUp || nif.isLoopback) continue
                for (ia in nif.interfaceAddresses) {
                    ia.broadcast?.let { list.add(it) }
                }
            }
        }
        return list
    }
}
