package com.g3fusion.pedritapps.protocol

import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * Exact wire-compatible implementation of eyepiece-rpc.proto (version 4) matching
 * mods/pcdisplay/web/wire.ts and mods/pcdisplay/bridge/pcdisplay_bridge.c.
 *
 * Every wire record is: [4-byte big-endian length][serialized Envelope protobuf].
 */
object EyepieceProtocol {
    const val EP_VERSION = 4
    const val MAX_RECORD = 4 shl 20

    // Envelope field tags (permanent in eyepiece-rpc.proto)
    const val TAG_ID = 1
    const val TAG_LOG = 32
    const val TAG_POSE = 33
    const val TAG_VIDEO = 50
    const val TAG_PING = 51
    const val TAG_CONTROL = 52
    const val TAG_PONG = 57
    const val TAG_FRAME = 58
    const val TAG_INFO = 59
    const val TAG_CONFIGURE = 65
    const val TAG_CONFIGURE_ACK = 66

    const val CODEC_H264 = 0
    const val CODEC_HEVC = 1

    const val LAYOUT_MONO = 0
    const val LAYOUT_SBS = 1

    const val CONTROL_RECENTER = 1
    const val CONTROL_QUIT = 2
    const val CONTROL_HEADTRACK = 3

    const val CONFIGURE_READY = 0

    data class Pose(
        val yaw: Float,
        val pitch: Float,
        val roll: Float,
        val deviceUs: Long,
        val active: Boolean,
        val source: Int,
    )

    data class Info(
        val version: Int,
        val width: Int,
        val height: Int,
        val decoder: Int,
        val headtrack: Int,
        val flags: Int,
    )

    data class FrameStats(
        val ptsUs: Long,
        val receivedUs: Long,
        val shownUs: Long,
        val decodeUs: Long,
        val convertUs: Long,
        val queueDepth: Int,
        val dropped: Long,
    )

    sealed class Incoming {
        data class BridgeInfo(val info: Info) : Incoming()
        data class BridgePose(val pose: Pose) : Incoming()
        data class BridgePong(val pcUs: Long, val deviceUs: Long) : Incoming()
        data class BridgeFrame(val frame: FrameStats) : Incoming()
        data class BridgeLog(val line: String) : Incoming()
        data class ConfigureAck(val id: String, val status: Int) : Incoming()
        data class Unknown(val tag: Int) : Incoming()
    }

    private class ProtoWriter {
        private val out = ByteArrayOutputStream(256)

        fun varint(value: Long): ProtoWriter {
            var v = value
            while ((v and 0x7FL.inv()) != 0L) {
                out.write(((v.toInt() and 0x7F) or 0x80))
                v = v ushr 7
            }
            out.write(v.toInt() and 0x7F)
            return this
        }

        fun tag(field: Int, wireType: Int): ProtoWriter = varint(((field shl 3) or wireType).toLong())

        fun uint(field: Int, value: Long): ProtoWriter {
            if (value != 0L) tag(field, 0).varint(value)
            return this
        }

        fun bool(field: Int, value: Boolean): ProtoWriter {
            if (value) tag(field, 0).varint(1L)
            return this
        }

        fun bytes(field: Int, data: ByteArray, offset: Int = 0, length: Int = data.size): ProtoWriter {
            tag(field, 2).varint(length.toLong())
            out.write(data, offset, length)
            return this
        }

        fun string(field: Int, value: String): ProtoWriter =
            bytes(field, value.toByteArray(Charsets.UTF_8))

        fun message(field: Int, inner: ProtoWriter): ProtoWriter = bytes(field, inner.toByteArray())

        fun toByteArray(): ByteArray = out.toByteArray()
    }

    private fun wrapRecord(envelope: ProtoWriter): ByteArray {
        val body = envelope.toByteArray()
        val result = ByteArray(4 + body.size)
        result[0] = ((body.size ushr 24) and 0xFF).toByte()
        result[1] = ((body.size ushr 16) and 0xFF).toByte()
        result[2] = ((body.size ushr 8) and 0xFF).toByte()
        result[3] = (body.size and 0xFF).toByte()
        System.arraycopy(body, 0, result, 4, body.size)
        return result
    }

    private fun envelope(tag: Int, body: ProtoWriter, id: String? = null): ProtoWriter {
        val env = ProtoWriter()
        if (id != null) env.string(TAG_ID, id)
        return env.message(tag, body)
    }

    fun encodeConfigure(id: String, codec: Int = CODEC_H264, layout: Int = LAYOUT_MONO): ByteArray =
        wrapRecord(
            envelope(
                TAG_CONFIGURE,
                ProtoWriter().uint(1, codec.toLong()).uint(2, layout.toLong()),
                id,
            )
        )

    fun encodeVideo(
        ptsUs: Long,
        codec: Int,
        isKeyFrame: Boolean,
        accessUnit: ByteArray,
        offset: Int = 0,
        length: Int = accessUnit.size,
    ): ByteArray =
        wrapRecord(
            envelope(
                TAG_VIDEO,
                ProtoWriter()
                    .uint(1, ptsUs)
                    .uint(2, codec.toLong())
                    .bool(3, isKeyFrame)
                    .bytes(4, accessUnit, offset, length),
            )
        )

