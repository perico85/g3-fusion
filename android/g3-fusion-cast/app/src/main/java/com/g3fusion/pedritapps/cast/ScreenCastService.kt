package com.g3fusion.pedritapps.cast

import android.app.Notification
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.Build
import android.os.Handler
import android.os.HandlerThread
import android.os.IBinder
import android.os.SystemClock
import android.util.Log
import android.view.KeyEvent
import androidx.core.app.NotificationCompat
import androidx.core.app.ServiceCompat
import com.g3fusion.pedritapps.G3CastApp
import com.g3fusion.pedritapps.MainActivity
import com.g3fusion.pedritapps.R
import com.g3fusion.pedritapps.model.CastConfig
import com.g3fusion.pedritapps.model.CastLayout
import com.g3fusion.pedritapps.model.CastTelemetry
import com.g3fusion.pedritapps.protocol.EyepieceProtocol
import com.g3fusion.pedritapps.protocol.WifiNetworkBinder
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import java.io.DataInputStream
import java.io.OutputStream
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean

class ScreenCastService : Service() {

    companion object {
        private const val TAG = "G3CastService"
        private const val NOTIF_ID = 3041

        const val ACTION_START = "com.g3fusion.pedritapps.ACTION_START"
        const val ACTION_STOP = "com.g3fusion.pedritapps.ACTION_STOP"
        const val ACTION_UPDATE_LIVE = "com.g3fusion.pedritapps.ACTION_UPDATE_LIVE"
        const val ACTION_RECENTER = "com.g3fusion.pedritapps.ACTION_RECENTER"
        const val ACTION_TOGGLE_CURTAIN = "com.g3fusion.pedritapps.ACTION_TOGGLE_CURTAIN"

        const val EXTRA_RESULT_CODE = "result_code"
        const val EXTRA_RESULT_DATA = "result_data"
        const val EXTRA_HOST = "host"
        const val EXTRA_PORT = "port"
        const val EXTRA_LAYOUT = "layout"
        const val EXTRA_FPS = "fps"
        const val EXTRA_BITRATE = "bitrate"
        const val EXTRA_ZOOM = "zoom"
        const val EXTRA_3DOF = "cinema_3dof"
        const val EXTRA_HEAD_GESTURES = "head_gestures"
        const val EXTRA_LIPSYNC_MS = "lipsync_ms"
        const val EXTRA_CURTAIN = "curtain"

        private val _telemetry = MutableStateFlow(CastTelemetry())
        val telemetry: StateFlow<CastTelemetry> = _telemetry.asStateFlow()

        fun startIntent(context: Context, resultCode: Int, data: Intent, cfg: CastConfig): Intent =
            Intent(context, ScreenCastService::class.java).apply {
                action = ACTION_START
                putExtra(EXTRA_RESULT_CODE, resultCode)
                putExtra(EXTRA_RESULT_DATA, data)
                putExtra(EXTRA_HOST, cfg.host)
                putExtra(EXTRA_PORT, cfg.port)
                putExtra(EXTRA_LAYOUT, cfg.layout.wireValue)
                putExtra(EXTRA_FPS, cfg.fps)
                putExtra(EXTRA_BITRATE, cfg.bitrateMbps)
                putExtra(EXTRA_ZOOM, cfg.theaterZoom)
                putExtra(EXTRA_3DOF, cfg.cinema3Dof)
                putExtra(EXTRA_HEAD_GESTURES, cfg.headGesturesMedia)
                putExtra(EXTRA_LIPSYNC_MS, cfg.lipSyncMs)
                putExtra(EXTRA_CURTAIN, cfg.amoledCurtainOnStart)
            }
    }

    private data class QueuedPacket(
        val record: ByteArray,
        val releaseAtNs: Long,
        val isKey: Boolean,
        val byteCount: Int,
    )

