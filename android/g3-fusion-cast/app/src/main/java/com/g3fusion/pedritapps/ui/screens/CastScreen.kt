package com.g3fusion.pedritapps.ui.screens

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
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
import androidx.compose.material.icons.rounded.Bluetooth
import androidx.compose.material.icons.rounded.Cast
import androidx.compose.material.icons.rounded.CenterFocusStrong
import androidx.compose.material.icons.rounded.DarkMode
import androidx.compose.material.icons.rounded.ExpandLess
import androidx.compose.material.icons.rounded.ExpandMore
import androidx.compose.material.icons.rounded.Headphones
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.Security
import androidx.compose.material.icons.rounded.Stop
import androidx.compose.material.icons.rounded.AutoAwesome
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material.icons.rounded.Wifi
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.g3fusion.pedritapps.model.CastConfig
import com.g3fusion.pedritapps.model.CastLayout
import com.g3fusion.pedritapps.model.CastTelemetry
import com.g3fusion.pedritapps.model.GogglesDevice
import com.g3fusion.pedritapps.model.PermissionChecklist
import com.g3fusion.pedritapps.ui.theme.G3Amber
import com.g3fusion.pedritapps.ui.theme.G3Cyan
import com.g3fusion.pedritapps.ui.theme.G3Danger
import com.g3fusion.pedritapps.ui.theme.G3Emerald
import com.g3fusion.pedritapps.ui.theme.G3Ink
import com.g3fusion.pedritapps.ui.theme.G3Muted
import com.g3fusion.pedritapps.ui.theme.G3Outline
import com.g3fusion.pedritapps.ui.theme.G3Surface
import com.g3fusion.pedritapps.ui.theme.G3SurfaceHigh
import com.g3fusion.pedritapps.util.LipSyncBeepTester
import kotlinx.coroutines.delay
import kotlin.math.roundToInt

