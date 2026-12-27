package com.g3fusion.pedritapps.protocol

import android.content.Context
import android.media.MediaCodec
import android.media.MediaFormat
import android.util.Log
import android.view.Surface
import java.io.DataInputStream
import java.io.DataOutputStream
import java.net.InetSocketAddress
import java.net.Socket
import java.nio.ByteBuffer
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.random.Random

/**
 * Native client for G3 Fusion `screencast_bridge` (protocol v5, mods/screencast/bridge/bridge.h).
 * Connects over Wi-Fi TCP (:47800), sends HELO for H.264 liveview (drone video + OSD), and feeds
 * incoming Annex-B access units directly into Android's hardware MediaCodec H.264 decoder Surface.
 */
class ScreencastReceiver(
    private val onState: (connected: Boolean, status: String, resolution: String, fps: Int) -> Unit,
) {
    companion object {
        private const val TAG = "ScreencastReceiver"
        private const val VERSION = 5
        private const val PIXFMT_H264 = 1
        private const val MAX_RECORD = 4 shl 20
    }

    private val running = AtomicBoolean(false)
    private var worker: Thread? = null
    @Volatile private var socket: Socket? = null

    fun start(context: Context, host: String, port: Int, surface: Surface) {
        stop()
        running.set(true)
        val appCtx = context.applicationContext
        worker = Thread({ runLoop(appCtx, host, port, surface) }, "g3-screencast-rx").apply { start() }
    }

    fun stop() {
        running.set(false)
        runCatching { socket?.close() }
        socket = null
        worker?.interrupt()
        worker = null
    }

    private fun runLoop(context: Context, host: String, port: Int, surface: Surface) {
        var codec: MediaCodec? = null
        var s: Socket? = null
        try {
            onState(false, "Conectando a Screen Cast ($host:$port)...", "", 0)
            s = WifiNetworkBinder.createTcpSocket(context)
            socket = s
            s.tcpNoDelay = true
            s.soTimeout = 5000
            s.connect(InetSocketAddress(host, port), 4000)

            val out = DataOutputStream(s.getOutputStream())
            val inp = DataInputStream(s.getInputStream())

            // Send HELO: length(24) + "HELO" + version(5) + nonce + pixfmt(1) + scale(0) + fps(0)
            val nonce = Random.nextInt(1, Int.MAX_VALUE)
            val helo = ByteBuffer.allocate(28).apply {
                putInt(24)
                put("HELO".toByteArray(Charsets.US_ASCII))
                putInt(VERSION)
                putInt(nonce)
                putInt(PIXFMT_H264)
                putInt(0)
                putInt(0)
            }.array()
            out.write(helo)
            out.flush()

            onState(true, "Esperando vídeo de las Goggles 3...", "", 0)
            var width = 1920
            var height = 1080
            var fps = 60
            var framesDecoded = 0
            var fpsWindowStart = System.nanoTime()
            val bufInfo = MediaCodec.BufferInfo()

            while (running.get()) {
                val len = inp.readInt()
                if (len < 4 || len > MAX_RECORD) throw IllegalStateException("Registro inválido: $len")
                val payload = ByteArray(len)
                inp.readFully(payload)
                val tag = String(payload, 0, 4, Charsets.US_ASCII)

                when (tag) {
                    "INFO" -> {
                        if (len >= 28) {
                            val bb = ByteBuffer.wrap(payload, 4, 24)
                            bb.int // version
                            bb.int // nonce
                            width = bb.int.coerceIn(320, 3840)
                            height = bb.int.coerceIn(240, 2160)
                            fps = bb.int.coerceIn(15, 120)
                            if (codec == null && surface.isValid) {
                                codec = createH264Decoder(width, height, surface)
                            }
                            onState(true, "Recibiendo FPV en directo", "${width}×${height}", fps)
                        }
                    }
                    "FRAM" -> {
                        if (len > 16) {
                            val bb = ByteBuffer.wrap(payload, 4, 12)
                            val ptsUs = bb.long
                            bb.int // seq
                            val auOffset = 16
                            val auLen = len - auOffset
                            if (codec == null && surface.isValid) {
                                codec = createH264Decoder(width, height, surface)
                            }
                            val dec = codec ?: continue
                            val inIdx = dec.dequeueInputBuffer(10_000)
                            if (inIdx >= 0) {
                                dec.getInputBuffer(inIdx)?.let { ib ->
                                    ib.clear()
                                    ib.put(payload, auOffset, auLen)
                                    dec.queueInputBuffer(inIdx, 0, auLen, ptsUs, 0)
                                }
                            }
                            while (true) {
                                val outIdx = dec.dequeueOutputBuffer(bufInfo, 0)
                                if (outIdx >= 0) {
                                    dec.releaseOutputBuffer(outIdx, true)
                                    framesDecoded++
                                } else {
                                    break
                                }
                            }
                            val now = System.nanoTime()
                            if (now - fpsWindowStart >= 1_000_000_000L) {
                                val measuredFps = framesDecoded
                                framesDecoded = 0
                                fpsWindowStart = now
                                onState(true, "En directo · $host", "${width}×${height}", measuredFps)
                            }
                        }
                    }
                    "DONE" -> {
                        val reason = String(payload, 4, len - 4, Charsets.UTF_8)
                        onState(false, "Transmisión cerrada: $reason", "", 0)
                        break
                    }
                }
            }
        } catch (e: Exception) {
            if (running.get()) {
                Log.w(TAG, "Screencast stopped: ${e.message}")
                onState(false, "Sin señal Screen Cast (actívalo en Goggles 3 → Mods → Screen Cast)", "", 0)
            }
        } finally {
            runCatching { codec?.stop() }
            runCatching { codec?.release() }
            runCatching { s?.close() }
            socket = null
        }
    }

    private fun createH264Decoder(width: Int, height: Int, surface: Surface): MediaCodec {
        val dec = MediaCodec.createDecoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
        val fmt = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height)
        dec.configure(fmt, surface, null, 0)
        dec.start()
        return dec
    }
}
