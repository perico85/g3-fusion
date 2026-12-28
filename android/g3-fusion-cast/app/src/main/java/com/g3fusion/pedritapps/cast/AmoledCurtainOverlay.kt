package com.g3fusion.pedritapps.cast

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.graphics.PixelFormat
import android.media.AudioManager
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.view.GestureDetector
import android.view.Gravity
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.TextView
import kotlin.math.abs

/**
 * Low-brightness Transparent Touch-Lock & Blind Gesture Dimmer (SYSTEM_ALERT_WINDOW):
 * Drops the phone's physical screen backlight to hardware minimum (screenBrightness = 0.01f)
 * using a fully transparent window (alpha 0x01) so Android's MediaProjection captures the
 * clean video stream underneath instead of black pixels.
 * Blind-friendly gestures:
 *   - Double-tap: Play / Pause
 *   - Swipe Left / Right: Rewind / Fast-Forward
 *   - Swipe Up / Down: Volume Up / Down
 *   - Long-press: Dismiss dimmer / touch lock
 */
class AmoledCurtainOverlay(
    private val context: Context,
    private val onDismissed: () -> Unit,
) {
    private val mainHandler = Handler(Looper.getMainLooper())
    private var wm: WindowManager? = null
    private var rootView: FrameLayout? = null
    private var hintView: TextView? = null
    @Volatile var isShowing: Boolean = false
        private set

    fun show(): Boolean {
        if (!Settings.canDrawOverlays(context)) return false
        if (isShowing) return true
        mainHandler.post { attachOverlay() }
        return true
    }

    fun hide() {
        mainHandler.post { detachOverlay() }
    }

    @SuppressLint("ClickableViewAccessibility")
    private fun attachOverlay() {
        if (rootView != null || !Settings.canDrawOverlays(context)) return
        val windowManager = context.getSystemService(Context.WINDOW_SERVICE) as? WindowManager ?: return
        wm = windowManager

        // Transparent touch-catcher: keeps MediaProjection capture 100% clean while
        // params.screenBrightness = 0.01f dims the phone's hardware OLED backlight.
        val root = FrameLayout(context).apply {
            setBackgroundColor(Color.TRANSPARENT)
            keepScreenOn = true
        }
        val hint = TextView(context).apply {
            text = "Brillo mínimo + Bloqueo táctil · Mantén pulsado para salir"
            setTextColor(0xE6E2E8F0.toInt())
            setBackgroundColor(0xB809121A.toInt())
            textSize = 12f
            gravity = Gravity.CENTER
            setPadding(28, 14, 28, 14)
        }
        root.addView(
            hint,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.WRAP_CONTENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL,
            ).apply {
                bottomMargin = 56
            },
        )
        hintView = hint

        // Hide the hint pill after 2.2s so zero overlay text appears in the goggles stream
        mainHandler.postDelayed({ hintView?.visibility = View.INVISIBLE }, 2200L)

        val detector = GestureDetector(
            context,
            object : GestureDetector.SimpleOnGestureListener() {
                override fun onDown(e: MotionEvent): Boolean = true

                override fun onDoubleTap(e: MotionEvent): Boolean {
                    HeadGestureController.dispatchMediaKey(context, KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE)
                    flashFeedback("⏯ Pausa / Reanudar")
                    return true
                }

                override fun onLongPress(e: MotionEvent) {
                    detachOverlay()
                }

                override fun onFling(
                    e1: MotionEvent?,
                    e2: MotionEvent,
                    velocityX: Float,
                    velocityY: Float,
                ): Boolean {
                    val start = e1 ?: return false
                    val dx = e2.x - start.x
                    val dy = e2.y - start.y
                    if (abs(dx) > abs(dy) && abs(dx) > 90f) {
                        if (dx > 0) {
                            HeadGestureController.dispatchMediaKey(context, KeyEvent.KEYCODE_MEDIA_FAST_FORWARD)
                            flashFeedback("⏩ Adelantar")
                        } else {
                            HeadGestureController.dispatchMediaKey(context, KeyEvent.KEYCODE_MEDIA_REWIND)
                            flashFeedback("⏪ Retroceder")
                        }
                        return true
                    } else if (abs(dy) > 90f) {
                        val am = context.getSystemService(Context.AUDIO_SERVICE) as? AudioManager
                        if (dy < 0) {
                            am?.adjustStreamVolume(AudioManager.STREAM_MUSIC, AudioManager.ADJUST_RAISE, 0)
                            flashFeedback("🔊 Volumen +")
                        } else {
                            am?.adjustStreamVolume(AudioManager.STREAM_MUSIC, AudioManager.ADJUST_LOWER, 0)
                            flashFeedback("🔉 Volumen -")
                        }
                        return true
                    }
                    return false
                }
            },
        )
        root.setOnTouchListener { _: View, ev: MotionEvent -> detector.onTouchEvent(ev) }

        val params = WindowManager.LayoutParams(
            WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.MATCH_PARENT,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN or
                WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON or
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE,
            PixelFormat.TRANSLUCENT,
        ).apply {
            screenBrightness = 0.01f
        }

        runCatching {
            windowManager.addView(root, params)
            rootView = root
            isShowing = true
        }.onFailure {
            rootView = null
            isShowing = false
        }
    }

    private fun flashFeedback(msg: String) {
        val tv = hintView ?: return
        tv.text = msg
        tv.visibility = View.VISIBLE
        mainHandler.removeCallbacksAndMessages(null)
        mainHandler.postDelayed({
            tv.visibility = View.INVISIBLE
        }, 1200L)
    }

    private fun detachOverlay() {
        mainHandler.removeCallbacksAndMessages(null)
        val v = rootView
        if (v != null) {
            runCatching { wm?.removeViewImmediate(v) }
            rootView = null
            hintView = null
        }
        val wasShowing = isShowing
        isShowing = false
        if (wasShowing) onDismissed()
    }
}
