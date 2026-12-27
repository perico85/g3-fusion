package com.g3fusion.pedritapps.ui.screens

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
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
import androidx.compose.material.icons.rounded.BatteryAlert
import androidx.compose.material.icons.rounded.BrightnessLow
import androidx.compose.material.icons.rounded.CheckCircle
import androidx.compose.material.icons.rounded.DarkMode
import androidx.compose.material.icons.rounded.Notifications
import androidx.compose.material.icons.automirrored.rounded.OpenInNew
import androidx.compose.material.icons.rounded.Wifi
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.g3fusion.pedritapps.model.PermissionChecklist
import com.g3fusion.pedritapps.ui.theme.G3Amber
import com.g3fusion.pedritapps.ui.theme.G3Cyan
import com.g3fusion.pedritapps.ui.theme.G3Emerald
import com.g3fusion.pedritapps.ui.theme.G3Ink
import com.g3fusion.pedritapps.ui.theme.G3Muted
import com.g3fusion.pedritapps.ui.theme.G3Outline
import com.g3fusion.pedritapps.ui.theme.G3Surface
import com.g3fusion.pedritapps.ui.theme.G3SurfaceHigh

@Composable
fun PermissionsGuideScreen(
    perms: PermissionChecklist,
    onRequestRuntimePerms: () -> Unit,
    onOpenNotifications: () -> Unit,
    onOpenOverlay: () -> Unit,
    onOpenBattery: () -> Unit,
    onOpenWriteSettings: () -> Unit,
    onOpenWifi: () -> Unit,
    onOpenBluetooth: () -> Unit,
) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 16.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text(
            "Permisos y Ajustes Especiales",
            color = G3Ink,
            fontWeight = FontWeight.ExtraBold,
            fontSize = 18.sp,
        )
        Text(
            "Cada botón te lleva directamente a la pantalla exacta de Android para activarlo en 1 toque.",
            color = G3Muted,
            fontSize = 13.sp,
        )

        PermissionItemCard(
            icon = Icons.Rounded.Notifications,
            title = "Notificaciones de transmisión",
            desc = "Obligatorio en Android 13+ para mantener activa la proyección mientras ves YouTube.",
            granted = perms.notificationsGranted,
            actionLabel = "Activar",
            onClick = { if (!perms.notificationsGranted) onRequestRuntimePerms() else onOpenNotifications() },
        )

        PermissionItemCard(
            icon = Icons.Rounded.Wifi,
            title = "Dispositivos Wi-Fi cercanos",
            desc = "Permite descubrir tus DJI Goggles 3 automáticamente en la red Wi-Fi 5 GHz.",
            granted = perms.nearbyWifiOrLocationGranted,
            actionLabel = "Permitir",
            onClick = onRequestRuntimePerms,
        )

        PermissionItemCard(
            icon = Icons.Rounded.DarkMode,
            title = "Mostrar sobre otras apps (Cortina AMOLED)",
            desc = "Ajuste especial para poner la pantalla del móvil en negro total y ahorrar batería.",
            granted = perms.overlayGranted,
            actionLabel = "Ir al ajuste",
            onClick = onOpenOverlay,
        )

        PermissionItemCard(
            icon = Icons.Rounded.BatteryAlert,
            title = "Batería sin restricciones",
            desc = "Evita que Android corte la emisión a las gafas tras unos minutos en segundo plano.",
            granted = perms.batteryUnrestricted,
            actionLabel = "Ir al ajuste",
            onClick = onOpenBattery,
        )

        PermissionItemCard(
            icon = Icons.Rounded.BrightnessLow,
            title = "Modificar brillo del sistema (opcional)",
            desc = "Permite bajar el brillo al mínimo automáticamente al activar la Cortina AMOLED.",
            granted = perms.writeSettingsGranted,
            actionLabel = "Ir al ajuste",
            onClick = onOpenWriteSettings,
        )

        Spacer(Modifier.height(4.dp))

        // Quick 3-step visual guide
        Card(
            colors = CardDefaults.cardColors(containerColor = G3Surface),
            border = BorderStroke(1.dp, G3Cyan.copy(alpha = 0.4f)),
            shape = RoundedCornerShape(18.dp),
        ) {
            Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text("Guía rápida en 3 pasos", color = G3Cyan, fontWeight = FontWeight.ExtraBold, fontSize = 16.sp)
                GuideStep("1", "En tus DJI Goggles 3", "Abre More → G3 Fusion Settings → Mods → activa Network (Wi-Fi 5 GHz, red G3Fusion) y abre Remote Display.")
                GuideStep("2", "En tu móvil Android", "Conéctate al Wi-Fi de las gafas y empareja tus auriculares Bluetooth al móvil (las G3 no tienen Bluetooth de audio).")
                GuideStep("3", "Pulsa Transmitir y abre YouTube", "Toca el botón azul «TRANSMITIR PANTALLA A GOGGLES 3», acepta la captura y abre YouTube, Chrome, VLC, Stremio o Plex.")

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedButton(onClick = onOpenWifi, modifier = Modifier.weight(1f)) {
                        Text("Abrir Wi-Fi")
                    }
                    OutlinedButton(onClick = onOpenBluetooth, modifier = Modifier.weight(1f)) {
                        Text("Abrir Bluetooth")
                    }
                }

                Text(
                    "Nota técnica honesta: YouTube, navegador Chrome/Brave, VLC, Plex, Stremio, Kodi y juegos se ven perfectos. Solo apps con DRM hardware Widevine L1 estricto (app oficial de Netflix o Prime Video) muestran pantalla negra por bloqueo de seguridad de Android.",
                    color = G3Muted,
                    fontSize = 11.sp,
                    lineHeight = 15.sp,
                )
            }
        }

        Spacer(Modifier.height(12.dp))
    }
}

