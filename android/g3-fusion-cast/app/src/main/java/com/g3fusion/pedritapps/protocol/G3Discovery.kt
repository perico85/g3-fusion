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
     * Discovers Goggles 3 running `pcdisplay_bridge -p 4175 -A` via:
     * 1) UDP broadcast "G3CAST?" to port 4176 across all Wi-Fi subnets + 192.168.4.1
     * 2) Direct TCP connect probe to 192.168.4.1:4175 (default Network mod hotspot)
     * 3) Localhost 127.0.0.1:4175 (if forwarded over USB ADB)
     */
    suspend fun discoverGoggles(
        context: Context,
        preferredHost: String = DEFAULT_HOST,
        preferredPort: Int = DEFAULT_STREAM_PORT,
    ): GogglesDevice = withContext(Dispatchers.IO) {
        val usbAttached = isDjiUsbAttached(context)

        // 1. UDP broadcast discovery (G3CAST?)
        udpDiscoverPcDisplay()?.let { return@withContext it.copy(viaUsb = usbAttached) }

        // 2. Direct probe on preferred host (default 192.168.4.1)
        if (probeTcp(preferredHost, preferredPort, 550)) {
            return@withContext GogglesDevice(
                host = preferredHost,
                streamPort = preferredPort,
                httpPort = DEFAULT_HTTP_PORT,
                label = "DJI Goggles 3 (Wi-Fi 5G)",
                viaUsb = usbAttached,
                reachable = true,
            )
        }

        // 3. Fallback default hotspot IP if user had another IP typed
        if (preferredHost != DEFAULT_HOST && probeTcp(DEFAULT_HOST, DEFAULT_STREAM_PORT, 450)) {
            return@withContext GogglesDevice(
                host = DEFAULT_HOST,
                streamPort = DEFAULT_STREAM_PORT,
                httpPort = DEFAULT_HTTP_PORT,
                label = "DJI Goggles 3 (Hotspot)",
                viaUsb = usbAttached,
                reachable = true,
            )
        }

        // 4. Localhost (USB ADB forward)
        if (probeTcp("127.0.0.1", preferredPort, 250)) {
            return@withContext GogglesDevice(
                host = "127.0.0.1",
                streamPort = preferredPort,
                httpPort = DEFAULT_HTTP_PORT,
                label = "DJI Goggles 3 (USB-C)",
                viaUsb = true,
                reachable = true,
            )
        }

        GogglesDevice(
            host = preferredHost.ifBlank { DEFAULT_HOST },
            streamPort = preferredPort,
            httpPort = DEFAULT_HTTP_PORT,
            label = if (usbAttached) "Goggles 3 en USB (activa Wi-Fi 5G)" else "Buscando DJI Goggles 3...",
            viaUsb = usbAttached,
            reachable = false,
        )
    }

    private fun udpDiscoverPcDisplay(): GogglesDevice? {
        var sock: DatagramSocket? = null
        return try {
            sock = DatagramSocket().apply {
                broadcast = true
                soTimeout = 700
            }
            val query = "G3CAST?".toByteArray(Charsets.US_ASCII)
            val targets = collectBroadcastAddresses() + listOf(
                InetAddress.getByName("255.255.255.255"),
                InetAddress.getByName(DEFAULT_HOST),
            )
            for (addr in targets.distinct()) {
                runCatching {
                    sock.send(DatagramPacket(query, query.size, addr, DEFAULT_UDP_DISCOVERY_PORT))
                }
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
        }
    }

    /**
     * Discovers `screencast_bridge` over Wi-Fi using its native UDP discovery protocol
     * ("TGD?" -> "TGD! <ip> <port>" on port 47801).
     */
    suspend fun discoverScreencast(fallbackHost: String = DEFAULT_HOST): Pair<String, Int>? =
        withContext(Dispatchers.IO) {
            var sock: DatagramSocket? = null
            try {
                sock = DatagramSocket().apply {
                    broadcast = true
                    soTimeout = 900
                }
                val query = "TGD?".toByteArray(Charsets.US_ASCII)
                val targets = collectBroadcastAddresses() + listOf(
                    InetAddress.getByName("255.255.255.255"),
                    InetAddress.getByName(fallbackHost.ifBlank { DEFAULT_HOST }),
                )
                for (addr in targets.distinct()) {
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
            }
            if (probeTcp(fallbackHost.ifBlank { DEFAULT_HOST }, SCREENCAST_TCP_PORT, 500)) {
                return@withContext fallbackHost.ifBlank { DEFAULT_HOST } to SCREENCAST_TCP_PORT
            }
            null
        }

    private fun probeTcp(host: String, port: Int, timeoutMs: Int): Boolean {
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
