package com.inkbrain.companion.ble

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.UUID
import java.util.zip.CRC32

object BleProtocol {
    val SERVICE_UUID: UUID = UUID.fromString("7b5d0001-9f3a-4b1c-8e2d-1a2b3c4d5e6f")
    val CTRL_RX_UUID: UUID = UUID.fromString("7b5d0002-9f3a-4b1c-8e2d-1a2b3c4d5e6f")
    val CTRL_TX_UUID: UUID = UUID.fromString("7b5d0003-9f3a-4b1c-8e2d-1a2b3c4d5e6f")
    val DATA_TX_UUID: UUID = UUID.fromString("7b5d0004-9f3a-4b1c-8e2d-1a2b3c4d5e6f")
    val DATA_RX_UUID: UUID = UUID.fromString("7b5d0005-9f3a-4b1c-8e2d-1a2b3c4d5e6f")
    val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

    const val WINDOW_SIZE = 16
    const val MAX_CHUNK_PAYLOAD = 480

    data class DataChunk(val seq: Int, val payload: ByteArray)

    fun encodeChunk(seq: Int, data: ByteArray, offset: Int, length: Int): ByteArray {
        val out = ByteArray(4 + length)
        out[0] = (seq and 0xFF).toByte()
        out[1] = ((seq ushr 8) and 0xFF).toByte()
        out[2] = (length and 0xFF).toByte()
        out[3] = ((length ushr 8) and 0xFF).toByte()
        System.arraycopy(data, offset, out, 4, length)
        return out
    }

    fun decodeChunk(packet: ByteArray): DataChunk? {
        if (packet.size < 4) return null
        val buf = ByteBuffer.wrap(packet).order(ByteOrder.LITTLE_ENDIAN)
        val seq = buf.short.toInt() and 0xFFFF
        val len = buf.short.toInt() and 0xFFFF
        if (len > packet.size - 4) return null
        val payload = packet.copyOfRange(4, 4 + len)
        return DataChunk(seq, payload)
    }

    fun crc32(bytes: ByteArray): Long {
        val c = CRC32()
        c.update(bytes)
        return c.value and 0xFFFFFFFFL
    }
}