@Composable
private fun PermissionItemCard(
    icon: ImageVector,
    title: String,
    desc: String,
    granted: Boolean,
    actionLabel: String,
    onClick: () -> Unit,
) {
    Card(
        colors = CardDefaults.cardColors(containerColor = G3Surface),
        border = BorderStroke(1.dp, if (granted) G3Emerald.copy(alpha = 0.5f) else G3Amber.copy(alpha = 0.5f)),
        shape = RoundedCornerShape(16.dp),
    ) {
        Row(
            modifier = Modifier.fillMaxWidth().padding(12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                modifier = Modifier
                    .size(40.dp)
                    .clip(RoundedCornerShape(12.dp))
                    .background(if (granted) Color(0xFF082E22) else Color(0xFF2B2009)),
                contentAlignment = Alignment.Center,
            ) {
                Icon(icon, contentDescription = null, tint = if (granted) G3Emerald else G3Amber)
            }
            Spacer(Modifier.width(12.dp))
            Column(modifier = Modifier.weight(1f)) {
                Text(title, color = G3Ink, fontWeight = FontWeight.Bold, fontSize = 14.sp)
                Text(desc, color = G3Muted, fontSize = 12.sp, lineHeight = 16.sp)
            }
            Spacer(Modifier.width(8.dp))
            if (granted) {
                Icon(Icons.Rounded.CheckCircle, contentDescription = "Activado", tint = G3Emerald, modifier = Modifier.size(26.dp))
            } else {
                Button(
                    onClick = onClick,
                    colors = ButtonDefaults.buttonColors(containerColor = G3Cyan, contentColor = Color(0xFF04131E)),
                    modifier = Modifier.height(40.dp),
                ) {
                    Text(actionLabel, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                    Spacer(Modifier.width(4.dp))
                    Icon(Icons.AutoMirrored.Rounded.OpenInNew, contentDescription = null, modifier = Modifier.size(14.dp))
                }
            }
        }
    }
}

@Composable
private fun GuideStep(number: String, title: String, body: String) {
    Row(verticalAlignment = Alignment.Top) {
        Box(
            modifier = Modifier
                .size(26.dp)
                .clip(CircleShape)
                .background(G3SurfaceHigh),
            contentAlignment = Alignment.Center,
        ) {
            Text(number, color = G3Cyan, fontWeight = FontWeight.ExtraBold, fontSize = 13.sp)
        }
        Spacer(Modifier.width(10.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(title, color = G3Ink, fontWeight = FontWeight.Bold, fontSize = 14.sp)
            Text(body, color = G3Muted, fontSize = 12.sp, lineHeight = 17.sp)
        }
    }
}
