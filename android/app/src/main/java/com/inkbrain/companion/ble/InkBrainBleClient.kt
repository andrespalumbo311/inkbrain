package com.inkbrain.companion.ble

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.os.ParcelUuid
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.delay
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeout
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.util.Collections
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.math.min

@SuppressLint("MissingPermission")
class InkBrainBleClient(private val context: Context) {

    private sealed interface GattState {
        data object Disconnected : GattState
        data object Bonding : GattState
        data object Connecting : GattState
        data object Configuring : GattState
        data object Ready : GattState
        data object Closed : GattState
    }

    private val btManager = context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager
    private val adapter: BluetoothAdapter? = btManager.adapter

    private var gatt: BluetoothGatt? = null
    private var ctrlRx: BluetoothGattCharacteristic? = null
    private var ctrlTx: BluetoothGattCharacteristic? = null
    private var dataTx: BluetoothGattCharacteristic? = null
    private var dataRx: BluetoothGattCharacteristic? = null

    private var mtu: Int = 23
    private val closed = AtomicBoolean(false)
    @Volatile
    private var gattState: GattState = GattState.Disconnected
    private val ctrlMutex = Mutex()
    private val pendingOps: MutableSet<CompletableDeferred<*>> =
        Collections.synchronizedSet(HashSet())

    private val ctrlChannel = Channel<String>(Channel.UNLIMITED)
    private val dataChannel = Channel<ByteArray>(Channel.UNLIMITED)

    private var connectDeferred = CompletableDeferred<Unit>()
    private var servicesDeferred = CompletableDeferred<Unit>()
    private var mtuDeferred = CompletableDeferred<Int>()
    private var descDeferred = CompletableDeferred<Unit>()
    private var writeDeferred = CompletableDeferred<Unit>()

    private fun <T> newOp(): CompletableDeferred<T> {
        val d = CompletableDeferred<T>()
        pendingOps.add(d)
        d.invokeOnCompletion { pendingOps.remove(d) }
        return d
    }

