package com.g3fusion.pedritapps.util

import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioTrack
import kotlin.math.PI
import kotlin.math.sin

/**
 * Generates a short, crisp 880 Hz audio click (35 ms) synced with an on-screen visual flash
 * so the user can dial in their exact Bluetooth earbud lip-sync delay (0–280 ms) in 5 seconds.
 */
object LipSyncBeepTester {
    private const val SAMPLE_RATE = 44100
    private val pcm: ShortArray by lazy {
        val samples = (SAMPLE_RATE * 0.035).toInt()
        ShortArray(samples) { i ->
            val env = 1.0 - (i.toDouble() / samples)
            (sin(2.0 * PI * 880.0 * i / SAMPLE_RATE) * env * 22000.0).toInt().toShort()
        }
    }

    fun playClick() {
        Thread({
            var track: AudioTrack? = null
            try {
                track = AudioTrack.Builder()
                    .setAudioAttributes(
                        AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_MEDIA)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                            .build()
                    )
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
                            .setSampleRate(SAMPLE_RATE)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                            .build()
                    )
                    .setTransferMode(AudioTrack.MODE_STATIC)
                    .setBufferSizeInBytes(pcm.size * 2)
                    .build()
                track.write(pcm, 0, pcm.size)
                track.play()
                Thread.sleep(90)
            } catch (_: Exception) {
                // ignore audio focus issues during calibration
            } finally {
                runCatching { track?.stop() }
                runCatching { track?.release() }
            }
        }, "g3-lipsync-click").start()
    }
}
