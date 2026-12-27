package com.g3fusion.pedritapps.protocol

import android.content.Context
import android.net.ConnectivityManager
import android.net.LinkProperties
import android.net.Network
import android.net.NetworkCapabilities
import android.net.NetworkRequest
import android.net.wifi.WifiManager
import android.util.Log
import java.net.DatagramSocket
import java.net.HttpURLConnection
import java.net.Inet4Address
import java.net.InetAddress
import java.net.Socket
import java.net.URL

data class WifiLinkSnapshot(
    val connected: Boolean = false,
    val localIp: String? = null,
    val prefixLength: Int = 24,
    val guessedApIp: String? = null,
    val broadcastIp: String? = null,
    val network: Network? = null,
)

/**
 * Critical for Android 10–15:
 * DJI Goggles 3 `network` mod hosts a 5 GHz Wi-Fi hotspot (192.168.4.1/24) with NO internet
 * gateway or DNS (`dhcp-option=3` empty). Without explicitly binding to the TRANSPORT_WIFI
 * Network, Android routes plain Socket/DatagramSocket/HTTP traffic over 4G/5G Mobile Data!
 */
object WifiNetworkBinder {
    private const val TAG = "WifiNetworkBinder"

    @Volatile private var callbackRegistered = false
    @Volatile private var trackedWifiNetwork: Network? = null
    private var networkCallback: ConnectivityManager.NetworkCallback? = null

