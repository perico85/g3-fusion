package com.g3fusion.pedritapps.protocol

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.ImageFormat
import android.graphics.Rect
import android.graphics.YuvImage
import android.media.MediaCodec
import android.media.MediaFormat
import android.util.Log
import android.view.Surface
import java.io.ByteArrayOutputStream
import java.io.DataInputStream
import java.io.DataOutputStream
import java.net.InetSocketAddress
import java.net.Socket
import java.nio.ByteBuffer
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.random.Random

enum class ScreencastSource(val pixfmt: Int, val scale: Int, val fps: Int) {
    /** DJI's hardware H.264 liveview (1080p 60 fps, includes OSD & DJI liveview badge). */
    LIVEVIEW_H264(pixfmt = 1, scale = 0, fps = 0),

    /** Raw drone camera without OSD, menus or DJI watermark (720x540 @ 30 fps NV12). */
    CLEAN_DRONE_NV12(pixfmt = 2, scale = 2, fps = 30),
}

/**
 * Native client for G3 Fusion `screencast_bridge` (protocol v5, mods/screencast/bridge/bridge.h).
 * Supports BOTH:
 *  - LIVEVIEW_H264: hardware MediaCodec H.264 decode directly to Surface
 *  - CLEAN_DRONE_NV12: raw drone camera feed without OSD or DJI "LIVE / EN DIRECTO" badge
 */
class ScreencastReceiver(
    private val onState: (connected: Boolean, status: String, resolution: String, fps: Int) -> Unit,
) {
    companion object {
        private const val TAG = "ScreencastReceiver"
        private const val VERSION = 5
        private const val MAX_RECORD = 4 shl 20
    }

    private val running = AtomicBoolean(false)
    private var worker: Thread? = null
    @Volatile private var socket: Socket? = null

    fun start(
        context: Context,
        host: String,
        port: Int,
        surface: Surface,
        source: ScreencastSource = ScreencastSource.LIVEVIEW_H264,
    ) {
        stop()
        running.set(true)
        val appCtx = context.applicationContext
        worker = Thread({ runLoop(appCtx, host, port, surface, source) }, "g3-screencast-rx").apply { start() }
    }

    fun stop() {
        running.set(false)
        runCatching { socket?.close() }
        socket = null
        worker?.interrupt()
        worker = null
    }

    private fun runLoop(
        context: Context,
        host: String,
        port: Int,
        surface: Surface,
        source: ScreencastSource,
    ) {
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

            // Send HELO: length(24) + "HELO" + version(5) + nonce + pixfmt + scale + fps
            val nonce = Random.nextInt(1, Int.MAX_VALUE)
            val helo = ByteBuffer.allocate(28).apply {
                putInt(24)
                put("HELO".toByteArray(Charsets.US_ASCII))
                putInt(VERSION)
                putInt(nonce)
                putInt(source.pixfmt)
                putInt(source.scale)
                putInt(source.fps)
            }.array()
            out.write(helo)
            out.flush()

            onState(true, "Esperando vídeo de las Goggles 3...", "", 0)
            var width = if (source == ScreencastSource.CLEAN_DRONE_NV12) 720 else 1920
            var height = if (source == ScreencastSource.CLEAN_DRONE_NV12) 540 else 1080
            var fps = 60
            var pixfmt = source.pixfmt
            var framesDecoded = 0
            var fpsWindowStart = System.nanoTime()
            val bufInfo = MediaCodec.BufferInfo()
            var nv21Buf = ByteArray(0)
            val jpegOut = ByteArrayOutputStream(96 * 1024)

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
                            width = bb.int.coerceIn(160, 3840)
                            height = bb.int.coerceIn(120, 2160)
                            fps = bb.int.coerceIn(1, 120)
                            pixfmt = bb.int
                            if (pixfmt == ScreencastSource.LIVEVIEW_H264.pixfmt && codec == null && surface.isValid) {
                                codec = createH264Decoder(width, height, surface)
                            }
                            onState(true, "Recibiendo FPV", "${width}×${height}", fps)
                        }
                    }
                    "FRAM" -> {
                        if (len > 16) {
                            val bb = ByteBuffer.wrap(payload, 4, 12)
                            val ptsUs = bb.long
                            bb.int // seq
                            val auOffset = 16
                            val auLen = len - auOffset

                            if (pixfmt == ScreencastSource.CLEAN_DRONE_NV12.pixfmt) {
                                // Raw NV12 (Y then interleaved U,V) -> NV21 (Y then V,U) -> Surface canvas
                                val expected = width * height * 3 / 2
                                if (auLen >= expected && surface.isValid) {
                                    if (nv21Buf.size != expected) nv21Buf = ByteArray(expected)
                                    val ySize = width * height
                                    System.arraycopy(payload, auOffset, nv21Buf, 0, ySize)
                                    var i = 0
                                    val uvSize = ySize / 2
                                    val uvBase = auOffset + ySize
                                    while (i + 1 < uvSize) {
                                        nv21Buf[ySize + i] = payload[uvBase + i + 1]     // V
                                        nv21Buf[ySize + i + 1] = payload[uvBase + i]     // U
                                        i += 2
                                    }
                                    jpegOut.reset()
                                    YuvImage(nv21Buf, ImageFormat.NV21, width, height, null)
                                        .compressToJpeg(Rect(0, 0, width, height), 85, jpegOut)
                                    val bmp = BitmapFactory.decodeByteArray(jpegOut.toByteArray(), 0, jpegOut.size())
                                    if (bmp != null) {
                                        drawBitmapToSurface(surface, bmp)
                                        bmp.recycle()
                                        framesDecoded++
                                    }
                                }
                            } else {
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
                            }

                            val now = System.nanoTime()
                            if (now - fpsWindowStart >= 1_000_000_000L) {
                                val measuredFps = framesDecoded
                                framesDecoded = 0
                                fpsWindowStart = now
                                val modeTag = if (pixfmt == ScreencastSource.CLEAN_DRONE_NV12.pixfmt) "Sin OSD" else "OSD"
                                onState(true, "$modeTag · $host", "${width}×${height}", measuredFps)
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
                val hint = if (source == ScreencastSource.CLEAN_DRONE_NV12) {
                    "Cámara limpia sin señal (requiere dron encendido y enlazado a las gafas)"
                } else {
                    "Sin señal Screen Cast (actívalo en Goggles 3 → Mods → Screen Cast)"
                }
                onState(false, hint, "", 0)
            }
        } finally {
            runCatching { codec?.stop() }
            runCatching { codec?.release() }
            runCatching { s?.close() }
            socket = null
        }
    }

    private fun drawBitmapToSurface(surface: Surface, bmp: Bitmap) {
        val canvas = runCatching { surface.lockHardwareCanvas() }.getOrNull()
            ?: runCatching { surface.lockCanvas(null) }.getOrNull()
            ?: return
        try {
            canvas.drawColor(android.graphics.Color.BLACK)
            val cw = canvas.width.toFloat()
            val ch = canvas.height.toFloat()
            val bw = bmp.width.toFloat()
            val bh = bmp.height.toFloat()
            val scale = minOf(cw / bw, ch / bh)
            val dw = (bw * scale).toInt()
            val dh = (bh * scale).toInt()
            val left = ((cw - dw) / 2f).toInt()
            val top = ((ch - dh) / 2f).toInt()
            canvas.drawBitmap(bmp, null, Rect(left, top, left + dw, top + dh), null)
        } finally {
            runCatching { surface.unlockCanvasAndPost(canvas) }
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
