package com.inkbrain.companion.sync

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.le.BluetoothLeScanner
import android.bluetooth.le.ScanResult
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Build

class BleWakeReceiver : BroadcastReceiver() {
    @SuppressLint("MissingPermission")
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != ACTION_BLE_FOUND) return
        val now = System.currentTimeMillis()
        if (now - lastWakeMs < DEBOUNCE_MS) return
        if (SyncStateHolder.state.value.isRunning) return

        val results: List<ScanResult>? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            intent.getParcelableArrayListExtra(BluetoothLeScanner.EXTRA_LIST_SCAN_RESULT, ScanResult::class.java)
        } else {
            @Suppress("DEPRECATION")
            intent.getParcelableArrayListExtra(BluetoothLeScanner.EXTRA_LIST_SCAN_RESULT)
        }
        val device: BluetoothDevice? = results?.firstOrNull()?.device
        if (device != null && device.bondState == BluetoothDevice.BOND_BONDED) {
            lastWakeMs = now
            SyncForegroundService.startSync(context, device)
        }
    }

    companion object {
        const val ACTION_BLE_FOUND = "com.inkbrain.companion.ACTION_BLE_FOUND"
        private const val DEBOUNCE_MS = 15_000L
        @Volatile
        private var lastWakeMs = 0L
    }
}
