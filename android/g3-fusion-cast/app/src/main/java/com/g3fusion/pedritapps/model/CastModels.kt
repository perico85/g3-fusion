package com.g3fusion.pedritapps.model

enum class CastLayout(val wireValue: Int, val width: Int, val height: Int) {
    MONO_2D(0, 1920, 1080),
    SBS_3D(1, 2560, 720),
}

data class CastConfig(
    val host: String = "192.168.4.1",
    val port: Int = 4175,
    val layout: CastLayout = CastLayout.MONO_2D,
    val fps: Int = 60,
    val bitrateMbps: Int = 12,
    val theaterZoom: Float = 0.92f,
    val cinema3Dof: Boolean = false,
    val headGesturesMedia: Boolean = false,
    val lipSyncMs: Int = 0,
    val amoledCurtainOnStart: Boolean = false,
)

data class GogglesDevice(
    val host: String,
    val streamPort: Int = 4175,
    val httpPort: Int = 4178,
    val label: String = "DJI Goggles 3",
    val viaUsb: Boolean = false,
    val reachable: Boolean = false,
    val wifiIp: String? = null,
    val diagnosticHint: String = "En Goggles 3: activa Network (5G) y abre Remote Display",
    val pcDisplayMissing: Boolean = false,
)

data class CastTelemetry(
    val isCasting: Boolean = false,
    val connected: Boolean = false,
    val statusMessage: String = "Listo para transmitir",
    val errorMessage: String? = null,
    val fpsActual: Float = 0f,
    val mbpsActual: Float = 0f,
    val rttMs: Int = 0,
    val decodeMs: Float = 0f,
    val droppedFrames: Long = 0L,
    val poseYawDeg: Float = 0f,
    val posePitchDeg: Float = 0f,
    val poseActive: Boolean = false,
    val curtainActive: Boolean = false,
)

data class GogglesInfo(
    val model: String = "DJI Goggles 3",
    val battery: Int = -1,
    val cpuC: Int = -1,
    val sdFreeMb: Long = 0,
    val sdTotalMb: Long = 0,
)

data class DvrClip(
    val id: Int,
    val name: String,
    val sizeBytes: Long,
    val mtimeSec: Long,
)

data class PermissionChecklist(
    val notificationsGranted: Boolean = true,
    val nearbyWifiOrLocationGranted: Boolean = false,
    val overlayGranted: Boolean = false,
    val batteryUnrestricted: Boolean = false,
    val writeSettingsGranted: Boolean = false,
    val usbGogglesAttached: Boolean = false,
) {
    val essentialReady: Boolean get() = notificationsGranted && nearbyWifiOrLocationGranted
    val allReady: Boolean get() = essentialReady && overlayGranted && batteryUnrestricted
}
