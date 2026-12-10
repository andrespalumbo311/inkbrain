package com.inkbrain.companion.sync

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import com.inkbrain.companion.data.SettingsStore
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch

class BootReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action != Intent.ACTION_BOOT_COMPLETED) return
        val pending = goAsync()
        CoroutineScope(Dispatchers.IO).launch {
            try {
                val settings = SettingsStore(context).get()
                if (settings.autoWakeEnabled) {
                    AutoWakeManager.enableAutoWake(context)
                }
            } finally {
                pending.finish()
            }
        }
    }
}
