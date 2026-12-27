package com.g3fusion.pedritapps

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.content.pm.ActivityInfo
import android.media.projection.MediaProjectionManager
import android.os.Bundle
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Cast
import androidx.compose.material.icons.rounded.LiveTv
import androidx.compose.material.icons.rounded.Security
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import androidx.core.content.ContextCompat
import com.g3fusion.pedritapps.cast.ScreenCastService
import com.g3fusion.pedritapps.model.CastConfig
import com.g3fusion.pedritapps.model.GogglesDevice
import com.g3fusion.pedritapps.model.PermissionChecklist
import com.g3fusion.pedritapps.protocol.G3Discovery
import com.g3fusion.pedritapps.protocol.WifiNetworkBinder
import com.g3fusion.pedritapps.ui.components.SplashOverlay
import com.g3fusion.pedritapps.ui.screens.CastScreen
import com.g3fusion.pedritapps.ui.screens.FpvFieldScreen
import com.g3fusion.pedritapps.ui.screens.PermissionsGuideScreen
import com.g3fusion.pedritapps.ui.theme.G3Cyan
import com.g3fusion.pedritapps.ui.theme.G3FusionTheme
import com.g3fusion.pedritapps.ui.theme.G3Ink
import com.g3fusion.pedritapps.ui.theme.G3Muted
import com.g3fusion.pedritapps.ui.theme.G3Obsidian
import com.g3fusion.pedritapps.ui.theme.G3Surface
import com.g3fusion.pedritapps.util.PermissionHelper
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {

    private var currentConfig by mutableStateOf(CastConfig())
    private var permsState by mutableStateOf(PermissionChecklist())
    private var autoPromptedRuntime = false

    private val runtimePermsLauncher = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions()
    ) {
        permsState = PermissionHelper.checkAll(this)
    }

    private val projectionLauncher = registerForActivityResult(
        ActivityResultContracts.StartActivityForResult()
    ) { result ->
        if (result.resultCode == Activity.RESULT_OK && result.data != null) {
            val svcIntent = ScreenCastService.startIntent(
                context = this,
                resultCode = result.resultCode,
                data = result.data!!,
                cfg = currentConfig,
            )
            ContextCompat.startForegroundService(this, svcIntent)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        permsState = PermissionHelper.checkAll(this)

        setContent {
            G3FusionTheme {
                G3FusionCastRoot(
                    config = currentConfig,
                    perms = permsState,
                    onConfigChange = { next ->
                        currentConfig = next
                        pushLiveConfigUpdate(next)
                    },
                    onStartCast = { requestScreenCapture() },
                    onStopCast = {
                        startService(
                            Intent(this, ScreenCastService::class.java).apply {
                                action = ScreenCastService.ACTION_STOP
                            }
                        )
                    },
                    onRecenter3Dof = {
                        startService(
                            Intent(this, ScreenCastService::class.java).apply {
                                action = ScreenCastService.ACTION_RECENTER
                            }
                        )
                    },
                    onToggleCurtain = {
                        startService(
                            Intent(this, ScreenCastService::class.java).apply {
                                action = ScreenCastService.ACTION_TOGGLE_CURTAIN
                            }
                        )
                    },
                    onSplashFinished = {
                        if (!autoPromptedRuntime) {
                            autoPromptedRuntime = true
                            val needed = PermissionHelper.requiredRuntimePermissions()
                            if (!permsState.essentialReady && needed.isNotEmpty()) {
                                runtimePermsLauncher.launch(needed)
                            }
                        }
                    },
                    onRequestRuntimePerms = {
                        val needed = PermissionHelper.requiredRuntimePermissions()
                        if (needed.isNotEmpty()) {
                            runtimePermsLauncher.launch(needed)
                        } else {
                            PermissionHelper.openAppDetails(this)
                        }
                    },
                    onOpenNotifications = { PermissionHelper.openNotificationSettings(this) },
                    onOpenOverlay = { PermissionHelper.openOverlaySettings(this) },
                    onOpenBattery = { PermissionHelper.openBatteryOptimizationSettings(this) },
                    onOpenWriteSettings = { PermissionHelper.openWriteSettings(this) },
                    onOpenWifi = { PermissionHelper.openWifiPanel(this) },
                    onOpenBluetooth = { PermissionHelper.openBluetoothSettings(this) },
                    onSetLandscapeFullscreen = { enabled -> applyLandscapeFullscreen(enabled) },
                )
            }
        }
    }

    private fun applyLandscapeFullscreen(enabled: Boolean) {
        requestedOrientation = if (enabled) {
            ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
        } else {
            ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED
        }
        val controller = WindowCompat.getInsetsController(window, window.decorView)
        controller.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        if (enabled) {
            controller.hide(WindowInsetsCompat.Type.systemBars())
        } else {
            controller.show(WindowInsetsCompat.Type.systemBars())
        }
    }

    override fun onResume() {
        super.onResume()
        permsState = PermissionHelper.checkAll(this)
    }

    private fun requestScreenCapture() {
        val mpm = getSystemService(Context.MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        projectionLauncher.launch(mpm.createScreenCaptureIntent())
    }

    private fun pushLiveConfigUpdate(cfg: CastConfig) {
        if (!ScreenCastService.telemetry.value.isCasting) return
        startService(
            Intent(this, ScreenCastService::class.java).apply {
                action = ScreenCastService.ACTION_UPDATE_LIVE
                putExtra(ScreenCastService.EXTRA_ZOOM, cfg.theaterZoom)
                putExtra(ScreenCastService.EXTRA_3DOF, cfg.cinema3Dof)
                putExtra(ScreenCastService.EXTRA_HEAD_GESTURES, cfg.headGesturesMedia)
                putExtra(ScreenCastService.EXTRA_LIPSYNC_MS, cfg.lipSyncMs)
            }
        )
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun G3FusionCastRoot(
    config: CastConfig,
    perms: PermissionChecklist,
    onConfigChange: (CastConfig) -> Unit,
    onStartCast: () -> Unit,
    onStopCast: () -> Unit,
    onRecenter3Dof: () -> Unit,
    onToggleCurtain: () -> Unit,
    onSplashFinished: () -> Unit,
    onRequestRuntimePerms: () -> Unit,
    onOpenNotifications: () -> Unit,
    onOpenOverlay: () -> Unit,
    onOpenBattery: () -> Unit,
    onOpenWriteSettings: () -> Unit,
    onOpenWifi: () -> Unit,
    onOpenBluetooth: () -> Unit,
    onSetLandscapeFullscreen: (Boolean) -> Unit,
) {
    val context = androidx.compose.ui.platform.LocalContext.current
    val scope = rememberCoroutineScope()
    val telemetry by ScreenCastService.telemetry.collectAsState()

    var showSplash by remember { mutableStateOf(true) }
    var selectedTab by remember { mutableIntStateOf(0) }
    var fpvFullscreen by remember { mutableStateOf(false) }
    var device by remember { mutableStateOf(GogglesDevice(host = config.host, streamPort = config.port)) }
    var searching by remember { mutableStateOf(false) }

    fun scanNow() {
        if (searching) return
        scope.launch {
            searching = true
            val found = G3Discovery.discoverGoggles(context, config.host, config.port)
            device = found
            if (found.reachable) {
                onConfigChange(config.copy(host = found.host, port = found.streamPort))
            }
            searching = false
        }
    }

    LaunchedEffect(Unit) {
        scanNow()
    }

    DisposableEffect(Unit) {
        val mainHandler = android.os.Handler(android.os.Looper.getMainLooper())
        WifiNetworkBinder.startWatching(context) {
            mainHandler.post { scanNow() }
        }
        onDispose {
            WifiNetworkBinder.stopWatching(context)
        }
    }

    Box(modifier = Modifier.fillMaxSize().background(G3Obsidian)) {
        Scaffold(
            containerColor = G3Obsidian,
            topBar = {
                if (!fpvFullscreen) {
                    TopAppBar(
                        colors = TopAppBarDefaults.topAppBarColors(
                            containerColor = G3Obsidian,
                            titleContentColor = G3Ink,
                        ),
                        title = {
                            Column {
                                Text("G3 Fusion Cast", fontWeight = FontWeight.ExtraBold, fontSize = 19.sp)
                                Text("DJI Goggles 3 · Remote Display & FPV", color = G3Muted, fontSize = 11.sp)
                            }
                        },
                    )
                }
            },
            bottomBar = {
                if (!fpvFullscreen) {
                    NavigationBar(containerColor = G3Surface) {
                        NavigationBarItem(
                            selected = selectedTab == 0,
                            onClick = { selectedTab = 0 },
                            icon = { Icon(Icons.Rounded.Cast, contentDescription = "Emitir") },
                            label = { Text("Emitir") },
                        )
                        NavigationBarItem(
                            selected = selectedTab == 1,
                            onClick = { selectedTab = 1 },
                            icon = { Icon(Icons.Rounded.LiveTv, contentDescription = "FPV Campo") },
                            label = { Text("FPV Campo") },
                        )
                        NavigationBarItem(
                            selected = selectedTab == 2,
                            onClick = { selectedTab = 2 },
                            icon = {
                                Icon(
                                    Icons.Rounded.Security,
                                    contentDescription = "Permisos",
                                    tint = if (perms.allReady) G3Cyan else com.g3fusion.pedritapps.ui.theme.G3Amber,
                                )
                            },
                            label = { Text("Permisos") },
                        )
                    }
                }
            },
        ) { padding ->
            Box(modifier = Modifier.fillMaxSize().padding(if (fpvFullscreen) androidx.compose.foundation.layout.PaddingValues() else padding)) {
                when (selectedTab) {
                    0 -> CastScreen(
                        device = device,
                        searching = searching,
                        config = config,
                        telemetry = telemetry,
                        perms = perms,
                        onConfigChange = onConfigChange,
                        onScanGoggles = { scanNow() },
                        onStartCast = onStartCast,
                        onStopCast = onStopCast,
                        onRecenter3Dof = onRecenter3Dof,
                        onToggleCurtain = onToggleCurtain,
                        onOpenWifi = onOpenWifi,
                        onOpenBluetooth = onOpenBluetooth,
                        onOpenOverlayPerm = onOpenOverlay,
                        onOpenPermissionsTab = { selectedTab = 2 },
                    )
                    1 -> FpvFieldScreen(
                        device = device,
                        isFullscreen = fpvFullscreen,
                        onFullscreenChange = { next ->
                            fpvFullscreen = next
                            onSetLandscapeFullscreen(next)
                        },
                    )
                    else -> PermissionsGuideScreen(
                        perms = perms,
                        onRequestRuntimePerms = onRequestRuntimePerms,
                        onOpenNotifications = onOpenNotifications,
                        onOpenOverlay = onOpenOverlay,
                        onOpenBattery = onOpenBattery,
                        onOpenWriteSettings = onOpenWriteSettings,
                        onOpenWifi = onOpenWifi,
                        onOpenBluetooth = onOpenBluetooth,
                    )
                }
            }
        }

        if (showSplash) {
            SplashOverlay(
                onFinished = {
                    showSplash = false
                    onSplashFinished()
                }
            )
        }
    }
}