    private fun failAllPending(cause: Throwable) {
        val snapshot = synchronized(pendingOps) { pendingOps.toList() }
        snapshot.forEach { op ->
            if (!op.isCompleted) op.completeExceptionally(cause)
        }
        ctrlChannel.close(cause)
        dataChannel.close(cause)
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                connectDeferred.complete(Unit)
                return
            }
            if (newState == BluetoothProfile.STATE_DISCONNECTED || status != BluetoothGatt.GATT_SUCCESS) {
                if (gattState != GattState.Closed) {
                    gattState = GattState.Disconnected
                }
                failAllPending(IllegalStateException("GATT disconnected (status=$status, state=$newState)"))
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, newMtu: Int, status: Int) {
            mtu = if (status == BluetoothGatt.GATT_SUCCESS) newMtu else 23
            mtuDeferred.complete(mtu)
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                servicesDeferred.complete(Unit)
            } else {
                servicesDeferred.completeExceptionally(IllegalStateException("Service discovery failed ($status)"))
            }
        }

        override fun onDescriptorWrite(g: BluetoothGatt, descriptor: BluetoothGattDescriptor, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                descDeferred.complete(Unit)
            } else {
                descDeferred.completeExceptionally(IllegalStateException("Descriptor write failed ($status)"))
            }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, characteristic: BluetoothGattCharacteristic, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) {
                writeDeferred.complete(Unit)
            } else {
                writeDeferred.completeExceptionally(IllegalStateException("Char write failed ($status)"))
            }
        }

        @Deprecated("Deprecated in API 33")
        override fun onCharacteristicChanged(g: BluetoothGatt, characteristic: BluetoothGattCharacteristic) {
            val value = characteristic.value ?: return
            handleNotification(characteristic, value)
        }

        override fun onCharacteristicChanged(
            g: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray
        ) {
            handleNotification(characteristic, value)
        }
    }

    private fun handleNotification(characteristic: BluetoothGattCharacteristic, value: ByteArray) {
        when (characteristic.uuid) {
            BleProtocol.CTRL_TX_UUID -> ctrlChannel.trySend(value.toString(Charsets.UTF_8))
            BleProtocol.DATA_TX_UUID -> dataChannel.trySend(value.copyOf())
        }
    }

    suspend fun scanForDevice(timeoutMs: Long = 20_000L): BluetoothDevice {
        val scanner = adapter?.bluetoothLeScanner ?: error("Bluetooth LE scanner unavailable")
        val found = CompletableDeferred<BluetoothDevice>()
        val cb = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                if (!found.isCompleted) found.complete(result.device)
            }

            override fun onScanFailed(errorCode: Int) {
                if (!found.isCompleted) found.completeExceptionally(IllegalStateException("BLE scan failed ($errorCode)"))
            }
        }
        val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(BleProtocol.SERVICE_UUID)).build()
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        scanner.startScan(listOf(filter), settings, cb)
        return try {
            withTimeout(timeoutMs) { found.await() }
        } finally {
            runCatching { scanner.stopScan(cb) }
        }
    }

    suspend fun ensureBonded(
        device: BluetoothDevice,
        onStatus: ((String) -> Unit)? = null,
        timeoutMs: Long = 45_000L
    ) {
        if (device.bondState == BluetoothDevice.BOND_BONDED) return
        onStatus?.invoke("Pairing... enter PIN shown on PaperMono")
        val bonded = CompletableDeferred<Unit>()
        val receiver = object : BroadcastReceiver() {
            override fun onReceive(ctx: Context, intent: Intent) {
                if (intent.action != BluetoothDevice.ACTION_BOND_STATE_CHANGED) return
                val dev: BluetoothDevice? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
                } else {
                    @Suppress("DEPRECATION")
                    intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE)
                }
                if (dev?.address != device.address) return
                val state = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE)
                val prev = intent.getIntExtra(BluetoothDevice.EXTRA_PREVIOUS_BOND_STATE, BluetoothDevice.BOND_NONE)
                if (state == BluetoothDevice.BOND_BONDED && !bonded.isCompleted) {
                    bonded.complete(Unit)
                } else if (state == BluetoothDevice.BOND_NONE && prev == BluetoothDevice.BOND_BONDING && !bonded.isCompleted) {
                    bonded.completeExceptionally(
                        IllegalStateException("BLE pairing failed or cancelled. Check PIN on PaperMono.")
                    )
                }
            }
        }
        val filter = IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            context.registerReceiver(receiver, filter, Context.RECEIVER_EXPORTED)
        } else {
            @Suppress("UnspecifiedRegisterReceiverFlag")
            context.registerReceiver(receiver, filter)
        }
        try {
            if (device.bondState == BluetoothDevice.BOND_NONE) {
                check(device.createBond()) { "Failed to start BLE pairing" }
            }
            withTimeout(timeoutMs) { bonded.await() }
            delay(450)
        } finally {
            runCatching { context.unregisterReceiver(receiver) }
        }
    }

    suspend fun connect(device: BluetoothDevice, onStatus: ((String) -> Unit)? = null) {
        check(gattState == GattState.Disconnected) { "Invalid GATT state for connect: $gattState" }
        gattState = GattState.Bonding
        ensureBonded(device, onStatus)

        gattState = GattState.Connecting
        connectDeferred = newOp()
        servicesDeferred = newOp()
        mtuDeferred = newOp()

        val g = device.connectGatt(context, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
            ?: run {
                gattState = GattState.Disconnected
                error("connectGatt returned null")
            }
        gatt = g
        withTimeout(15_000L) { connectDeferred.await() }

        gattState = GattState.Configuring
        g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_HIGH)
        runCatching {
            g.setPreferredPhy(
                BluetoothDevice.PHY_LE_2M_MASK,
                BluetoothDevice.PHY_LE_2M_MASK,
                BluetoothDevice.PHY_OPTION_NO_PREFERRED
            )
        }

        g.requestMtu(517)
        runCatching { withTimeout(5_000L) { mtuDeferred.await() } }

        check(g.discoverServices()) { "discoverServices() returned false" }
        withTimeout(10_000L) { servicesDeferred.await() }

        val svc = g.getService(BleProtocol.SERVICE_UUID) ?: error("InkBrain GATT service not found")
        ctrlRx = svc.getCharacteristic(BleProtocol.CTRL_RX_UUID) ?: error("CTRL_RX missing")
        ctrlTx = svc.getCharacteristic(BleProtocol.CTRL_TX_UUID) ?: error("CTRL_TX missing")
        dataTx = svc.getCharacteristic(BleProtocol.DATA_TX_UUID) ?: error("DATA_TX missing")
        dataRx = svc.getCharacteristic(BleProtocol.DATA_RX_UUID) ?: error("DATA_RX missing")

        enableNotifications(ctrlTx!!)
        enableNotifications(dataTx!!)
        gattState = GattState.Ready
    }

    private suspend fun enableNotifications(ch: BluetoothGattCharacteristic) {
        check(gattState == GattState.Configuring) { "Invalid GATT state for enableNotifications: $gattState" }
        val g = gatt ?: error("Not connected")
        check(g.setCharacteristicNotification(ch, true)) { "setCharacteristicNotification failed" }
        val cccd = ch.getDescriptor(BleProtocol.CCCD_UUID) ?: error("CCCD missing on ${ch.uuid}")
        descDeferred = newOp()
        @Suppress("DEPRECATION")
        cccd.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
        @Suppress("DEPRECATION")
        check(g.writeDescriptor(cccd)) { "writeDescriptor failed" }
        withTimeout(5_000L) { descDeferred.await() }
    }

    private suspend fun writeCtrl(json: JSONObject, awaitResponse: Boolean = true): JSONObject? =
        ctrlMutex.withLock {
            check(gattState == GattState.Ready) { "GATT not ready ($gattState)" }
            val g = gatt ?: error("Not connected")
            val ch = ctrlRx ?: error("CTRL_RX missing")
            val bytes = json.toString().toByteArray(Charsets.UTF_8)
            val op = newOp<Unit>()
            writeDeferred = op
            @Suppress("DEPRECATION")
            ch.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
            @Suppress("DEPRECATION")
            ch.value = bytes
            @Suppress("DEPRECATION")
            check(g.writeCharacteristic(ch)) { "writeCharacteristic CTRL_RX failed" }
            withTimeout(5_000L) { op.await() }

            if (!awaitResponse) return@withLock null
            while (true) {
                val raw = withTimeout(15_000L) { ctrlChannel.receive() }
                val resp = JSONObject(raw)
                if (!resp.optBoolean("ok", true)) {
                    error("Device error (${resp.optString("cmd")}): ${resp.optString("err")}")
                }
                return@withLock resp
            }
        }

    suspend fun hello(apiKey: String, epochSec: Long, tzOffsetSec: Int): JSONObject {
        val req = JSONObject()
            .put("cmd", "hello")
            .put("v", 1)
            .put("key", apiKey)
            .put("epoch", epochSec)
            .put("tz_off", tzOffsetSec)
        return writeCtrl(req)!!
    }

    suspend fun getFile(path: String, onProgress: ((Long, Long) -> Unit)? = null): ByteArray {
        while (dataChannel.tryReceive().isSuccess) { /* drain stale */ }
        val start = writeCtrl(JSONObject().put("cmd", "get").put("path", path))!!
        val totalSize = start.optLong("size", 0L)
        val out = ByteArrayOutputStream(totalSize.toInt().coerceAtLeast(64))
        var expectedSeq = 0
        var inWindow = 0

        if (totalSize > 0) {
            while (out.size() < totalSize) {
                val pkt = withTimeout(15_000L) { dataChannel.receive() }
                val chunk = BleProtocol.decodeChunk(pkt) ?: continue
                if (chunk.seq != expectedSeq) continue
                out.write(chunk.payload)
                expectedSeq++
                inWindow++
                onProgress?.invoke(out.size().toLong(), totalSize)
                if (inWindow >= BleProtocol.WINDOW_SIZE && out.size() < totalSize) {
                    inWindow = 0
                    writeCtrl(
                        JSONObject().put("cmd", "ack").put("seq", expectedSeq),
                        awaitResponse = false
                    )
                }
            }
        }

        val doneMsg = withTimeout(15_000L) { ctrlChannel.receive() }
        val doneJson = JSONObject(doneMsg)
        if (!doneJson.optBoolean("ok", false) || doneJson.optString("cmd") != "get_done") {
            error("Unexpected get_done response: $doneMsg")
        }
        val bytes = out.toByteArray()
        val expectedCrc = doneJson.optLong("crc", -1L)
        if (expectedCrc >= 0L && BleProtocol.crc32(bytes) != expectedCrc) {
            error("CRC32 mismatch downloading $path")
        }
        return bytes
    }

    suspend fun putFile(path: String, bytes: ByteArray) {
        val crc = BleProtocol.crc32(bytes)
        writeCtrl(
            JSONObject()
                .put("cmd", "put_begin")
                .put("path", path)
                .put("size", bytes.size)
                .put("crc", crc)
        )

        val g = gatt ?: error("Not connected")
        val ch = dataRx ?: error("DATA_RX missing")
        val maxPayload = min(BleProtocol.MAX_CHUNK_PAYLOAD, (mtu - 7).coerceAtLeast(16))

        var offset = 0
        var seq = 0
        var inWindow = 0
        while (offset < bytes.size) {
            val len = min(maxPayload, bytes.size - offset)
            val pkt = BleProtocol.encodeChunk(seq, bytes, offset, len)
            @Suppress("DEPRECATION")
            ch.writeType = BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
            @Suppress("DEPRECATION")
            ch.value = pkt
            @Suppress("DEPRECATION")
            var sent = g.writeCharacteristic(ch)
            var retries = 0
            while (!sent && retries < 10) {
                delay(10)
                @Suppress("DEPRECATION")
                sent = g.writeCharacteristic(ch)
                retries++
            }
            check(sent) { "writeCharacteristic DATA_RX failed at seq=$seq" }
            offset += len
            seq++
            inWindow++
            delay(3)

            if (inWindow >= BleProtocol.WINDOW_SIZE || offset >= bytes.size) {
                inWindow = 0
                val ackRaw = withTimeout(15_000L) { ctrlChannel.receive() }
                val ack = JSONObject(ackRaw)
                if (!ack.optBoolean("ok", false) || ack.optString("cmd") != "put_ack") {
                    error("Expected put_ack, got: $ackRaw")
                }
            }
        }

        writeCtrl(JSONObject().put("cmd", "put_end"))
    }

    suspend fun deleteFile(path: String) {
        writeCtrl(JSONObject().put("cmd", "del").put("path", path))
    }

    suspend fun clearDirty(relPath: String) {
        writeCtrl(JSONObject().put("cmd", "clear_dirty").put("path", relPath))
    }

    suspend fun sendStatus(message: String) {
        runCatching { writeCtrl(JSONObject().put("cmd", "status").put("msg", message)) }
    }

    suspend fun sendDone(
        ok: Boolean,
        uploaded: Int,
        failed: Int,
        askUnreadInc: Int,
        vaultOk: Boolean,
        summary: String,
        reply: String
    ) {
        val json = JSONObject()
            .put("cmd", "done")
            .put("ok", ok)
            .put("uploaded", uploaded)
            .put("failed", failed)
            .put("ask_unread_inc", askUnreadInc)
            .put("vault_ok", vaultOk)
            .put("summary", summary.take(220))
            .put("reply", reply.take(240))
        writeCtrl(json)
    }

    fun close() {
        if (closed.compareAndSet(false, true)) {
            gattState = GattState.Closed
            failAllPending(IllegalStateException("InkBrainBleClient closed"))
            runCatching { gatt?.disconnect() }
            runCatching { gatt?.close() }
            gatt = null
        }
    }
}
