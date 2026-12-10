package com.inkbrain.companion.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import com.inkbrain.companion.data.AppSettings
import com.inkbrain.companion.data.SettingsStore
import com.inkbrain.companion.net.InkBrainApiClient
import com.inkbrain.companion.sync.AutoWakeManager
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@Composable
fun SettingsScreen(
    modifier: Modifier = Modifier,
    settings: AppSettings,
    store: SettingsStore
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var url by remember(settings.serverUrl) { mutableStateOf(settings.serverUrl) }
    var apiKey by remember(settings.apiKey) { mutableStateOf(settings.apiKey) }
    var autoWake by remember(settings.autoWakeEnabled) { mutableStateOf(settings.autoWakeEnabled) }
    var feedback by remember { mutableStateOf("") }

    LaunchedEffect(settings) {
        url = settings.serverUrl
        apiKey = settings.apiKey
        autoWake = settings.autoWakeEnabled
    }

    Column(
        modifier = modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp)
    ) {
        Text("Settings", style = MaterialTheme.typography.headlineMedium)

        OutlinedTextField(
            value = url,
            onValueChange = { url = it },
            label = { Text("InkBrain Backend URL (via Tailscale)") },
            singleLine = true,
            modifier = Modifier.fillMaxWidth()
        )

        OutlinedTextField(
            value = apiKey,
            onValueChange = { apiKey = it },
            label = { Text("X-API-Key") },
            singleLine = true,
            visualTransformation = PasswordVisualTransformation(),
            modifier = Modifier.fillMaxWidth()
        )

        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Column(Modifier.weight(1f)) {
                Text("Auto-Wake on PaperMono BLE", style = MaterialTheme.typography.titleSmall)
                Text(
                    "Automatically start bridge sync when PaperMono enables BLE fallback.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant
                )
            }
            Switch(checked = autoWake, onCheckedChange = { autoWake = it })
        }

        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Button(
                onClick = {
                    scope.launch {
                        store.saveConnection(url, apiKey, autoWake)
                        if (autoWake) {
                            AutoWakeManager.enableAutoWake(context.applicationContext)
                        } else {
                            AutoWakeManager.disableAutoWake(context.applicationContext)
                        }
                        feedback = "Saved."
                    }
                },
                modifier = Modifier.weight(1f)
            ) {
                Text("Save")
            }

            OutlinedButton(
                onClick = {
                    scope.launch {
                        feedback = "Checking /health..."
                        val res = withContext(Dispatchers.IO) {
                            InkBrainApiClient(url, apiKey).checkHealth()
                        }
                        feedback = if (res.isSuccess) {
                            "Backend OK: ${res.getOrNull()}"
                        } else {
                            "Error: ${res.exceptionOrNull()?.message}"
                        }
                    }
                }
            ) {
                Text("Test /health")
            }
        }

        if (feedback.isNotBlank()) {
            Text(feedback, style = MaterialTheme.typography.bodyMedium)
        }
    }
}
