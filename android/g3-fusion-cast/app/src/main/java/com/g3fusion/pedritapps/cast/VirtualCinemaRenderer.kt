package com.g3fusion.pedritapps.cast

import android.graphics.SurfaceTexture
import android.opengl.EGL14
import android.opengl.EGLConfig
import android.opengl.EGLContext
import android.opengl.EGLDisplay
import android.opengl.EGLExt
import android.opengl.EGLSurface
import android.opengl.GLES11Ext
import android.opengl.GLES20
import android.util.Log
import android.view.Surface
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.FloatBuffer
import kotlin.math.PI

/**
 * OpenGL ES 2.0 Virtual Cinema renderer bridging VirtualDisplay -> SurfaceTexture -> MediaCodec Surface.
 * Supports:
 *  - Theater Zoom (0.65 .. 1.00) with pure #000000 OLED black borders
 *  - 3DoF "Vision Pro" floating virtual screen anchored via Goggles 3 100 Hz IMU Pose (yaw/pitch)
 *  - 1-tap Recenter
 */
class VirtualCinemaRenderer(
    private val encoderSurface: Surface,
    private val outWidth: Int,
    private val outHeight: Int,
) {
    companion object {
        private const val TAG = "VirtualCinemaGL"

        private const val VERTEX_SHADER = """
            attribute vec4 aPos;
            attribute vec2 aTex;
            uniform mat4 uTexMatrix;
            uniform vec2 uScale;
            uniform vec2 uOffset;
            varying vec2 vTex;
            void main() {
                vec2 p = aPos.xy * uScale + uOffset;
                gl_Position = vec4(p, 0.0, 1.0);
                vTex = (uTexMatrix * vec4(aTex, 0.0, 1.0)).xy;
            }
        """

        private const val FRAGMENT_SHADER = """
            #extension GL_OES_EGL_image_external : require
            precision mediump float;
            varying vec2 vTex;
            uniform samplerExternalOES uTex;
            void main() {
                gl_FragColor = texture2D(uTex, vTex);
            }
        """
    }

    private var eglDisplay: EGLDisplay = EGL14.EGL_NO_DISPLAY
    private var eglContext: EGLContext = EGL14.EGL_NO_CONTEXT
    private var eglSurface: EGLSurface = EGL14.EGL_NO_SURFACE

    private var program = 0
    private var textureId = 0
    private var aPosLoc = 0
    private var aTexLoc = 0
    private var uTexMatrixLoc = 0
    private var uScaleLoc = 0
    private var uOffsetLoc = 0

    private var surfaceTexture: SurfaceTexture? = null
    var inputSurface: Surface? = null
        private set

    private val texMatrix = FloatArray(16)
    private val quadBuffer: FloatBuffer = ByteBuffer.allocateDirect(16 * 4)
        .order(ByteOrder.nativeOrder())
        .asFloatBuffer()
        .apply {
            // x, y, u, v (triangle strip)
            put(
                floatArrayOf(
                    -1f, -1f, 0f, 0f,
                     1f, -1f, 1f, 0f,
                    -1f,  1f, 0f, 1f,
                     1f,  1f, 1f, 1f,
                )
            )
            position(0)
        }

    @Volatile var theaterZoom: Float = 0.92f
    @Volatile var cinema3Dof: Boolean = false
    @Volatile private var centerYaw = 0f
    @Volatile private var centerPitch = 0f
    @Volatile private var needCenter = true
    @Volatile private var latestYaw = 0f
    @Volatile private var latestPitch = 0f
    private var smoothOffX = 0f
    private var smoothOffY = 0f

    fun updatePose(yawRadOrDeg: Float, pitchRadOrDeg: Float) {
        // eyepiece-rpc Pose sends radians; convert cleanly if magnitude looks like radians
        val yawDeg = if (kotlin.math.abs(yawRadOrDeg) <= 6.5f) (yawRadOrDeg * 180f / PI.toFloat()) else yawRadOrDeg
        val pitchDeg = if (kotlin.math.abs(pitchRadOrDeg) <= 6.5f) (pitchRadOrDeg * 180f / PI.toFloat()) else pitchRadOrDeg
        latestYaw = yawDeg
        latestPitch = pitchDeg
        if (needCenter) {
            centerYaw = yawDeg
            centerPitch = pitchDeg
            needCenter = false
        }
    }

    fun recenter() {
        centerYaw = latestYaw
        centerPitch = latestPitch
        needCenter = false
    }

    fun init(): Boolean {
        return try {
            eglDisplay = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY)
            val version = IntArray(2)
            if (!EGL14.eglInitialize(eglDisplay, version, 0, version, 1)) return false

            val attribs = intArrayOf(
                EGL14.EGL_RED_SIZE, 8,
                EGL14.EGL_GREEN_SIZE, 8,
                EGL14.EGL_BLUE_SIZE, 8,
                EGL14.EGL_ALPHA_SIZE, 8,
                EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT,
                0x3142, 1, // EGL_RECORDABLE_ANDROID
                EGL14.EGL_NONE,
            )
            val configs = arrayOfNulls<EGLConfig>(1)
            val numConfigs = IntArray(1)
            if (!EGL14.eglChooseConfig(eglDisplay, attribs, 0, configs, 0, 1, numConfigs, 0) || numConfigs[0] <= 0) {
                return false
            }

            val ctxAttribs = intArrayOf(EGL14.EGL_CONTEXT_CLIENT_VERSION, 2, EGL14.EGL_NONE)
            eglContext = EGL14.eglCreateContext(eglDisplay, configs[0], EGL14.EGL_NO_CONTEXT, ctxAttribs, 0)
            if (eglContext == EGL14.EGL_NO_CONTEXT) return false

            val surfAttribs = intArrayOf(EGL14.EGL_NONE)
            eglSurface = EGL14.eglCreateWindowSurface(eglDisplay, configs[0], encoderSurface, surfAttribs, 0)
            if (eglSurface == EGL14.EGL_NO_SURFACE) return false

            if (!EGL14.eglMakeCurrent(eglDisplay, eglSurface, eglSurface, eglContext)) return false

            program = buildProgram(VERTEX_SHADER, FRAGMENT_SHADER)
            if (program == 0) return false
            aPosLoc = GLES20.glGetAttribLocation(program, "aPos")
            aTexLoc = GLES20.glGetAttribLocation(program, "aTex")
            uTexMatrixLoc = GLES20.glGetUniformLocation(program, "uTexMatrix")
            uScaleLoc = GLES20.glGetUniformLocation(program, "uScale")
            uOffsetLoc = GLES20.glGetUniformLocation(program, "uOffset")

            val texIds = IntArray(1)
            GLES20.glGenTextures(1, texIds, 0)
            textureId = texIds[0]
            GLES20.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, textureId)
            GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_MIN_FILTER, GLES20.GL_LINEAR)
            GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_MAG_FILTER, GLES20.GL_LINEAR)
            GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_WRAP_S, GLES20.GL_CLAMP_TO_EDGE)
            GLES20.glTexParameteri(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, GLES20.GL_TEXTURE_WRAP_T, GLES20.GL_CLAMP_TO_EDGE)

            surfaceTexture = SurfaceTexture(textureId).apply {
                setDefaultBufferSize(outWidth, outHeight)
            }
            inputSurface = Surface(surfaceTexture)
            true
        } catch (e: Exception) {
            Log.e(TAG, "EGL init failed, falling back to direct surface: ${e.message}")
            release()
            false
        }
    }

    fun drawFrame(presentationTimeNs: Long) {
        val st = surfaceTexture ?: return
        st.updateTexImage()
        st.getTransformMatrix(texMatrix)

        val zoom = theaterZoom.coerceIn(0.60f, 1.0f)
        var targetX = 0f
        var targetY = 0f
        if (cinema3Dof) {
            // Subtle Vision-Pro-style stabilized floating theater offset driven by IMU head pose
            var dyaw = latestYaw - centerYaw
            while (dyaw > 180f) dyaw -= 360f
            while (dyaw < -180f) dyaw += 360f
            val dpitch = latestPitch - centerPitch
            // Soft follow drift so sitting/turning doesn't leave screen stuck off-axis
            centerYaw += dyaw * 0.008f
            centerPitch += dpitch * 0.008f
            targetX = (-dyaw / 38f).coerceIn(-0.42f, 0.42f)
            targetY = (dpitch / 28f).coerceIn(-0.34f, 0.34f)
        }
        smoothOffX += (targetX - smoothOffX) * 0.25f
        smoothOffY += (targetY - smoothOffY) * 0.25f

        GLES20.glViewport(0, 0, outWidth, outHeight)
        GLES20.glClearColor(0f, 0f, 0f, 1f)
        GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT)

        GLES20.glUseProgram(program)
        GLES20.glActiveTexture(GLES20.GL_TEXTURE0)
        GLES20.glBindTexture(GLES11Ext.GL_TEXTURE_EXTERNAL_OES, textureId)

        GLES20.glUniformMatrix4fv(uTexMatrixLoc, 1, false, texMatrix, 0)
        GLES20.glUniform2f(uScaleLoc, zoom, zoom)
        GLES20.glUniform2f(uOffsetLoc, smoothOffX, smoothOffY)

        quadBuffer.position(0)
        GLES20.glEnableVertexAttribArray(aPosLoc)
        GLES20.glVertexAttribPointer(aPosLoc, 2, GLES20.GL_FLOAT, false, 16, quadBuffer)

        quadBuffer.position(2)
        GLES20.glEnableVertexAttribArray(aTexLoc)
        GLES20.glVertexAttribPointer(aTexLoc, 2, GLES20.GL_FLOAT, false, 16, quadBuffer)

        GLES20.glDrawArrays(GLES20.GL_TRIANGLE_STRIP, 0, 4)

        EGLExt.eglPresentationTimeANDROID(eglDisplay, eglSurface, presentationTimeNs)
        EGL14.eglSwapBuffers(eglDisplay, eglSurface)
    }

    fun release() {
        runCatching { inputSurface?.release() }
        runCatching { surfaceTexture?.release() }
        inputSurface = null
        surfaceTexture = null
        if (eglDisplay != EGL14.EGL_NO_DISPLAY) {
            EGL14.eglMakeCurrent(eglDisplay, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT)
            if (eglSurface != EGL14.EGL_NO_SURFACE) EGL14.eglDestroySurface(eglDisplay, eglSurface)
            if (eglContext != EGL14.EGL_NO_CONTEXT) EGL14.eglDestroyContext(eglDisplay, eglContext)
            EGL14.eglTerminate(eglDisplay)
        }
        eglDisplay = EGL14.EGL_NO_DISPLAY
        eglContext = EGL14.EGL_NO_CONTEXT
        eglSurface = EGL14.EGL_NO_SURFACE
    }

    private fun buildProgram(vs: String, fs: String): Int {
        val v = compileShader(GLES20.GL_VERTEX_SHADER, vs)
        val f = compileShader(GLES20.GL_FRAGMENT_SHADER, fs)
        if (v == 0 || f == 0) return 0
        val p = GLES20.glCreateProgram()
        GLES20.glAttachShader(p, v)
        GLES20.glAttachShader(p, f)
        GLES20.glLinkProgram(p)
        val ok = IntArray(1)
        GLES20.glGetProgramiv(p, GLES20.GL_LINK_STATUS, ok, 0)
        return if (ok[0] == GLES20.GL_TRUE) p else 0
    }

    private fun compileShader(type: Int, src: String): Int {
        val s = GLES20.glCreateShader(type)
        GLES20.glShaderSource(s, src)
        GLES20.glCompileShader(s)
        val ok = IntArray(1)
        GLES20.glGetShaderiv(s, GLES20.GL_COMPILE_STATUS, ok, 0)
        return if (ok[0] == GLES20.GL_TRUE) s else 0
    }
}
