package com.inkbrain.companion.sync

import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update

sealed interface SyncState {
    data object Idle : SyncState
    data class Running(val statusText: String, val progress: Float? = null) : SyncState
    data class Success(val summary: String) : SyncState
    data class Error(val message: String) : SyncState
    data object Cancelled : SyncState

    val isRunning: Boolean
        get() = this is Running

    val displayText: String
        get() = when (this) {
            Idle -> "Idle"
            is Running -> statusText
            is Success -> summary
            is Error -> message
            Cancelled -> "Cancelled"
        }
}

object SyncStateHolder {
    private val _state = MutableStateFlow<SyncState>(SyncState.Idle)
    val state: StateFlow<SyncState> = _state.asStateFlow()

    fun tryStart(initialStatus: String = "Starting sync..."): Boolean {
        while (true) {
            val cur = _state.value
            if (cur is SyncState.Running) return false
            if (_state.compareAndSet(cur, SyncState.Running(statusText = initialStatus))) {
                return true
            }
        }
    }

    fun updateProgress(statusText: String, progress: Float?) {
        _state.update { cur ->
            if (cur is SyncState.Running) SyncState.Running(statusText = statusText, progress = progress)
            else cur
        }
    }

    fun completeSuccess(summary: String) {
        _state.value = SyncState.Success(summary)
    }

    fun completeError(message: String) {
        _state.value = SyncState.Error(message)
    }

    fun cancel() {
        _state.value = SyncState.Cancelled
    }

    fun reset() {
        _state.value = SyncState.Idle
    }
}
