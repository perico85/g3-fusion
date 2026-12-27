package com.g3fusion.pedritapps.ui.screens

import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.BatteryChargingFull
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.Fullscreen
import androidx.compose.material.icons.rounded.FullscreenExit
import androidx.compose.material.icons.rounded.LiveTv
import androidx.compose.material.icons.rounded.Movie
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.SdStorage
import androidx.compose.material.icons.rounded.Stop
import androidx.compose.material.icons.rounded.Thermostat
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import com.g3fusion.pedritapps.model.DvrClip
import com.g3fusion.pedritapps.model.GogglesDevice
import com.g3fusion.pedritapps.model.GogglesInfo
import com.g3fusion.pedritapps.protocol.DvrCompanionClient
import com.g3fusion.pedritapps.protocol.G3Discovery
import com.g3fusion.pedritapps.protocol.ScreencastReceiver
import com.g3fusion.pedritapps.protocol.ScreencastSource
import com.g3fusion.pedritapps.ui.theme.G3Cyan
import com.g3fusion.pedritapps.ui.theme.G3Danger
import com.g3fusion.pedritapps.ui.theme.G3Emerald
import com.g3fusion.pedritapps.ui.theme.G3Ink
import com.g3fusion.pedritapps.ui.theme.G3Muted
import com.g3fusion.pedritapps.ui.theme.G3Outline
import com.g3fusion.pedritapps.ui.theme.G3Surface
import com.g3fusion.pedritapps.ui.theme.G3SurfaceHigh
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