    private val running = AtomicBoolean(false)
    private var mediaProjection: MediaProjection? = null
    private var virtualDisplay: VirtualDisplay? = null
    private var encoder: MediaCodec? = null
    private var glRenderer: VirtualCinemaRenderer? = null
    private var glThread: HandlerThread? = null
    private var glHandler: Handler? = null
    private var socket: Socket? = null
    private var txLock = Any()
    private var txOut: OutputStream? = null
    private var curtainOverlay: AmoledCurtainOverlay? = null
    private lateinit var headGestures: HeadGestureController

    private val videoQueue = ArrayBlockingQueue<QueuedPacket>(40)
    @Volatile private var liveLipSyncMs = 0
    @Volatile private var live3Dof = false
    @Volatile private var liveHeadGestures = false
    @Volatile private var spsPps: ByteArray? = null

    private var encoderThread: Thread? = null
    private var senderThread: Thread? = null
    private var readerThread: Thread? = null
    private var pingThread: Thread? = null

    override fun onCreate() {
        super.onCreate()
        headGestures = HeadGestureController {
            HeadGestureController.dispatchMediaKey(this, KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE)
        }
        curtainOverlay = AmoledCurtainOverlay(this) {
            _telemetry.update { it.copy(curtainActive = false) }
        }
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP -> {
                stopCasting("Transmisión detenida")
                stopSelf()
                return START_NOT_STICKY
            }
            ACTION_RECENTER -> {
                glRenderer?.recenter()
                sendControl(EyepieceProtocol.CONTROL_RECENTER, true)
                return START_STICKY
            }
            ACTION_TOGGLE_CURTAIN -> {
                val overlay = curtainOverlay
                if (overlay != null) {
                    if (overlay.isShowing) {
                        overlay.hide()
                        _telemetry.update { it.copy(curtainActive = false) }
                    } else if (overlay.show()) {
                        _telemetry.update { it.copy(curtainActive = true) }
                    }
                }
                return START_STICKY
            }
            ACTION_UPDATE_LIVE -> {
                val zoom = intent.getFloatExtra(EXTRA_ZOOM, 0.92f)
                val dof = intent.getBooleanExtra(EXTRA_3DOF, false)
                val hg = intent.getBooleanExtra(EXTRA_HEAD_GESTURES, false)
                val ls = intent.getIntExtra(EXTRA_LIPSYNC_MS, 0)
                liveLipSyncMs = ls.coerceIn(0, 280)
                live3Dof = dof
                liveHeadGestures = hg
                glRenderer?.theaterZoom = zoom
                glRenderer?.cinema3Dof = dof
                headGestures.enabled = hg
                sendControl(EyepieceProtocol.CONTROL_HEADTRACK, dof || hg)
                return START_STICKY
            }
            ACTION_START -> {
                // MUST call startForeground(MEDIA_PROJECTION) BEFORE getMediaProjection() on Android 14+
                val notif = buildNotification("Conectando a DJI Goggles 3...")
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                    ServiceCompat.startForeground(
                        this,
                        NOTIF_ID,
                        notif,
                        ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION,
                    )
                } else {
                    startForeground(NOTIF_ID, notif)
                }

                val resultCode = intent.getIntExtra(EXTRA_RESULT_CODE, 0)
                @Suppress("DEPRECATION")
                val resultData = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    intent.getParcelableExtra(EXTRA_RESULT_DATA, Intent::class.java)
                } else {
                    intent.getParcelableExtra(EXTRA_RESULT_DATA)
                }
                if (resultData == null) {
                    stopCasting("Permiso de captura cancelado")
                    stopSelf()
                    return START_NOT_STICKY
                }