    fun startWatching(context: Context, onWifiChanged: () -> Unit) {
        if (callbackRegistered) return
        val cm = context.applicationContext.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
            ?: return
        val req = NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_WIFI)
            .removeCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            .build()
        val cb = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) {
                trackedWifiNetwork = network
                Log.i(TAG, "Wi-Fi network available: $network")
                onWifiChanged()
            }

            override fun onLinkPropertiesChanged(network: Network, linkProperties: LinkProperties) {
                trackedWifiNetwork = network
                onWifiChanged()
            }

            override fun onLost(network: Network) {
                if (trackedWifiNetwork == network) {
                    trackedWifiNetwork = null
                    runCatching { cm.bindProcessToNetwork(null) }
                    onWifiChanged()
                }
            }
        }
        runCatching {
            cm.registerNetworkCallback(req, cb)
            networkCallback = cb
            callbackRegistered = true
        }.onFailure {
            Log.w(TAG, "registerNetworkCallback failed: ${it.message}")
        }
    }

    fun stopWatching(context: Context) {
        val cm = context.applicationContext.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
            ?: return
        networkCallback?.let { cb ->
            runCatching { cm.unregisterNetworkCallback(cb) }
        }
        networkCallback = null
        callbackRegistered = false
        runCatching { cm.bindProcessToNetwork(null) }
    }

    /** Finds the active Wi-Fi Network even when it has NO Internet capability (like Goggles 3 AP). */
    fun findWifiNetwork(context: Context): Network? {
        val cm = context.applicationContext.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
            ?: return trackedWifiNetwork

        // Check tracked callback network first if still valid
        trackedWifiNetwork?.let { net ->
            val caps = cm.getNetworkCapabilities(net)
            if (caps?.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) == true) {
                return net
            }
        }

        // Scan all networks (deprecated warning suppressed — still the standard way to find unvalidated Wi-Fi)
        @Suppress("DEPRECATION")
        val all = cm.allNetworks
        // Prefer a Wi-Fi network with 192.168.4.x (G3 Fusion hotspot) if multiple exist
        var fallbackWifi: Network? = null
        for (net in all) {
            val caps = cm.getNetworkCapabilities(net) ?: continue
            if (!caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI)) continue
            val lp = cm.getLinkProperties(net)
            val ip = extractIpv4(lp)?.first
            if (ip != null && ip.startsWith("192.168.4.")) return net
            if (fallbackWifi == null) fallbackWifi = net
        }
        return fallbackWifi ?: trackedWifiNetwork
    }

    fun getSnapshot(context: Context): WifiLinkSnapshot {
        val cm = context.applicationContext.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
            ?: return WifiLinkSnapshot()
        val net = findWifiNetwork(context) ?: return WifiLinkSnapshot()
        val lp = cm.getLinkProperties(net)
        val ipPair = extractIpv4(lp)
        val localIp = ipPair?.first
        val prefix = ipPair?.second ?: 24
        val guessedAp = localIp?.let { computeGatewayGuess(it) }
        val bcast = localIp?.let { computeBroadcast(it, prefix) }
        return WifiLinkSnapshot(
            connected = true,
            localIp = localIp,
            prefixLength = prefix,
            guessedApIp = guessedAp,
            broadcastIp = bcast,
            network = net,
        )
    }

    /** Binds the current process to Wi-Fi when talking to Goggles 3 over local Wi-Fi. */
    fun bindProcessToWifi(context: Context): Network? {
        val cm = context.applicationContext.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
            ?: return null
        val net = findWifiNetwork(context)
        if (net != null) {
            runCatching { cm.bindProcessToNetwork(net) }
        }
        return net
    }

    fun unbindProcess(context: Context) {
        val cm = context.applicationContext.getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
            ?: return
        runCatching { cm.bindProcessToNetwork(null) }
    }

    fun createTcpSocket(context: Context): Socket {
        val net = bindProcessToWifi(context)
        return if (net != null) {
            runCatching { net.socketFactory.createSocket() }.getOrElse { Socket() }
        } else {
            Socket()
        }
    }

    fun createBoundUdpSocket(context: Context): DatagramSocket {
        val net = bindProcessToWifi(context)
        val sock = DatagramSocket()
        if (net != null) {
            runCatching { net.bindSocket(sock) }
        }
        return sock
    }

    fun openHttpConnection(context: Context, url: URL): HttpURLConnection {
        val net = bindProcessToWifi(context)
        val conn = if (net != null) {
            runCatching { net.openConnection(url) as HttpURLConnection }
                .getOrElse { url.openConnection() as HttpURLConnection }
        } else {
            url.openConnection() as HttpURLConnection
        }
        return conn
    }

    fun acquireMulticastLock(context: Context): WifiManager.MulticastLock? {
        val wm = context.applicationContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager
            ?: return null
        return runCatching {
            wm.createMulticastLock("g3-fusion-discovery").apply {
                setReferenceCounted(false)
                acquire()
            }
        }.getOrNull()
    }

    private fun extractIpv4(lp: LinkProperties?): Pair<String, Int>? {
        val addrs = lp?.linkAddresses ?: return null
        for (la in addrs) {
            val addr = la.address
            if (addr is Inet4Address && !addr.isLoopbackAddress) {
                val host = addr.hostAddress ?: continue
                return host to la.prefixLength
            }
        }
        return null
    }

    private fun computeGatewayGuess(ipv4: String): String? {
        val parts = ipv4.split(".")
        if (parts.size != 4) return null
        return "${parts[0]}.${parts[1]}.${parts[2]}.1"
    }

    private fun computeBroadcast(ipv4: String, prefix: Int): String? {
        return runCatching {
            val bytes = InetAddress.getByName(ipv4).address
            if (bytes.size != 4) return null
            val ipInt = ((bytes[0].toInt() and 0xFF) shl 24) or
                ((bytes[1].toInt() and 0xFF) shl 16) or
                ((bytes[2].toInt() and 0xFF) shl 8) or
                (bytes[3].toInt() and 0xFF)
            val mask = if (prefix <= 0) 0 else (-1 shl (32 - prefix.coerceIn(1, 32)))
            val bcast = ipInt or mask.inv()
            "${(bcast ushr 24) and 0xFF}.${(bcast ushr 16) and 0xFF}.${(bcast ushr 8) and 0xFF}.${bcast and 0xFF}"
        }.getOrNull()
    }
}
