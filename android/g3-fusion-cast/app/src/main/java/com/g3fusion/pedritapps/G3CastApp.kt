package com.g3fusion.pedritapps

import android.app.Application
import android.app.NotificationChannel
import android.app.NotificationManager

class G3CastApp : Application() {
    companion object {
        const val CHANNEL_CAST = "g3_fusion_cast_channel"
    }

    override fun onCreate() {
        super.onCreate()
        val nm = getSystemService(NotificationManager::class.java)
        val ch = NotificationChannel(
            CHANNEL_CAST,
            getString(R.string.notif_channel_cast),
            NotificationManager.IMPORTANCE_LOW,
        ).apply {
            description = getString(R.string.notif_channel_cast_desc)
            setShowBadge(false)
        }
        nm.createNotificationChannel(ch)
    }
}