                val cfg = CastConfig(
                    host = intent.getStringExtra(EXTRA_HOST) ?: "192.168.4.1",
                    port = intent.getIntExtra(EXTRA_PORT, 4175),
                    layout = if (intent.getIntExtra(EXTRA_LAYOUT, 0) == 1) CastLayout.SBS_3D else CastLayout.MONO_2D,
                    fps = intent.getIntExtra(EXTRA_FPS, 60),
                    bitrateMbps = intent.getIntExtra(EXTRA_BITRATE, 12),
                    theaterZoom = intent.getFloatExtra(EXTRA_ZOOM, 0.92f),
                    cinema3Dof = intent.getBooleanExtra(EXTRA_3DOF, false),
                    headGesturesMedia = intent.getBooleanExtra(EXTRA_HEAD_GESTURES, false),
                    lipSyncMs = intent.getIntExtra(EXTRA_LIPSYNC_MS, 0),
                    amoledCurtainOnStart = intent.getBooleanExtra(EXTRA_CURTAIN, false),
                )
                startCasting(resultCode, resultData, cfg)
                return START_STICKY
            }
        }
        return START_NOT_STICKY
    }

    override fun onDestroy() {
        stopCasting("Servicio cerrado")
        super.onDestroy()
    }

    private fun startCasting(resultCode: Int, resultData: Intent, cfg: CastConfig) {
        stopCasting("Reiniciando...")
        running.set(true)
        liveLipSyncMs = cfg.lipSyncMs.coerceIn(0, 280)
        live3Dof = cfg.cinema3Dof
        liveHeadGestures = cfg.headGesturesMedia
        headGestures.enabled = cfg.headGesturesMedia
        headGestures.reset()
        spsPps = null
        videoQueue.clear()

        _telemetry.value = CastTelemetry(
            isCasting = true,
            connected = false,
            statusMessage = "Conectando a ${cfg.host}:${cfg.port}...",
        )

        val mpm = getSystemService(Context.MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        val projection = mpm.getMediaProjection(resultCode, resultData)
        if (projection == null) {
            stopCasting("No se pudo iniciar la captura de pantalla")
            stopSelf()
            return
        }
        mediaProjection = projection
        projection.registerCallback(
            object : MediaProjection.Callback() {
                override fun onStop() {
                    if (running.get()) {
                        stopCasting("Captura finalizada por el sistema")
                        stopSelf()
                    }
                }
            },
            null,
        )

        Thread({
            try {
                connectAndRun(projection, cfg)
            } catch (e: Exception) {
                Log.e(TAG, "Cast failed: ${e.message}", e)
                if (running.get()) {
                    _telemetry.update {
                        it.copy(
                            isCasting = false,
                            connected = false,
                            errorMessage = friendlyError(e, cfg),
                            statusMessage = "Error de conexión",
                        )
                    }
                    stopCasting(friendlyError(e, cfg), keepError = true)
                    stopSelf()
                }
            }
        }, "g3-cast-boot").start()
    }

    private fun connectAndRun(projection: MediaProjection, cfg: CastConfig) {
        // 1. Open low-latency TCP socket explicitly bound to Wi-Fi (bypasses Android 4G/5G cellular routing!)
        val s = if (cfg.host == "127.0.0.1") Socket() else WifiNetworkBinder.createTcpSocket(this)
        socket = s
        s.tcpNoDelay = true
        s.sendBufferSize = 1 shl 20
        s.connect(InetSocketAddress(cfg.host, cfg.port), 4500)
        val out = s.getOutputStream()
        txOut = out

        // 2. Send Configure (H.264, MONO 1920x1080 or SBS 2560x720) + HeadTracking toggle
        writeRecord(EyepieceProtocol.encodeConfigure("1", EyepieceProtocol.CODEC_H264, cfg.layout.wireValue))
        if (cfg.cinema3Dof || cfg.headGesturesMedia) {
            writeRecord(EyepieceProtocol.encodeControl(EyepieceProtocol.CONTROL_HEADTRACK, true))
        }

        // 3. Start TCP Reader (Info, Pose 100 Hz, Pong, Frame stats) + 1 Hz Ping
        readerThread = Thread({ readLoop(s) }, "g3-cast-rx").apply { start() }
        pingThread = Thread({ pingLoop() }, "g3-cast-ping").apply { start() }

        // 4. Configure Hardware MediaCodec H.264 Encoder
        val width = cfg.layout.width
        val height = cfg.layout.height
        val enc = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
        val fmt = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, cfg.bitrateMbps * 1_000_000)
            setInteger(MediaFormat.KEY_FRAME_RATE, cfg.fps)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1)
            setInteger(MediaFormat.KEY_REPEAT_PREVIOUS_FRAME_AFTER, 100_000)
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                setInteger(MediaFormat.KEY_LOW_LATENCY, 1)
            }
        }
        enc.configure(fmt, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        val encSurface = enc.createInputSurface()
        enc.start()
        encoder = enc

        // 5. Setup Virtual Cinema OpenGL ES 2.0 Surface (Zoom + 3DoF) with direct fallback
        var captureSurface = encSurface
        val useGl = cfg.layout == CastLayout.MONO_2D
        if (useGl) {
            val ht = HandlerThread("g3-cinema-gl").apply { start() }
            glThread = ht
            val h = Handler(ht.looper)
            glHandler = h
            val readyLatch = java.util.concurrent.CountDownLatch(1)
            var glSurf: android.view.Surface? = null
            h.post {
                val renderer = VirtualCinemaRenderer(encSurface, width, height).apply {
                    theaterZoom = cfg.theaterZoom
                    cinema3Dof = cfg.cinema3Dof
                }
                if (renderer.init()) {
                    glRenderer = renderer
                    glSurf = renderer.inputSurface
                    // Schedule render loop at target fps
                    val frameMs = (1000L / cfg.fps.coerceIn(24, 60)).coerceAtLeast(16L)
                    val ticker = object : Runnable {
                        override fun run() {
                            if (!running.get()) return
                            runCatching { renderer.drawFrame(System.nanoTime()) }
                            h.postDelayed(this, frameMs)
                        }
                    }
                    h.post(ticker)
                }
                readyLatch.countDown()
            }
            readyLatch.await(1500, TimeUnit.MILLISECONDS)
            glSurf?.let { captureSurface = it }
        }

        // 6. Create Android VirtualDisplay capturing the full phone screen (YouTube, Chrome, VLC, etc.)
        val density = resources.displayMetrics.densityDpi
        virtualDisplay = projection.createVirtualDisplay(
            "G3FusionCast",
            width,
            height,
            density,
            DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR,
            captureSurface,
            null,
            null,
        )

        // 7. Start Lip-Sync Sender & MediaCodec Drain threads
        senderThread = Thread({ senderLoop() }, "g3-cast-tx").apply { start() }
        encoderThread = Thread({ encoderDrainLoop(enc) }, "g3-cast-enc").apply { start() }

        _telemetry.update {
            it.copy(
                isCasting = true,
                connected = true,
                errorMessage = null,
                statusMessage = "Transmitiendo ${width}×${height} @ ${cfg.fps} fps → ${cfg.host}",
            )
        }

        if (cfg.amoledCurtainOnStart && curtainOverlay?.show() == true) {
            _telemetry.update { it.copy(curtainActive = true) }
        }
    }

    private fun encoderDrainLoop(enc: MediaCodec) {
        val info = MediaCodec.BufferInfo()
        val startUs = SystemClock.elapsedRealtimeNanos() / 1000L
        while (running.get()) {
            val idx = try {
                enc.dequeueOutputBuffer(info, 25_000)
            } catch (_: Exception) {
                break
            }
            if (idx >= 0) {
                try {
                    val buf = enc.getOutputBuffer(idx)
                    if (buf != null && info.size > 0) {
                        buf.position(info.offset)
                        buf.limit(info.offset + info.size)
                        val chunk = ByteArray(info.size)
                        buf.get(chunk)

                        val isConfig = (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG) != 0
                        if (isConfig) {
                            spsPps = chunk
                        } else {
                            val isKey = (info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME) != 0
                            val au = if (isKey && spsPps != null) {
                                val cfgBytes = spsPps!!
                                ByteArray(cfgBytes.size + chunk.size).also { out ->
                                    System.arraycopy(cfgBytes, 0, out, 0, cfgBytes.size)
                                    System.arraycopy(chunk, 0, out, cfgBytes.size, chunk.size)
                                }
                            } else {
                                chunk
                            }
                            val ptsUs = (SystemClock.elapsedRealtimeNanos() / 1000L - startUs).coerceAtLeast(1L)
                            val record = EyepieceProtocol.encodeVideo(
                                ptsUs = ptsUs,
                                codec = EyepieceProtocol.CODEC_H264,
                                isKeyFrame = isKey,
                                accessUnit = au,
                            )
                            val delayNs = liveLipSyncMs.toLong() * 1_000_000L
                            val pkt = QueuedPacket(record, System.nanoTime() + delayNs, isKey, au.size)
                            if (!videoQueue.offer(pkt)) {
                                // Drop oldest non-keyframe to stay low-latency
                                videoQueue.poll()
                                videoQueue.offer(pkt)
                            }
                        }
                    }
                } finally {
                    runCatching { enc.releaseOutputBuffer(idx, false) }
                }
            }
        }
    }

    private fun senderLoop() {
        var winStart = System.nanoTime()
        var frames = 0
        var bytes = 0L
        while (running.get()) {
            val pkt = try {
                videoQueue.poll(100, TimeUnit.MILLISECONDS)
            } catch (_: InterruptedException) {
                break
            } ?: continue

            val waitNs = pkt.releaseAtNs - System.nanoTime()
            if (waitNs > 1_000_000L) {
                try {
                    Thread.sleep(waitNs / 1_000_000L, (waitNs % 1_000_000L).toInt())
                } catch (_: InterruptedException) {
                    break
                }
            }
            try {
                writeRecord(pkt.record)
                frames++
                bytes += pkt.byteCount
                val now = System.nanoTime()
                if (now - winStart >= 1_000_000_000L) {
                    val dtSec = (now - winStart) / 1e9f
                    val fps = frames / dtSec
                    val mbps = (bytes * 8f) / (dtSec * 1_000_000f)
                    frames = 0
                    bytes = 0L
                    winStart = now
                    _telemetry.update { it.copy(fpsActual = fps, mbpsActual = mbps) }
                }
            } catch (e: Exception) {
                if (running.get()) {
                    Log.w(TAG, "Socket send failed: ${e.message}")
                    _telemetry.update { it.copy(errorMessage = "Conexión perdida con las Goggles 3") }
                    stopCasting("Conexión perdida con las Goggles 3", keepError = true)
                    stopSelf()
                }
                break
            }
        }
    }

    private fun readLoop(s: Socket) {
        try {
            val inp = DataInputStream(s.getInputStream())
            while (running.get()) {
                val len = inp.readInt()
                if (len <= 0 || len > EyepieceProtocol.MAX_RECORD) break
                val payload = ByteArray(len)
                inp.readFully(payload)
                when (val msg = EyepieceProtocol.decodeEnvelope(payload)) {
                    is EyepieceProtocol.Incoming.BridgePose -> {
                        val p = msg.pose
                        // eyepiece-rpc Pose already delivers yaw/pitch/roll in degrees
                        glRenderer?.updatePose(p.yaw, p.pitch)
                        headGestures.onPose(p.pitch)
                        _telemetry.update {
                            it.copy(poseYawDeg = p.yaw, posePitchDeg = p.pitch, poseActive = p.active)
                        }
                    }
                    is EyepieceProtocol.Incoming.BridgePong -> {
                        val nowUs = SystemClock.elapsedRealtimeNanos() / 1000L
                        val rtt = ((nowUs - msg.pcUs) / 1000L).toInt().coerceIn(0, 999)
                        _telemetry.update { it.copy(rttMs = rtt) }
                    }
                    is EyepieceProtocol.Incoming.BridgeFrame -> {
                        _telemetry.update {
                            it.copy(
                                decodeMs = msg.frame.decodeUs / 1000f,
                                droppedFrames = msg.frame.dropped,
                            )
                        }
                    }
                    is EyepieceProtocol.Incoming.ConfigureAck -> {
                        if (msg.status != EyepieceProtocol.CONFIGURE_READY) {
                            Log.w(TAG, "Bridge rejected configure: status=${msg.status}")
                            val reason = when (msg.status) {
                                3 -> "Las gafas rechazaron el modo seleccionado (el modo 3D SBS inalámbrico requiere reiniciar Remote Display en 3D; cambia a Cine 2D)."
                                else -> "Las gafas rechazaron la configuración de vídeo (código ${msg.status})."
                            }
                            _telemetry.update { it.copy(errorMessage = reason, statusMessage = reason) }
                        }
                    }
                    else -> Unit
                }
            }
        } catch (_: Exception) {
            // Socket closed cleanly on stop
        }
    }

    private fun pingLoop() {
        while (running.get()) {
            try {
                Thread.sleep(1000L)
                if (!running.get()) break
                writeRecord(EyepieceProtocol.encodePing(SystemClock.elapsedRealtimeNanos() / 1000L))
            } catch (_: Exception) {
                break
            }
        }
    }

    private fun sendControl(op: Int, enabled: Boolean) {
        if (!running.get()) return
        Thread({
            runCatching { writeRecord(EyepieceProtocol.encodeControl(op, enabled)) }
        }, "g3-cast-ctl").start()
    }

    private fun writeRecord(bytes: ByteArray) {
        synchronized(txLock) {
            val out = txOut ?: throw IllegalStateException("Socket closed")
            out.write(bytes)
            out.flush()
        }
    }

    private fun stopCasting(reason: String, keepError: Boolean = false) {
        running.set(false)
        curtainOverlay?.hide()
        videoQueue.clear()
        runCatching { virtualDisplay?.release() }
        virtualDisplay = null
        runCatching {
            glHandler?.post { glRenderer?.release() }
            glThread?.quitSafely()
        }
        glRenderer = null
        glHandler = null
        glThread = null
        runCatching { encoder?.stop() }
        runCatching { encoder?.release() }
        encoder = null
        runCatching { mediaProjection?.stop() }
        mediaProjection = null
        synchronized(txLock) {
            runCatching { socket?.close() }
            socket = null
            txOut = null
        }
        WifiNetworkBinder.unbindProcess(this)
        encoderThread?.interrupt()
        senderThread?.interrupt()
        readerThread?.interrupt()
        pingThread?.interrupt()
        encoderThread = null
        senderThread = null
        readerThread = null
        pingThread = null

        _telemetry.update { prev ->
            CastTelemetry(
                isCasting = false,
                connected = false,
                statusMessage = reason,
                errorMessage = if (keepError) prev.errorMessage ?: reason else null,
            )
        }
    }

    private fun friendlyError(e: Exception, cfg: CastConfig): String =
        "No se pudo conectar a ${cfg.host}:${cfg.port}. En tus Goggles 3 activa Network (Wi-Fi 5 GHz) y abre Remote Display, y conecta el móvil a ese Wi-Fi. (${e.message ?: "timeout"})"

    private fun buildNotification(text: String): Notification {
        val openIntent = PendingIntent.getActivity(
            this,
            0,
            Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
        val stopIntent = PendingIntent.getService(
            this,
            1,
            Intent(this, ScreenCastService::class.java).apply { action = ACTION_STOP },
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
        return NotificationCompat.Builder(this, G3CastApp.CHANNEL_CAST)
            .setSmallIcon(R.drawable.ic_g3_launcher_fg)
            .setContentTitle("G3 Fusion Cast · Activo")
            .setContentText(text)
            .setOngoing(true)
            .setContentIntent(openIntent)
            .addAction(0, "Detener", stopIntent)
            .build()
    }
}
