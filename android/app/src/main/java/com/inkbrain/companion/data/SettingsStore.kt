package com.inkbrain.companion.data

import android.content.Context
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map

private val Context.dataStore by preferencesDataStore(name = "inkbrain_settings")

data class AppSettings(
    val serverUrl: String = "",
    val apiKey: String = "",
    val autoWakeEnabled: Boolean = true,
    val lastSyncSummary: String = "",
    val lastAskReply: String = "",
    val historyLog: String = ""
)

class SettingsStore(private val context: Context) {
    private object Keys {
        val SERVER_URL = stringPreferencesKey("server_url")
        val API_KEY = stringPreferencesKey("api_key")
        val AUTO_WAKE = booleanPreferencesKey("auto_wake")
        val LAST_SUMMARY = stringPreferencesKey("last_summary")
        val LAST_REPLY = stringPreferencesKey("last_reply")
        val HISTORY_LOG = stringPreferencesKey("history_log")
    }

    val settingsFlow: Flow<AppSettings> = context.dataStore.data.map { prefs ->
        AppSettings(
            serverUrl = prefs[Keys.SERVER_URL] ?: "",
            apiKey = SecretCipher.decrypt(prefs[Keys.API_KEY] ?: ""),
            autoWakeEnabled = prefs[Keys.AUTO_WAKE] ?: true,
            lastSyncSummary = prefs[Keys.LAST_SUMMARY] ?: "",
            lastAskReply = prefs[Keys.LAST_REPLY] ?: "",
            historyLog = prefs[Keys.HISTORY_LOG] ?: ""
        )
    }

    suspend fun get(): AppSettings = settingsFlow.first()

    suspend fun saveConnection(serverUrl: String, apiKey: String, autoWake: Boolean) {
        context.dataStore.edit { prefs ->
            prefs[Keys.SERVER_URL] = serverUrl.trim().trimEnd('/')
            prefs[Keys.API_KEY] = SecretCipher.encrypt(apiKey.trim())
            prefs[Keys.AUTO_WAKE] = autoWake
        }
    }

    suspend fun recordSyncResult(summary: String, askReply: String?, logEntry: String) {
        context.dataStore.edit { prefs ->
            prefs[Keys.LAST_SUMMARY] = summary
            if (!askReply.isNullOrBlank()) {
                prefs[Keys.LAST_REPLY] = askReply
            }
            val existing = prefs[Keys.HISTORY_LOG] ?: ""
            val combined = if (existing.isBlank()) logEntry else "$logEntry\n$existing"
            prefs[Keys.HISTORY_LOG] = combined.lines().take(60).joinToString("\n")
        }
    }
}
