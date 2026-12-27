package com.g3fusion.pedritapps

import com.g3fusion.pedritapps.cast.HeadGestureController
import com.g3fusion.pedritapps.protocol.EyepieceProtocol
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder

class EyepieceProtocolTest {

    @Test
    fun configureRecordHasExactLengthPrefixAndFields() {
        val rec = EyepieceProtocol.encodeConfigure("1", EyepieceProtocol.CODEC_H264, EyepieceProtocol.LAYOUT_SBS)
        val bodyLen = ByteBuffer.wrap(rec, 0, 4).order(ByteOrder.BIG_ENDIAN).int
        assertEquals(rec.size - 4, bodyLen)
        // Tag 1 (id="1") -> 0x0A 0x01 0x31
        assertEquals(0x0A.toByte(), rec[4])
        assertEquals(0x01.toByte(), rec[5])
        assertEquals('1'.code.toByte(), rec[6])
    }

    @Test
    fun videoRecordCarriesAnnexBPayloadWithLengthPrefix() {
        val nal = byteArrayOf(0x00, 0x00, 0x00, 0x01, 0x65, 0x88.toByte(), 0x84.toByte())
        val rec = EyepieceProtocol.encodeVideo(123456L, EyepieceProtocol.CODEC_H264, true, nal)
        val bodyLen = ByteBuffer.wrap(rec, 0, 4).order(ByteOrder.BIG_ENDIAN).int
        assertEquals(rec.size - 4, bodyLen)
        // Tail of record must end with our exact NAL payload
        val tail = rec.copyOfRange(rec.size - nal.size, rec.size)
        assertTrue(tail.contentEquals(nal))
    }

    @Test
    fun decodePoseEnvelopeReadsFloatsAndActiveFlag() {
        // Hand-craft Pose message: field 1 yaw=0.5f, field 2 pitch=-0.25f, field 5 active=1
        val poseBody = ByteBuffer.allocate(17).order(ByteOrder.LITTLE_ENDIAN).apply {
            put(0x0D) // field 1 wire 5 (float)
            putFloat(0.5f)
            put(0x15) // field 2 wire 5 (float)
            putFloat(-0.25f)
            put(0x28) // field 5 wire 0 (varint)
            put(0x01)
        }.array().copyOf(12)

        // Wrap in Envelope field 33 (33*8 + 2 = 266 -> varint 0x8A 0x02)
        val env = byteArrayOf(0x8A.toByte(), 0x02, poseBody.size.toByte()) + poseBody
        val decoded = EyepieceProtocol.decodeEnvelope(env)
        assertTrue(decoded is EyepieceProtocol.Incoming.BridgePose)
        val p = (decoded as EyepieceProtocol.Incoming.BridgePose).pose
        assertEquals(0.5f, p.yaw, 1e-4f)
        assertEquals(-0.25f, p.pitch, 1e-4f)
        assertTrue(p.active)
    }

    @Test
    fun headGestureControllerTriggersOnlyOnDoubleNod() {
        var triggers = 0
        val ctl = HeadGestureController { triggers++ }.apply { enabled = true }
        // Establish baseline at 0 deg
        ctl.onPose(0f, 1000L)
        // Single nod -> no trigger
        ctl.onPose(20f, 1100L)
        ctl.onPose(2f, 1250L)
        assertEquals(0, triggers)
        // Second nod within 950 ms -> triggers!
        ctl.onPose(21f, 1450L)
        ctl.onPose(1f, 1600L)
        assertEquals(1, triggers)
        // Immediate third nod during 2.5s cooldown -> ignored
        ctl.onPose(22f, 1900L)
        ctl.onPose(0f, 2050L)
        assertEquals(1, triggers)
    }
}
