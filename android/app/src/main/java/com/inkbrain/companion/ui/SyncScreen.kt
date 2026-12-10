package com.inkbrain.companion.ui

import android.annotation.SuppressLint
import android.bluetooth.BluetoothManager
import android.content.Context
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.inkbrain.companion.data.AppSettings
import com.inkbrain.companion.sync.SyncState

@SuppressLint("MissingPermission")
@Composable
fun SyncScreen(
    modifier: Modifier = Modifier,
    syncState: SyncState,
    settings: AppSettings,
    hasPermissions: Boolean,
    onRequestPermissions: () -> Unit,
    onStartSync: () -> Unit,
    onCancelSync: () -> Unit
) {
    val context = LocalContext.current
    val isBonded = remember(hasPermissions, syncState.isRunning) {
        if (!hasPermissions) false
        else runCatching {
            val mgr = context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager
            mgr.adapter?.bondedDevices?.any { it.name?.contains("InkBrain", ignoreCase = true) == true } == true
        }.getOrDefault(false)
    }
    Column(
        modifier = modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp)
    ) {
        Text("InkBrain Bridge", style = MaterialTheme.typography.headlineMedium)

        if (!hasPermissions) {
            Card(
                colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.errorContainer),
                modifier = Modifier.fillMaxWidth()
            ) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text(
                        "Bluetooth & Notification permissions required",
                        style = MaterialTheme.typography.titleMedium,
                        color = MaterialTheme.colorScheme.onErrorContainer
                    )
                    Text(
                        "Grant BLE Scan/Connect permissions so InkBrain can auto-wake and bridge your PaperMono.",
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onErrorContainer
                    )
                    Button(onClick = onRequestPermissions) {
                        Text("Grant Permissions")
                    }
                }
            }
        }

        Card(modifier = Modifier.fillMaxWidth()) {
            Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Text("BLE Status", style = MaterialTheme.typography.titleMedium)
                Text(
                    text = syncState.displayText,
                    style = MaterialTheme.typography.bodyLarge,
                    color = if (syncState is SyncState.Error) {
                        MaterialTheme.colorScheme.error
                    } else {
                        MaterialTheme.colorScheme.onSurface
                    }
                )
                if (syncState is SyncState.Running) {
                    val prog = syncState.progress
                    if (prog != null) {
                        LinearProgressIndicator(
                            progress = { prog },
                            modifier = Modifier.fillMaxWidth()
                        )
                    } else {
                        LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                    Button(
                        onClick = onStartSync,
                        enabled = hasPermissions && !syncState.isRunning,
                        modifier = Modifier.weight(1f)
                    ) {
                        Text("Sync Now")
                    }
                    if (syncState.isRunning) {
                        OutlinedButton(onClick = onCancelSync) {
                            Text("Cancel")
                        }
                    }
                }
                Text(
                    text = if (isBonded) {
                        "Pairing: Paired with InkBrain-PaperMono"
                    } else {
                        "Pairing: Not paired (tap Sync Now while PaperMono is in BLE mode to enter 6-digit PIN)"
                    },
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
                Text(
                    text = if (settings.autoWakeEnabled) {
                        "Auto-Wake: ON (listens passively for paired PaperMono)"
                    } else {
                        "Auto-Wake: OFF (manual / Quick Tile sync only)"
                    },
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
        }

        if (settings.lastAskReply.isNotBlank()) {
            Card(modifier = Modifier.fillMaxWidth()) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("Last ASK Reply", style = MaterialTheme.typography.titleMedium)
                    Text(settings.lastAskReply, style = MaterialTheme.typography.bodyMedium)
                }
            }
        }

        if (settings.lastSyncSummary.isNotBlank()) {
            Card(modifier = Modifier.fillMaxWidth()) {
                Column(Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text("Last Sync", style = MaterialTheme.typography.titleSmall)
                    Text(settings.lastSyncSummary, style = MaterialTheme.typography.bodyMedium)
                }
            }
        }

        Spacer(Modifier.height(12.dp))
    }
}
