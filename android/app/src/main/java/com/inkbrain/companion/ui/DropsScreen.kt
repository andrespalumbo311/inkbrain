package com.inkbrain.companion.ui

import android.content.ActivityNotFoundException
import android.content.Intent
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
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
import androidx.compose.ui.unit.dp
import androidx.core.content.FileProvider
import com.inkbrain.companion.data.AppSettings
import com.inkbrain.companion.net.DropItem
import com.inkbrain.companion.net.InkBrainApiClient
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

@Composable
fun DropsScreen(
    modifier: Modifier = Modifier,
    settings: AppSettings
) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var items by remember { mutableStateOf<List<DropItem>>(emptyList()) }
    var loading by remember { mutableStateOf(false) }
    var busyId by remember { mutableStateOf<String?>(null) }
    var feedback by remember { mutableStateOf<String?>(null) }

    fun refresh() {
        if (settings.serverUrl.isBlank() || settings.apiKey.isBlank()) {
            feedback = "Configure Server URL and API Key in Settings first."
            return
        }
        loading = true
        feedback = null
        scope.launch {
            val res = withContext(Dispatchers.IO) {
                InkBrainApiClient(settings.serverUrl, settings.apiKey).listDrops()
            }
            loading = false
            res.onSuccess { list ->
                items = list
            }.onFailure { err ->
                feedback = err.message ?: "Failed to load files"
            }
        }
    }

    LaunchedEffect(settings.serverUrl, settings.apiKey) {
        if (settings.serverUrl.isNotBlank() && settings.apiKey.isNotBlank()) {
            refresh()
        }
    }

    Column(
        modifier = modifier
            .fillMaxSize()
            .padding(16.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text("Agent Files", style = MaterialTheme.typography.headlineSmall)
            IconButton(onClick = { refresh() }, enabled = !loading) {
                Icon(Icons.Default.Refresh, contentDescription = "Refresh")
            }
        }

        if (feedback != null) {
            Spacer(Modifier.height(6.dp))
            Text(
                text = feedback!!,
                color = MaterialTheme.colorScheme.error,
                style = MaterialTheme.typography.bodySmall
            )
        }

        Spacer(Modifier.height(10.dp))

        if (loading && items.isEmpty()) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(top = 24.dp),
                horizontalArrangement = Arrangement.Center
            ) {
                CircularProgressIndicator()
            }
        } else if (items.isEmpty()) {
            Text(
                text = "No files ready for download yet. Ask InkBrain to send a document to your phone and it will appear here.",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant
            )
        } else {
            LazyColumn(
                verticalArrangement = Arrangement.spacedBy(10.dp),
                modifier = Modifier.fillMaxSize()
            ) {
                items(items, key = { it.id }) { item ->
                    Card(modifier = Modifier.fillMaxWidth()) {
                        Column(modifier = Modifier.padding(14.dp)) {
                            Text(item.title, style = MaterialTheme.typography.titleMedium)
                            val sizeLabel = when {
                                item.sizeBytes >= 1024 * 1024 ->
                                    String.format("%.1f MB", item.sizeBytes / (1024.0 * 1024.0))
                                item.sizeBytes >= 1024 -> "${item.sizeBytes / 1024} KB"
                                else -> "${item.sizeBytes} B"
                            }
                            Text(
                                text = listOf(item.filename, sizeLabel, item.createdAt)
                                    .filter { it.isNotBlank() }
                                    .joinToString(" · "),
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant
                            )
                            if (item.note.isNotBlank()) {
                                Spacer(Modifier.height(4.dp))
                                Text(item.note, style = MaterialTheme.typography.bodySmall)
                            }
                            Spacer(Modifier.height(10.dp))
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.End,
                                verticalAlignment = Alignment.CenterVertically
                            ) {
                                IconButton(
                                    enabled = busyId == null,
                                    onClick = {
                                        busyId = item.id
                                        feedback = null
                                        scope.launch {
                                            val res = withContext(Dispatchers.IO) {
                                                InkBrainApiClient(settings.serverUrl, settings.apiKey)
                                                    .deleteDrop(item.id)
                                            }
                                            busyId = null
                                            res.onSuccess {
                                                items = items.filterNot { it.id == item.id }
                                            }.onFailure { err ->
                                                feedback = err.message ?: "Delete failed"
                                            }
                                        }
                                    }
                                ) {
                                    Icon(Icons.Default.Delete, contentDescription = "Delete")
                                }
                                Spacer(Modifier.width(6.dp))
                                Button(
                                    enabled = busyId == null,
                                    onClick = {
                                        busyId = item.id
                                        feedback = null
                                        scope.launch {
                                            val dl = withContext(Dispatchers.IO) {
                                                runCatching {
                                                    val bytes = InkBrainApiClient(
                                                        settings.serverUrl,
                                                        settings.apiKey
                                                    ).downloadDrop(item.id).getOrThrow()
                                                    val dir = File(context.cacheDir, "drops").apply { mkdirs() }
                                                    val safe = item.filename.replace(Regex("[^A-Za-z0-9._-]"), "_")
                                                        .ifBlank { "document.bin" }
                                                    val outFile = File(dir, safe)
                                                    outFile.writeBytes(bytes)
                                                    outFile
                                                }
                                            }
                                            busyId = null
                                            dl.onSuccess { file ->
                                                val uri = FileProvider.getUriForFile(
                                                    context,
                                                    "${context.packageName}.fileprovider",
                                                    file
                                                )
                                                val intent = Intent(Intent.ACTION_VIEW).apply {
                                                    setDataAndType(uri, item.mimeType.ifBlank { "*/*" })
                                                    addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                                                }
                                                try {
                                                    context.startActivity(Intent.createChooser(intent, item.title))
                                                } catch (_: ActivityNotFoundException) {
                                                    feedback = "Saved to cache (${file.name}), no app installed to open ${item.mimeType}"
                                                }
                                            }.onFailure { err ->
                                                feedback = err.message ?: "Download failed"
                                            }
                                        }
                                    }
                                ) {
                                    if (busyId == item.id) {
                                        CircularProgressIndicator(
                                            modifier = Modifier.size(16.dp),
                                            strokeWidth = 2.dp
                                        )
                                        Spacer(Modifier.width(8.dp))
                                    } else {
                                        Icon(
                                            Icons.Default.Download,
                                            contentDescription = null,
                                            modifier = Modifier.size(18.dp)
                                        )
                                        Spacer(Modifier.width(6.dp))
                                    }
                                    Text("Open")
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