@Composable
fun CastScreen(
    device: GogglesDevice,
    searching: Boolean,
    config: CastConfig,
    telemetry: CastTelemetry,
    perms: PermissionChecklist,
    onConfigChange: (CastConfig) -> Unit,
    onScanGoggles: () -> Unit,
    onStartCast: () -> Unit,
    onStopCast: () -> Unit,
    onRecenter3Dof: () -> Unit,
    onToggleCurtain: () -> Unit,
    onOpenWifi: () -> Unit,
    onOpenBluetooth: () -> Unit,
    onOpenOverlayPerm: () -> Unit,
    onOpenPermissionsTab: () -> Unit,
) {
    var showAdvanced by remember { mutableStateOf(false) }
    var showLipSyncTester by remember { mutableStateOf(false) }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 16.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        // 1. Missing permissions gentle 1-tap banner
        if (!perms.allReady) {
            Card(
                colors = CardDefaults.cardColors(containerColor = Color(0xFF241B0B)),
                border = BorderStroke(1.dp, G3Amber.copy(alpha = 0.55f)),
                shape = RoundedCornerShape(16.dp),
            ) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(12.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Icon(Icons.Rounded.Security, contentDescription = null, tint = G3Amber)
                    Spacer(Modifier.width(10.dp))
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            "Activa los permisos recomendados",
                            color = G3Ink,
                            fontWeight = FontWeight.SemiBold,
                            fontSize = 14.sp,
                        )
                        Text(
                            "Para Cortina AMOLED y evitar cortes en segundo plano.",
                            color = G3Muted,
                            fontSize = 12.sp,
                        )
                    }
                    TextButton(onClick = onOpenPermissionsTab) {
                        Text("Configurar", color = G3Amber, fontWeight = FontWeight.Bold)
                    }
                }
            }
        }

        // 2. Goggles 3 Auto-Discovery Status Card
        Card(
            colors = CardDefaults.cardColors(containerColor = G3Surface),
            border = BorderStroke(
                1.dp,
                if (device.reachable || telemetry.connected) G3Emerald.copy(alpha = 0.65f) else G3Outline,
            ),
            shape = RoundedCornerShape(18.dp),
        ) {
            Column(
                modifier = Modifier.padding(14.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(
                        modifier = Modifier
                            .size(12.dp)
                            .clip(CircleShape)
                            .background(
                                when {
                                    telemetry.connected -> G3Emerald
                                    device.reachable -> G3Emerald
                                    searching -> G3Cyan
                                    else -> G3Amber
                                }
                            )
                    )
                    Spacer(Modifier.width(10.dp))
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            text = when {
                                telemetry.connected -> "Transmitiendo a DJI Goggles 3"
                                device.reachable -> "DJI Goggles 3 lista · ${device.host}"
                                searching -> "Buscando Goggles 3 en Wi-Fi..."
                                else -> device.label
                            },
                            color = G3Ink,
                            fontWeight = FontWeight.Bold,
                            fontSize = 15.sp,
                        )
                        Text(
                            text = device.diagnosticHint,
                            color = if (device.pcDisplayMissing) G3Amber else G3Muted,
                            fontSize = 12.sp,
                            lineHeight = 16.sp,
                        )
                    }
                }

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    OutlinedButton(
                        onClick = onOpenWifi,
                        modifier = Modifier.weight(1f).height(44.dp),
                        contentPadding = PaddingValues(horizontal = 10.dp),
                    ) {
                        Icon(Icons.Rounded.Wifi, contentDescription = null, modifier = Modifier.size(18.dp))
                        Spacer(Modifier.width(6.dp))
                        Text("Wi-Fi", fontSize = 13.sp)
                    }
                    OutlinedButton(
                        onClick = onOpenBluetooth,
                        modifier = Modifier.weight(1f).height(44.dp),
                        contentPadding = PaddingValues(horizontal = 10.dp),
                    ) {
                        Icon(Icons.Rounded.Bluetooth, contentDescription = null, modifier = Modifier.size(18.dp))
                        Spacer(Modifier.width(6.dp))
                        Text("Cascos BT", fontSize = 13.sp)
                    }
                    OutlinedButton(
                        onClick = onScanGoggles,
                        modifier = Modifier.weight(1f).height(44.dp),
                        contentPadding = PaddingValues(horizontal = 10.dp),
                    ) {
                        Icon(Icons.Rounded.Refresh, contentDescription = null, modifier = Modifier.size(18.dp))
                        Spacer(Modifier.width(6.dp))
                        Text(if (searching) "..." else "Buscar", fontSize = 13.sp)
                    }
                }
            }
        }

        // 3. HUGE 1-TAP PRIMARY ACTION BUTTON
        Button(
            onClick = if (telemetry.isCasting) onStopCast else onStartCast,
            modifier = Modifier
                .fillMaxWidth()
                .height(64.dp),
            shape = RoundedCornerShape(18.dp),
            colors = ButtonDefaults.buttonColors(
                containerColor = if (telemetry.isCasting) G3Danger else G3Cyan,
                contentColor = if (telemetry.isCasting) Color.White else Color(0xFF04131E),
            ),
        ) {
            Icon(
                imageVector = if (telemetry.isCasting) Icons.Rounded.Stop else Icons.Rounded.PlayArrow,
                contentDescription = null,
                modifier = Modifier.size(28.dp),
            )
            Spacer(Modifier.width(10.dp))
            Text(
                text = if (telemetry.isCasting) "DETENER TRANSMISIÓN" else "TRANSMITIR PANTALLA A GOGGLES 3",
                fontSize = 15.sp,
                fontWeight = FontWeight.ExtraBold,
                letterSpacing = 0.5.sp,
            )
        }

        // Live telemetry strip while casting (or friendly error card)
        if (telemetry.isCasting) {
            Card(
                colors = CardDefaults.cardColors(containerColor = Color(0xFF08241C)),
                border = BorderStroke(1.dp, G3Emerald.copy(alpha = 0.55f)),
                shape = RoundedCornerShape(16.dp),
            ) {
                Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text(
                        "¡Listo! Ahora abre YouTube, Chrome, VLC o cualquier app — se ve en tus gafas y el sonido va por tus cascos Bluetooth.",
                        color = Color(0xFFD1FAE5),
                        fontSize = 13.sp,
                    )
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                    ) {
                        StatBadge("FPS", "%.0f".format(telemetry.fpsActual))
                        StatBadge("Bitrate", "%.1f Mbps".format(telemetry.mbpsActual))
                        StatBadge("Red", "${telemetry.rttMs} ms")
                        StatBadge("IMU", if (telemetry.poseActive) "100 Hz" else "Off")
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedButton(
                            onClick = {
                                if (!perms.overlayGranted) onOpenOverlayPerm() else onToggleCurtain()
                            },
                            modifier = Modifier.weight(1f),
                        ) {
                            Icon(Icons.Rounded.DarkMode, contentDescription = null, modifier = Modifier.size(18.dp))
                            Spacer(Modifier.width(6.dp))
                            Text(if (telemetry.curtainActive) "Quitar atenuador" else "Brillo mín. + Bloqueo", fontSize = 12.sp)
                        }
                        if (config.cinema3Dof) {
                            OutlinedButton(onClick = onRecenter3Dof, modifier = Modifier.weight(1f)) {
                                Icon(Icons.Rounded.CenterFocusStrong, contentDescription = null, modifier = Modifier.size(18.dp))
                                Spacer(Modifier.width(6.dp))
                                Text("Recentrar 3DoF", fontSize = 12.sp)
                            }
                        }
                    }
                    if (!telemetry.errorMessage.isNullOrBlank()) {
                        Text(
                            text = telemetry.errorMessage,
                            color = Color(0xFFFECACA),
                            fontSize = 12.sp,
                        )
                    }
                }
            }
        } else if (!telemetry.errorMessage.isNullOrBlank()) {
            Card(
                colors = CardDefaults.cardColors(containerColor = Color(0xFF2A1115)),
                border = BorderStroke(1.dp, G3Danger.copy(alpha = 0.55f)),
                shape = RoundedCornerShape(14.dp),
            ) {
                Text(
                    text = telemetry.errorMessage,
                    color = Color(0xFFFECACA),
                    fontSize = 13.sp,
                    modifier = Modifier.padding(12.dp),
                )
            }
        }

        // 4. Video Format & Speed (Super Simple Chips)
        Card(
            colors = CardDefaults.cardColors(containerColor = G3Surface),
            border = BorderStroke(1.dp, G3Outline),
            shape = RoundedCornerShape(18.dp),
        ) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Rounded.Cast, contentDescription = null, tint = G3Cyan, modifier = Modifier.size(20.dp))
                    Spacer(Modifier.width(8.dp))
                    Text("Modo de Cine OLED", color = G3Ink, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                }

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilterChip(
                        selected = config.layout == CastLayout.MONO_2D,
                        onClick = { onConfigChange(config.copy(layout = CastLayout.MONO_2D)) },
                        label = { Text("2D Cine 1080p") },
                    )
                    FilterChip(
                        selected = config.layout == CastLayout.SBS_3D,
                        onClick = { onConfigChange(config.copy(layout = CastLayout.SBS_3D)) },
                        label = { Text("YouTube 3D SBS") },
                    )
                }

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilterChip(
                        selected = config.fps == 60,
                        onClick = { onConfigChange(config.copy(fps = 60, bitrateMbps = 12)) },
                        label = { Text("60 fps Fluido") },
                    )
                    FilterChip(
                        selected = config.fps == 30,
                        onClick = { onConfigChange(config.copy(fps = 30, bitrateMbps = 8)) },
                        label = { Text("30 fps Ahorro") },
                    )
                }

                if (config.layout == CastLayout.MONO_2D) {
                    Column {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                        ) {
                            Text("Tamaño de pantalla (Zoom Cine)", color = G3Muted, fontSize = 13.sp)
                            Text("${(config.theaterZoom * 100).roundToInt()} %", color = G3Cyan, fontWeight = FontWeight.Bold, fontSize = 13.sp)
                        }
                        Slider(
                            value = config.theaterZoom,
                            onValueChange = { onConfigChange(config.copy(theaterZoom = it)) },
                            valueRange = 0.65f..1.0f,
                        )
                    }
                }
            }
        }

        // 5. Smart Features Card (3DoF Vision Pro, AMOLED Curtain, Head Gestures, Bluetooth Lip-Sync)
        Card(
            colors = CardDefaults.cardColors(containerColor = G3Surface),
            border = BorderStroke(1.dp, G3Outline),
            shape = RoundedCornerShape(18.dp),
        ) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Icon(Icons.Rounded.AutoAwesome, contentDescription = null, tint = G3Emerald, modifier = Modifier.size(20.dp))
                    Spacer(Modifier.width(8.dp))
                    Text("Funciones Inteligentes", color = G3Ink, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                }

                FeatureToggleRow(
                    title = "Cine Virtual 3DoF (estilo Vision Pro)",
                    subtitle = "Usa el giroscopio 100 Hz de las gafas para flotar y estabilizar la pantalla",
                    checked = config.cinema3Dof,
                    onCheckedChange = { onConfigChange(config.copy(cinema3Dof = it)) },
                )

                FeatureToggleRow(
                    title = "Brillo mínimo y bloqueo táctil al emitir",
                    subtitle = "Baja el brillo OLED al 1% sin tapar el vídeo de las gafas (doble toque = Pausa)",
                    checked = config.amoledCurtainOnStart,
                    onCheckedChange = { want ->
                        if (want && !perms.overlayGranted) {
                            onOpenOverlayPerm()
                        } else {
                            onConfigChange(config.copy(amoledCurtainOnStart = want))
                        }
                    },
                )

                FeatureToggleRow(
                    title = "Gestos de Cabeza (Pausa / Play)",
                    subtitle = "Doble asentimiento rápido con la cabeza para pausar YouTube sin tocar el móvil",
                    checked = config.headGesturesMedia,
                    onCheckedChange = { onConfigChange(config.copy(headGesturesMedia = it)) },
                )

                // Bluetooth Lip-Sync Slider + Interactive 5s Calibrator
                Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Icon(Icons.Rounded.Headphones, contentDescription = null, tint = G3Cyan, modifier = Modifier.size(18.dp))
                            Spacer(Modifier.width(6.dp))
                            Text("Sincronía cascos Bluetooth", color = G3Ink, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
                        }
                        Text("${config.lipSyncMs} ms", color = G3Cyan, fontWeight = FontWeight.Bold, fontSize = 14.sp)
                    }
                    Slider(
                        value = config.lipSyncMs.toFloat(),
                        onValueChange = { onConfigChange(config.copy(lipSyncMs = (it / 10f).roundToInt() * 10)) },
                        valueRange = 0f..280f,
                        steps = 27,
                    )
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text("0 ms cable · 120–160 ms cascos BT", color = G3Muted, fontSize = 11.sp)
                        TextButton(onClick = { showLipSyncTester = true }) {
                            Text("Test Bip-Flash (5 s)", color = G3Emerald, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                        }
                    }
                }
            }
        }

        // 6. Collapsible Advanced IP / Port (hidden by default to stay ultra-clean!)
        Card(
            colors = CardDefaults.cardColors(containerColor = G3Surface),
            border = BorderStroke(1.dp, G3Outline),
            shape = RoundedCornerShape(16.dp),
        ) {
            Column(modifier = Modifier.padding(12.dp)) {
                TextButton(
                    onClick = { showAdvanced = !showAdvanced },
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Icon(Icons.Rounded.Tune, contentDescription = null, tint = G3Muted, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(8.dp))
                    Text("Conexión manual (IP / Puerto)", color = G3Muted, modifier = Modifier.weight(1f))
                    Icon(
                        if (showAdvanced) Icons.Rounded.ExpandLess else Icons.Rounded.ExpandMore,
                        contentDescription = null,
                        tint = G3Muted,
                    )
                }
                if (showAdvanced) {
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedTextField(
                            value = config.host,
                            onValueChange = { onConfigChange(config.copy(host = it.trim())) },
                            label = { Text("IP Goggles 3") },
                            singleLine = true,
                            modifier = Modifier.weight(2f),
                        )
                        OutlinedTextField(
                            value = config.port.toString(),
                            onValueChange = { txt ->
                                txt.toIntOrNull()?.let { p -> onConfigChange(config.copy(port = p.coerceIn(1, 65535))) }
                            },
                            label = { Text("Puerto") },
                            singleLine = true,
                            modifier = Modifier.weight(1f),
                        )
                    }
                }
            }
        }

        Spacer(Modifier.height(12.dp))
    }

    if (showLipSyncTester) {
        LipSyncCalibrationDialog(
            lipSyncMs = config.lipSyncMs,
            onLipSyncChange = { onConfigChange(config.copy(lipSyncMs = it)) },
            onDismiss = { showLipSyncTester = false },
        )
    }
}

