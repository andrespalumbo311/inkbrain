package com.inkbrain.companion.ble

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Test

class BleProtocolTest {
    @Test
    fun chunkEncodeDecodeRoundTrip() {
        val payload = "Hello InkBrain BLE!".toByteArray(Charsets.UTF_8)
        val packet = BleProtocol.encodeChunk(seq = 42, data = payload, offset = 0, length = payload.size)
        val decoded = BleProtocol.decodeChunk(packet)
        assertNotNull(decoded)
        assertEquals(42, decoded!!.seq)
        assertArrayEquals(payload, decoded.payload)
    }

    @Test
    fun crc32MatchesStandardIeeeVector() {
        val vector = "123456789".toByteArray(Charsets.US_ASCII)
        assertEquals(0xCBF43926L, BleProtocol.crc32(vector))
    }
}