@Composable
fun FpvFieldScreen(
    device: GogglesDevice,
    isFullscreen: Boolean,
    onFullscreenChange: (Boolean) -> Unit,
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()

    var watching by remember { mutableStateOf(false) }
    var source by remember { mutableStateOf(ScreencastSource.LIVEVIEW_H264) }
    var castStatus by remember { mutableStateOf("Pulsa Conectar para ver el vuelo FPV de tus Goggles 3 en el móvil") }
    var castRes by remember { mutableStateOf("") }
    var castFps by remember { mutableIntStateOf(0) }
    var surfaceRef by remember { mutableStateOf<Surface?>(null) }
    var showFullscreenHud by remember { mutableStateOf(true) }

    val receiver = remember {
        ScreencastReceiver { connected, msg, res, fps ->
            castStatus = msg
            castRes = res
            castFps = fps
            if (!connected && watching && msg.startsWith("Sin señal")) {
                watching = false
            }
        }
    }

    fun startStreamOn(surface: Surface, src: ScreencastSource) {
        castStatus = "Buscando Screen Cast en Wi-Fi..."
        scope.launch {
            val target = G3Discovery.discoverScreencast(context, device.host)
                ?: (device.host to G3Discovery.SCREENCAST_TCP_PORT)
            receiver.start(context, target.first, target.second, surface, src)
        }
    }

    // Automatically re-attach live stream when SurfaceView recreates during portrait <-> landscape rotation!
    LaunchedEffect(watching, surfaceRef, source) {
        val s = surfaceRef
        if (watching && s != null && s.isValid) {
            startStreamOn(s, source)
        } else if (!watching) {
            receiver.stop()
        }
    }

    // Auto-hide fullscreen overlay controls after 2.6 s for 100 % clean edge-to-edge viewing
    LaunchedEffect(isFullscreen, showFullscreenHud) {
        if (isFullscreen && showFullscreenHud) {
            delay(2600L)
            showFullscreenHud = false
        }
    }

    BackHandler(enabled = isFullscreen) {
        onFullscreenChange(false)
    }

    DisposableEffect(Unit) {
        onDispose {
            receiver.stop()
            onFullscreenChange(false)
        }
    }

    var gogglesInfo by remember { mutableStateOf<GogglesInfo?>(null) }
    var clips by remember { mutableStateOf<List<DvrClip>>(emptyList()) }
    var loadingDvr by remember { mutableStateOf(false) }
    var dvrStatus by remember { mutableStateOf<String?>(null) }
    var downloadingId by remember { mutableIntStateOf(-1) }
    var downloadProgress by remember { mutableFloatStateOf(0f) }

    fun refreshCompanion() {
        scope.launch {
            loadingDvr = true
            dvrStatus = null
            DvrCompanionClient.fetchInfo(context, device.host, device.httpPort).onSuccess { gogglesInfo = it }
            DvrCompanionClient.fetchClips(context, device.host, device.httpPort)
                .onSuccess { list ->
                    clips = list
                    if (list.isEmpty()) dvrStatus = "No se encontraron vídeos en la microSD todavía."
                }
                .onFailure {
                    dvrStatus = "Activa Network (5G) y Remote Display en tus Goggles 3 para listar tus DVR."
                }
            loadingDvr = false
        }
    }

    LaunchedEffect(device.host, device.reachable) {
        if (device.reachable) refreshCompanion()
    }

    // ---- FULLSCREEN HORIZONTAL MODE (YouTube-style edge-to-edge landscape!) ----
    if (isFullscreen) {
        Box(
            modifier = Modifier
                .fillMaxSize()
                .background(Color.Black)
                .clickable(
                    interactionSource = remember { MutableInteractionSource() },
                    indication = null,
                ) { showFullscreenHud = !showFullscreenHud },
        ) {
            FpvSurfaceView(
                modifier = Modifier.fillMaxSize(),
                onSurfaceReady = { surfaceRef = it },
                onSurfaceGone = {
                    surfaceRef = null
                    receiver.stop()
                },
            )

            if (showFullscreenHud) {
                // Top-left live status badge
                if (castRes.isNotEmpty()) {
                    Text(
                        text = "$castRes · $castFps fps",
                        color = Color.White,
                        fontSize = 12.sp,
                        fontWeight = FontWeight.Bold,
                        modifier = Modifier
                            .align(Alignment.TopStart)
                            .padding(16.dp)
                            .clip(RoundedCornerShape(8.dp))
                            .background(Color.Black.copy(alpha = 0.55f))
                            .padding(horizontal = 10.dp, vertical = 5.dp),
                    )
                }

                // Bottom bar with Source toggle + Disconnect + Exit Fullscreen
                Row(
                    modifier = Modifier
                        .align(Alignment.BottomCenter)
                        .fillMaxWidth()
                        .background(Color.Black.copy(alpha = 0.55f))
                        .padding(horizontal = 16.dp, vertical = 10.dp),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        FilterChip(
                            selected = source == ScreencastSource.LIVEVIEW_H264,
                            onClick = {
                                source = ScreencastSource.LIVEVIEW_H264
                                showFullscreenHud = true
                            },
                            label = { Text("Con OSD (60 fps)", fontSize = 12.sp) },
                        )
                        FilterChip(
                            selected = source == ScreencastSource.CLEAN_DRONE_NV12,
                            onClick = {
                                source = ScreencastSource.CLEAN_DRONE_NV12
                                showFullscreenHud = true
                            },
                            label = { Text("Cámara limpia (sin marcas)", fontSize = 12.sp) },
                        )
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                        if (watching) {
                            OutlinedButton(
                                onClick = {
                                    watching = false
                                    receiver.stop()
                                    onFullscreenChange(false)
                                },
                            ) {
                                Text("Desconectar", color = Color(0xFFFCA5A5), fontSize = 12.sp)
                            }
                        }
                        IconButton(
                            onClick = { onFullscreenChange(false) },
                            modifier = Modifier
                                .clip(CircleShape)
                                .background(Color.White.copy(alpha = 0.16f)),
                        ) {
                            Icon(Icons.Rounded.FullscreenExit, contentDescription = "Salir de pantalla completa", tint = Color.White)
                        }
                    }
                }
            }
        }
        return
    }

    // ---- NORMAL PORTRAIT VIEW ----
    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 16.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        // 1. Live FPV Spectator View (Screen Cast over Wi-Fi 5 GHz)
        Card(
            colors = CardDefaults.cardColors(containerColor = G3Surface),
            border = BorderStroke(1.dp, if (watching) G3Emerald else G3Outline),
            shape = RoundedCornerShape(18.dp),
        ) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Icon(Icons.Rounded.LiveTv, contentDescription = null, tint = G3Cyan)
                        Spacer(Modifier.width(8.dp))
                        Text("Visor Espectador FPV", color = G3Ink, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                    }
                    if (castRes.isNotEmpty()) {
                        Text("$castRes · $castFps fps", color = G3Emerald, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                    }
                }

                // Source picker: Liveview (+OSD) vs Clean Drone Camera (no OSD / no DJI watermark)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilterChip(
                        selected = source == ScreencastSource.LIVEVIEW_H264,
                        onClick = { source = ScreencastSource.LIVEVIEW_H264 },
                        label = { Text("Liveview (+ OSD)", fontSize = 12.sp) },
                    )
                    FilterChip(
                        selected = source == ScreencastSource.CLEAN_DRONE_NV12,
                        onClick = { source = ScreencastSource.CLEAN_DRONE_NV12 },
                        label = { Text("Cámara limpia (sin marcas)", fontSize = 12.sp) },
                    )
                }

                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .aspectRatio(16f / 9f)
                        .clip(RoundedCornerShape(12.dp))
                        .background(Color.Black),
                    contentAlignment = Alignment.Center,
                ) {
                    FpvSurfaceView(
                        modifier = Modifier.fillMaxSize(),
                        onSurfaceReady = { surfaceRef = it },
                        onSurfaceGone = {
                            surfaceRef = null
                            if (!isFullscreen) receiver.stop()
                        },
                    )
                    if (!watching) {
                        Text(
                            text = castStatus,
                            color = G3Muted,
                            fontSize = 12.sp,
                            modifier = Modifier.padding(16.dp),
                        )
                    }

                    // YouTube-style Fullscreen Horizontal button in bottom-right corner!
                    IconButton(
                        onClick = {
                            if (!watching && surfaceRef != null) watching = true
                            showFullscreenHud = true
                            onFullscreenChange(true)
                        },
                        modifier = Modifier
                            .align(Alignment.BottomEnd)
                            .padding(8.dp)
                            .size(40.dp)
                            .clip(CircleShape)
                            .background(Color.Black.copy(alpha = 0.65f)),
                    ) {
                        Icon(
                            Icons.Rounded.Fullscreen,
                            contentDescription = "Pantalla completa horizontal",
                            tint = Color.White,
                        )
                    }
                }

                Text(
                    "Nota: la etiqueta «LIVE / EN DIRECTO» del modo Liveview la inserta la propia DJI Goggles 3 en su vídeo con OSD. Si quieres imagen 100 % limpia sin marcas ni OSD (con dron enlazado), elige «Cámara limpia».",
                    color = G3Muted,
                    fontSize = 11.sp,
                    lineHeight = 15.sp,
                )

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(
                        onClick = {
                            if (watching) {
                                watching = false
                                receiver.stop()
                                castStatus = "Visor desconectado"
                            } else {
                                watching = true
                            }
                        },
                        modifier = Modifier.weight(1f).height(48.dp),
                        colors = ButtonDefaults.buttonColors(
                            containerColor = if (watching) G3Danger else G3Emerald,
                            contentColor = if (watching) Color.White else Color(0xFF031B12),
                        ),
                    ) {
                        Icon(
                            if (watching) Icons.Rounded.Stop else Icons.Rounded.LiveTv,
                            contentDescription = null,
                            modifier = Modifier.size(20.dp),
                        )
                        Spacer(Modifier.width(8.dp))
                        Text(
                            if (watching) "Desconectar" else "Ver vuelo FPV",
                            fontWeight = FontWeight.Bold,
                        )
                    }
                    OutlinedButton(
                        onClick = {
                            if (!watching) watching = true
                            showFullscreenHud = true
                            onFullscreenChange(true)
                        },
                        modifier = Modifier.height(48.dp),
                    ) {
                        Icon(Icons.Rounded.Fullscreen, contentDescription = null, modifier = Modifier.size(20.dp))
                        Spacer(Modifier.width(4.dp))
                        Text("Horizontal", fontSize = 12.sp)
                    }
                }
            }
        }

        // 2. Live Goggles Telemetry Strip
        gogglesInfo?.let { info ->
            Card(
                colors = CardDefaults.cardColors(containerColor = G3Surface),
                border = BorderStroke(1.dp, G3Outline),
                shape = RoundedCornerShape(16.dp),
            ) {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(12.dp),
                    horizontalArrangement = Arrangement.SpaceEvenly,
                ) {
                    InfoPill(Icons.Rounded.BatteryChargingFull, "Batería", if (info.battery >= 0) "${info.battery}%" else "--")
                    InfoPill(Icons.Rounded.Thermostat, "CPU", if (info.cpuC >= 0) "${info.cpuC} °C" else "--")
                    InfoPill(
                        Icons.Rounded.SdStorage,
                        "microSD libre",
                        if (info.sdTotalMb > 0) "%.1f GB".format(info.sdFreeMb / 1024.0) else "--",
                    )
                }
            }
        }

        // 3. 1-Tap DVR Downloader to Android Gallery
        Card(
            colors = CardDefaults.cardColors(containerColor = G3Surface),
            border = BorderStroke(1.dp, G3Outline),
            shape = RoundedCornerShape(18.dp),
        ) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Icon(Icons.Rounded.Movie, contentDescription = null, tint = G3Cyan)
                        Spacer(Modifier.width(8.dp))
                        Column {
                            Text("Clips DVR de la microSD", color = G3Ink, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                            Text("Descarga directa a tu Galería en 1 toque", color = G3Muted, fontSize = 12.sp)
                        }
                    }
                    OutlinedButton(onClick = { refreshCompanion() }, enabled = !loadingDvr) {
                        Icon(Icons.Rounded.Refresh, contentDescription = null, modifier = Modifier.size(16.dp))
                        Spacer(Modifier.width(4.dp))
                        Text(if (loadingDvr) "..." else "Actualizar", fontSize = 12.sp)
                    }
                }

                dvrStatus?.let { msg ->
                    Text(msg, color = G3Muted, fontSize = 12.sp)
                }

                clips.forEach { clip ->
                    val isThis = downloadingId == clip.id
                    Column(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(12.dp))
                            .background(G3SurfaceHigh)
                            .padding(10.dp),
                        verticalArrangement = Arrangement.spacedBy(6.dp),
                    ) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text(clip.name, color = G3Ink, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
                                Text(
                                    "%.1f MB".format(clip.sizeBytes / (1024.0 * 1024.0)),
                                    color = G3Muted,
                                    fontSize = 11.sp,
                                )
                            }
                            Button(
                                onClick = {
                                    if (downloadingId >= 0) return@Button
                                    downloadingId = clip.id
                                    downloadProgress = 0f
                                    scope.launch {
                                        val res = DvrCompanionClient.downloadClipToGallery(
                                            context = context,
                                            host = device.host,
                                            httpPort = device.httpPort,
                                            clip = clip,
                                            onProgress = { downloadProgress = it },
                                        )
                                        dvrStatus = res.getOrElse { "Error al descargar: ${it.message}" }
                                        downloadingId = -1
                                    }
                                },
                                enabled = downloadingId < 0,
                                modifier = Modifier.height(40.dp),
                            ) {
                                Icon(Icons.Rounded.Download, contentDescription = null, modifier = Modifier.size(16.dp))
                                Spacer(Modifier.width(4.dp))
                                Text(if (isThis) "${(downloadProgress * 100).toInt()}%" else "Guardar", fontSize = 12.sp)
                            }
                        }
                        if (isThis) {
                            LinearProgressIndicator(
                                progress = { downloadProgress },
                                modifier = Modifier.fillMaxWidth(),
                                color = G3Emerald,
                            )
                        }
                    }
                }
            }
        }

        Spacer(Modifier.height(12.dp))
    }
}

@Composable
private fun FpvSurfaceView(
    modifier: Modifier,
    onSurfaceReady: (Surface) -> Unit,
    onSurfaceGone: () -> Unit,
) {
    AndroidView(
        modifier = modifier,
        factory = { ctx ->
            SurfaceView(ctx).apply {
                keepScreenOn = true
                holder.addCallback(object : SurfaceHolder.Callback {
                    override fun surfaceCreated(holder: SurfaceHolder) {
                        onSurfaceReady(holder.surface)
                    }

                    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
                        onSurfaceReady(holder.surface)
                    }

                    override fun surfaceDestroyed(holder: SurfaceHolder) {
                        onSurfaceGone()
                    }
                })
            }
        },
    )
}

@Composable
private fun InfoPill(icon: androidx.compose.ui.graphics.vector.ImageVector, label: String, value: String) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        Icon(icon, contentDescription = null, tint = G3Cyan, modifier = Modifier.size(20.dp))
        Text(value, color = G3Ink, fontWeight = FontWeight.Bold, fontSize = 14.sp)
        Text(label, color = G3Muted, fontSize = 11.sp)
    }
}
