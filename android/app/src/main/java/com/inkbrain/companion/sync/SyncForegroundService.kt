package com.inkbrain.companion.sync

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.bluetooth.BluetoothDevice
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat
import com.inkbrain.companion.R
import com.inkbrain.companion.data.SettingsStore
import com.inkbrain.companion.ui.MainActivity
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch

class SyncForegroundService : Service() {

    private val serviceScope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private var syncJob: Job? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        ensureChannel()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_CANCEL) {
            syncJob?.cancel()
            SyncStateHolder.cancel()
            stopForeground(STOP_FOREGROUND_REMOVE)
            stopSelf()
            return START_NOT_STICKY
        }

        val device: BluetoothDevice? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            intent?.getParcelableExtra(EXTRA_DEVICE, BluetoothDevice::class.java)
        } else {
            @Suppress("DEPRECATION")
            intent?.getParcelableExtra(EXTRA_DEVICE)
        }

        val notif = buildNotification("Starting InkBrain BLE sync...", null)
        startForeground(
            NOTIF_ID,
            notif,
            ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
        )

        if (!SyncStateHolder.tryStart("Starting sync...")) {
            return START_NOT_STICKY
        }

        val orchestrator = SyncOrchestrator(applicationContext, SettingsStore(applicationContext))

        syncJob = serviceScope.launch {
            val result = orchestrator.runSync(device) { msg, prog ->
                SyncStateHolder.updateProgress(statusText = msg, progress = prog)
                val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
                nm.notify(NOTIF_ID, buildNotification(msg, prog))
            }
            if (result.isSuccess) {
                SyncStateHolder.completeSuccess(result.getOrDefault("Sync OK"))
            } else {
                val err = result.exceptionOrNull()?.message ?: "Sync failed"
                SyncStateHolder.completeError(err)
            }
            stopForeground(STOP_FOREGROUND_DETACH)
            stopSelf()
        }

        return START_NOT_STICKY
    }

    override fun onDestroy() {
        if (SyncStateHolder.state.value.isRunning) {
            SyncStateHolder.cancel()
        }
        serviceScope.cancel()
        super.onDestroy()
    }

    private fun ensureChannel() {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val ch = NotificationChannel(CHANNEL_ID, "InkBrain Sync", NotificationManager.IMPORTANCE_LOW)
        nm.createNotificationChannel(ch)
    }

    private fun buildNotification(text: String, progress: Float?): Notification {
        val openIntent = PendingIntent.getActivity(
            this,
            0,
            Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )
        val cancelIntent = PendingIntent.getService(
            this,
            1,
            Intent(this, SyncForegroundService::class.java).apply { action = ACTION_CANCEL },
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )
        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_inkbrain_notify)
            .setContentTitle("InkBrain BLE Bridge")
            .setContentText(text)
            .setContentIntent(openIntent)
            .setOngoing(true)
            .apply {
                if (progress != null) {
                    setProgress(100, (progress * 100).toInt().coerceIn(0, 100), false)
                } else {
                    setProgress(0, 0, true)
                }
            }
            .addAction(android.R.drawable.ic_menu_close_clear_cancel, "Cancel", cancelIntent)
            .build()
    }

    companion object {
        private const val CHANNEL_ID = "inkbrain_sync"
        private const val NOTIF_ID = 9001
        const val ACTION_CANCEL = "com.inkbrain.companion.ACTION_CANCEL_SYNC"
        const val EXTRA_DEVICE = "extra_device"

        fun startSync(context: Context, device: BluetoothDevice? = null) {
            val intent = Intent(context, SyncForegroundService::class.java).apply {
                if (device != null) putExtra(EXTRA_DEVICE, device)
            }
            context.startForegroundService(intent)
        }
    }
}