    fun encodePing(pcUs: Long): ByteArray =
        wrapRecord(envelope(TAG_PING, ProtoWriter().uint(1, pcUs)))

    fun encodeControl(operation: Int, enabled: Boolean = false): ByteArray =
        wrapRecord(
            envelope(
                TAG_CONTROL,
                ProtoWriter().uint(1, operation.toLong()).bool(2, enabled),
            )
        )

    private sealed class FieldVal {
        data class Num(val v: Long) : FieldVal()
        data class Flt(val v: Float) : FieldVal()
        data class Bytes(val v: ByteArray) : FieldVal()
    }

    private fun parseFields(buf: ByteArray, floatFields: Set<Int> = emptySet()): Map<Int, FieldVal> {
        val map = LinkedHashMap<Int, FieldVal>()
        var i = 0
        fun readVarint(): Long {
            var res = 0L
            var shift = 0
            while (true) {
                if (i >= buf.size) throw IllegalArgumentException("truncated varint")
                val b = buf[i++].toInt() and 0xFF
                res = res or ((b and 0x7F).toLong() shl shift)
                if ((b and 0x80) == 0) return res
                shift += 7
                if (shift > 63) throw IllegalArgumentException("varint overflow")
            }
        }
        while (i < buf.size) {
            val key = readVarint()
            val field = (key ushr 3).toInt()
            when ((key and 7L).toInt()) {
                0 -> map[field] = FieldVal.Num(readVarint())
                1 -> {
                    if (i + 8 > buf.size) throw IllegalArgumentException("truncated fixed64")
                    val v = ByteBuffer.wrap(buf, i, 8).order(ByteOrder.LITTLE_ENDIAN).long
                    map[field] = FieldVal.Num(v)
                    i += 8
                }
                2 -> {
                    val n = readVarint().toInt()
                    if (n < 0 || i + n > buf.size) throw IllegalArgumentException("truncated bytes")
                    map[field] = FieldVal.Bytes(buf.copyOfRange(i, i + n))
                    i += n
                }
                5 -> {
                    if (i + 4 > buf.size) throw IllegalArgumentException("truncated fixed32")
                    val bb = ByteBuffer.wrap(buf, i, 4).order(ByteOrder.LITTLE_ENDIAN)
                    map[field] = if (field in floatFields) {
                        FieldVal.Flt(bb.float)
                    } else {
                        FieldVal.Num(bb.int.toLong() and 0xFFFFFFFFL)
                    }
                    i += 4
                }
                else -> throw IllegalArgumentException("unsupported wire type")
            }
        }
        return map
    }

    private fun Map<Int, FieldVal>.num(field: Int): Long = (this[field] as? FieldVal.Num)?.v ?: 0L
    private fun Map<Int, FieldVal>.flt(field: Int): Float = (this[field] as? FieldVal.Flt)?.v ?: 0f

    fun decodeEnvelope(payload: ByteArray): Incoming {
        val env = parseFields(payload)
        val id = (env[TAG_ID] as? FieldVal.Bytes)?.v?.toString(Charsets.UTF_8) ?: ""
        for ((tag, value) in env) {
            if (tag == TAG_ID || value !is FieldVal.Bytes) continue
            val body = value.v
            return when (tag) {
                TAG_INFO -> {
                    val m = parseFields(body)
                    Incoming.BridgeInfo(
                        Info(
                            version = m.num(1).toInt(),
                            width = m.num(2).toInt(),
                            height = m.num(3).toInt(),
                            decoder = m.num(4).toInt(),
                            headtrack = m.num(5).toInt(),
                            flags = m.num(6).toInt(),
                        )
                    )
                }
                TAG_POSE -> {
                    val m = parseFields(body, setOf(1, 2, 3))
                    Incoming.BridgePose(
                        Pose(
                            yaw = m.flt(1),
                            pitch = m.flt(2),
                            roll = m.flt(3),
                            deviceUs = m.num(4),
                            active = m.num(5) != 0L,
                            source = m.num(6).toInt(),
                        )
                    )
                }
                TAG_PONG -> {
                    val m = parseFields(body)
                    Incoming.BridgePong(pcUs = m.num(1), deviceUs = m.num(2))
                }
                TAG_FRAME -> {
                    val m = parseFields(body)
                    Incoming.BridgeFrame(
                        FrameStats(
                            ptsUs = m.num(1),
                            receivedUs = m.num(2),
                            shownUs = m.num(3),
                            decodeUs = m.num(4),
                            convertUs = m.num(5),
                            queueDepth = m.num(6).toInt(),
                            dropped = m.num(7),
                        )
                    )
                }
                TAG_LOG -> {
                    val m = parseFields(body)
                    val line = (m[1] as? FieldVal.Bytes)?.v?.toString(Charsets.UTF_8) ?: ""
                    Incoming.BridgeLog(line)
                }
                TAG_CONFIGURE_ACK -> {
                    val m = parseFields(body)
                    Incoming.ConfigureAck(id = id, status = m.num(2).toInt())
                }
                else -> Incoming.Unknown(tag)
            }
        }
        return Incoming.Unknown(0)
    }
}
