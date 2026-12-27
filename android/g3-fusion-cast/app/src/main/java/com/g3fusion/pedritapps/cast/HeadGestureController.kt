package com.g3fusion.pedritapps.cast

import android.content.Context
import android.media.AudioManager
import android.os.SystemClock
import android.view.KeyEvent
import kotlin.math.abs

/**
 * Watches Goggles 3 100 Hz IMU Pose pitch angles and triggers Play/Pause on an intentional
 * quick double-nod down (>16 deg) within 950 ms, with a 2.5 s cooldown so normal watching
 * never triggers accidental pauses.
 */
class HeadGestureController(private val onMediaToggle: () -> Unit) {
    @Volatile var enabled: Boolean = false

    private var baselinePitch = 0f
    private var initialized = false
    private var inDip = false
    private var firstDipMs = 0L
    private var lastTriggerMs = -10_000L

    fun reset() {
        initialized = false
        inDip = false
        firstDipMs = 0L
    }

    fun onPose(pitchDeg: Float, nowMs: Long = SystemClock.elapsedRealtime()) {
        if (!enabled) {
            initialized = false
            return
        }
        if (!initialized) {
            baselinePitch = pitchDeg
            initialized = true
            return
        }
        // Slowly track natural seated head posture when not dipping
        val delta = pitchDeg - baselinePitch
        if (!inDip && abs(delta) < 10f) {
            baselinePitch += delta * 0.02f
        }
        if (nowMs - lastTriggerMs < 2500L) return

        // Detect pitch dip > 16 degrees and return within 950 ms
        if (!inDip && abs(delta) >= 16f) {
            inDip = true
        } else if (inDip && abs(delta) <= 7f) {
            inDip = false
            if (firstDipMs > 0L && (nowMs - firstDipMs) in 140L..950L) {
                firstDipMs = 0L
                lastTriggerMs = nowMs
                onMediaToggle()
            } else {
                firstDipMs = nowMs
            }
        }
        if (firstDipMs > 0L && nowMs - firstDipMs > 1000L) {
            firstDipMs = 0L
        }
    }

    companion object {
        fun dispatchMediaKey(context: Context, keyCode: Int) {
            val am = context.getSystemService(Context.AUDIO_SERVICE) as? AudioManager ?: return
            val now = SystemClock.uptimeMillis()
            am.dispatchMediaKeyEvent(KeyEvent(now, now, KeyEvent.ACTION_DOWN, keyCode, 0))
            am.dispatchMediaKeyEvent(KeyEvent(now, now, KeyEvent.ACTION_UP, keyCode, 0))
        }
    }
}
