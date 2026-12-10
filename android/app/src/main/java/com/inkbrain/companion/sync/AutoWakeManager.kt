package com.inkbrain.companion.sync

import android.Manifest
import android.annotation.SuppressLint
import android.app.PendingIntent
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.ParcelUuid
import androidx.core.content.ContextCompat
import com.inkbrain.companion.ble.BleProtocol

object AutoWakeManager {
    private const val REQ_CODE = 4201

    private fun pendingIntent(context: Context): PendingIntent {
        val intent = Intent(context, BleWakeReceiver::class.java).apply {
            action = BleWakeReceiver.ACTION_BLE_FOUND
        }
        return PendingIntent.getBroadcast(
            context,
            REQ_CODE,
            intent,
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_MUTABLE
        )
    }

    fun hasBlePermissions(context: Context): Boolean {
        val scan = ContextCompat.checkSelfPermission(context, Manifest.permission.BLUETOOTH_SCAN)
        val conn = ContextCompat.checkSelfPermission(context, Manifest.permission.BLUETOOTH_CONNECT)
        return scan == PackageManager.PERMISSION_GRANTED && conn == PackageManager.PERMISSION_GRANTED
    }

    @SuppressLint("MissingPermission")
    fun enableAutoWake(context: Context) {
        if (!hasBlePermissions(context)) return
        val mgr = context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager
        val scanner = mgr.adapter?.bluetoothLeScanner ?: return
        val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(BleProtocol.SERVICE_UUID)).build()
        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_POWER)
            .build()
        runCatching {
            scanner.startScan(listOf(filter), settings, pendingIntent(context))
        }
    }

    @SuppressLint("MissingPermission")
    fun disableAutoWake(context: Context) {
        if (!hasBlePermissions(context)) return
        val mgr = context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager
        val scanner = mgr.adapter?.bluetoothLeScanner ?: return
        runCatching {
            scanner.stopScan(pendingIntent(context))
        }
    }
}
