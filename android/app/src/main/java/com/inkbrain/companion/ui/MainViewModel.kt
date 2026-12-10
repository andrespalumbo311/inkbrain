package com.inkbrain.companion.ui

import android.app.Application
import android.content.Intent
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.inkbrain.companion.data.AppSettings
import com.inkbrain.companion.data.SettingsStore
import com.inkbrain.companion.sync.AutoWakeManager
import com.inkbrain.companion.sync.SyncForegroundService
import com.inkbrain.companion.sync.SyncState
import com.inkbrain.companion.sync.SyncStateHolder
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.stateIn

class MainViewModel(application: Application) : AndroidViewModel(application) {
    val store = SettingsStore(application.applicationContext)

    val settings: StateFlow<AppSettings> = store.settingsFlow.stateIn(
        scope = viewModelScope,
        started = SharingStarted.WhileSubscribed(5_000),
        initialValue = AppSettings()
    )

    val syncState: StateFlow<SyncState> = SyncStateHolder.state

    fun updateAutoWake(hasPermissions: Boolean, enabled: Boolean) {
        if (!hasPermissions) return
        val ctx = getApplication<Application>().applicationContext
        if (enabled) {
            AutoWakeManager.enableAutoWake(ctx)
        } else {
            AutoWakeManager.disableAutoWake(ctx)
        }
    }

    fun startSync() {
        SyncForegroundService.startSync(getApplication<Application>().applicationContext)
    }

    fun cancelSync() {
        val ctx = getApplication<Application>().applicationContext
        ctx.startService(
            Intent(ctx, SyncForegroundService::class.java).apply {
                action = SyncForegroundService.ACTION_CANCEL
            }
        )
    }
}
