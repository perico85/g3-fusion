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
 * AMOLED Black Curtain overlay (SYSTEM_ALERT_WINDOW):
 * Turns the phone's OLED screen pitch-black at minimal brightness while YouTube / video keeps
 * casting to the DJI Goggles 3. Blind-friendly gestures:
 *   - Double-tap: Play / Pause
 *   - Swipe Left / Right: Rewind / Fast-Forward
 *   - Swipe Up / Down: Volume Up / Down
 *   - Long-press: Dismiss curtain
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

        val root = FrameLayout(context).apply {
            setBackgroundColor(Color.BLACK)
            keepScreenOn = true
        }
        val hint = TextView(context).apply {
            text = "Cortina AMOLED · Doble toque: Pausa · Desliza: Vol/±10s · Mantén: Salir"
            setTextColor(0x5594A3B8)
            textSize = 12f
            gravity = Gravity.CENTER
            setPadding(32, 24, 32, 48)
        }
        root.addView(
            hint,
            FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT,
                FrameLayout.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM,
            ),
        )
        hintView = hint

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
                WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON,
            PixelFormat.OPAQUE,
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
        tv.setTextColor(0xAA38BDF8.toInt())
        mainHandler.removeCallbacksAndMessages(null)
        mainHandler.postDelayed({
            tv.text = "Cortina AMOLED · Doble toque: Pausa · Desliza: Vol/±10s · Mantén: Salir"
            tv.setTextColor(0x5594A3B8)
        }, 1400L)
    }

    private fun detachOverlay() {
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
