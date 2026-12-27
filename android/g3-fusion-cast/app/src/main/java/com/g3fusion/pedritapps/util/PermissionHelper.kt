package com.g3fusion.pedritapps.util

import android.Manifest
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.PowerManager
import android.provider.Settings
import androidx.core.content.ContextCompat
import com.g3fusion.pedritapps.model.PermissionChecklist
import com.g3fusion.pedritapps.protocol.G3Discovery

/**
 * Checks every runtime permission & special Android system setting and creates exact direct Intents
 * taking the user straight to the right system toggle with zero hunting through Android menus.
 */
object PermissionHelper {

    fun requiredRuntimePermissions(): Array<String> = buildList {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            add(Manifest.permission.POST_NOTIFICATIONS)
            add(Manifest.permission.NEARBY_WIFI_DEVICES)
        } else {
            add(Manifest.permission.ACCESS_FINE_LOCATION)
        }
    }.toTypedArray()

    fun checkAll(context: Context): PermissionChecklist {
        val notifOk = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            ContextCompat.checkSelfPermission(context, Manifest.permission.POST_NOTIFICATIONS) ==
                PackageManager.PERMISSION_GRANTED
        } else {
            true
        }

        val wifiPerm = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            Manifest.permission.NEARBY_WIFI_DEVICES
        } else {
            Manifest.permission.ACCESS_FINE_LOCATION
        }
        val wifiOk = ContextCompat.checkSelfPermission(context, wifiPerm) ==
            PackageManager.PERMISSION_GRANTED

        val overlayOk = Settings.canDrawOverlays(context)
        val pm = context.getSystemService(Context.POWER_SERVICE) as? PowerManager
        val batteryOk = pm?.isIgnoringBatteryOptimizations(context.packageName) == true
        val writeSettingsOk = Settings.System.canWrite(context)
        val usbAttached = G3Discovery.isDjiUsbAttached(context)

        return PermissionChecklist(
            notificationsGranted = notifOk,
            nearbyWifiOrLocationGranted = wifiOk,
            overlayGranted = overlayOk,
            batteryUnrestricted = batteryOk,
            writeSettingsGranted = writeSettingsOk,
            usbGogglesAttached = usbAttached,
        )
    }

    /** Direct jump to "Display over other apps" → G3 Fusion Cast (for AMOLED Black Curtain). */
    fun openOverlaySettings(context: Context) {
        val intent = Intent(
            Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
            Uri.parse("package:${context.packageName}"),
        ).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        startSafely(context, intent, Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION))
    }

    /** Direct jump to ignore battery optimizations for G3 Fusion Cast so casting never dies. */
    fun openBatteryOptimizationSettings(context: Context) {
        val direct = Intent(
            Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
            Uri.parse("package:${context.packageName}"),
        ).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val fallback = Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        startSafely(context, direct, fallback)
    }

    /** Direct jump to "Modify system settings" → G3 Fusion Cast (AMOLED brightness saver). */
    fun openWriteSettings(context: Context) {
        val intent = Intent(
            Settings.ACTION_MANAGE_WRITE_SETTINGS,
            Uri.parse("package:${context.packageName}"),
        ).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        startSafely(context, intent, Intent(Settings.ACTION_MANAGE_WRITE_SETTINGS))
    }

    /** Direct jump to Notification settings for G3 Fusion Cast. */
    fun openNotificationSettings(context: Context) {
        val intent = Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).apply {
            putExtra(Settings.EXTRA_APP_PACKAGE, context.packageName)
            addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        startSafely(context, intent, appDetailsIntent(context))
    }

    /** Quick floating Wi-Fi Panel (Android 10+) or Wi-Fi Settings to join Goggles 3 5 GHz hotspot. */
    fun openWifiPanel(context: Context) {
        val panel = Intent(Settings.Panel.ACTION_WIFI).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        val fallback = Intent(Settings.ACTION_WIFI_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        startSafely(context, panel, fallback)
    }

    /** Direct jump to Bluetooth settings to pair earbuds to the phone. */
    fun openBluetoothSettings(context: Context) {
        val intent = Intent(Settings.ACTION_BLUETOOTH_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        startSafely(context, intent, Intent(Settings.ACTION_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
    }

    fun openAppDetails(context: Context) {
        startSafely(context, appDetailsIntent(context), Intent(Settings.ACTION_SETTINGS))
    }

    private fun appDetailsIntent(context: Context): Intent =
        Intent(
            Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
            Uri.parse("package:${context.packageName}"),
        ).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

    private fun startSafely(context: Context, primary: Intent, fallback: Intent) {
        runCatching { context.startActivity(primary) }.onFailure {
            runCatching { context.startActivity(fallback.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
        }
    }
}