@Composable
private fun FeatureToggleRow(
    title: String,
    subtitle: String,
    checked: Boolean,
    onCheckedChange: (Boolean) -> Unit,
) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(modifier = Modifier.weight(1f).padding(end = 10.dp)) {
            Text(title, color = G3Ink, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
            Text(subtitle, color = G3Muted, fontSize = 12.sp, lineHeight = 16.sp)
        }
        Switch(checked = checked, onCheckedChange = onCheckedChange)
    }
}

@Composable
private fun StatBadge(label: String, value: String) {
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = Modifier
            .clip(RoundedCornerShape(10.dp))
            .background(G3SurfaceHigh)
            .padding(horizontal = 10.dp, vertical = 6.dp),
    ) {
        Text(label, color = G3Muted, fontSize = 10.sp)
        Text(value, color = G3Ink, fontWeight = FontWeight.Bold, fontSize = 13.sp)
    }
}

@Composable
private fun LipSyncCalibrationDialog(
    lipSyncMs: Int,
    onLipSyncChange: (Int) -> Unit,
    onDismiss: () -> Unit,
) {
    var flashOn by remember { mutableStateOf(false) }

    LaunchedEffect(Unit) {
        while (true) {
            LipSyncBeepTester.playClick()
            flashOn = true
            delay(85L)
            flashOn = false
            delay(915L)
        }
    }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = G3Surface,
        title = { Text("Calibrador Bip-Flash Bluetooth", color = G3Ink, fontWeight = FontWeight.Bold) },
        text = {
            Column(
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                Text(
                    "Ajusta el deslizador hasta que el destello blanco coincida exactamente con el «bip» en tus auriculares Bluetooth.",
                    color = G3Muted,
                    fontSize = 13.sp,
                )
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(74.dp)
                        .clip(RoundedCornerShape(14.dp))
                        .background(if (flashOn) Color.White else Color(0xFF0A1220)),
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        if (flashOn) "BIP!" else "Escucha el pulso...",
                        color = if (flashOn) Color.Black else G3Muted,
                        fontWeight = FontWeight.ExtraBold,
                        fontSize = 18.sp,
                    )
                }
                Text("Retardo actual: $lipSyncMs ms", color = G3Cyan, fontWeight = FontWeight.Bold)
                Slider(
                    value = lipSyncMs.toFloat(),
                    onValueChange = { onLipSyncChange((it / 10f).roundToInt() * 10) },
                    valueRange = 0f..280f,
                    steps = 27,
                )
            }
        },
        confirmButton = {
            Button(onClick = onDismiss) { Text("Listo") }
        },
    )
}
