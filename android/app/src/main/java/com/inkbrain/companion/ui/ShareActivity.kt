package com.inkbrain.companion.ui

import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.OpenableColumns
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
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
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.inkbrain.companion.data.SettingsStore
import com.inkbrain.companion.net.InkBrainApiClient
import com.inkbrain.companion.ui.theme.InkBrainTheme
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.ByteArrayOutputStream

data class SharedPayload(
    val filename: String,
    val mimeType: String,
    val uri: Uri? = null,
    val inlineText: String? = null,
    val sizeBytes: Long? = null
)

class ShareActivity : ComponentActivity() {
    companion object {
        private const val MAX_UPLOAD_BYTES = 60L * 1024L * 1024L
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val payload = extractPayload(intent)
        val store = SettingsStore(applicationContext)

        setContent {
            InkBrainTheme {
                Surface(
                    modifier = Modifier.fillMaxSize(),
                    color = MaterialTheme.colorScheme.background
                ) {
                    ShareScreen(
                        payload = payload,
                        onCancel = { finish() },
                        onSend = { note ->
                            sendPayload(store, payload, note)
                        }
                    )
                }
            }
        }
    }

    @Suppress("DEPRECATION")
    private fun extractPayload(intent: Intent?): SharedPayload? {
        if (intent?.action != Intent.ACTION_SEND) return null
        val mime = intent.type ?: "application/octet-stream"
        val streamUri: Uri? = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            intent.getParcelableExtra(Intent.EXTRA_STREAM, Uri::class.java)
        } else {
            intent.getParcelableExtra(Intent.EXTRA_STREAM)
        }
        if (streamUri != null) {
            val resolvedMime = contentResolver.getType(streamUri) ?: mime
            var name: String? = null
            var size: Long? = null
            contentResolver.query(streamUri, null, null, null, null)?.use { cursor ->
                if (cursor.moveToFirst()) {
                    val nameIdx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                    if (nameIdx >= 0) name = cursor.getString(nameIdx)
                    val sizeIdx = cursor.getColumnIndex(OpenableColumns.SIZE)
                    if (sizeIdx >= 0 && !cursor.isNull(sizeIdx)) size = cursor.getLong(sizeIdx)
                }
            }
            val fallbackExt = when {
                resolvedMime.startsWith("audio/") -> "ogg"
                resolvedMime == "application/pdf" -> "pdf"
                resolvedMime == "image/png" -> "png"
                resolvedMime.startsWith("image/") -> "jpg"
                else -> "bin"
            }
            val safeName = name?.takeIf { it.isNotBlank() } ?: "shared.$fallbackExt"
            return SharedPayload(
                filename = safeName,
                mimeType = resolvedMime,
                uri = streamUri,
                sizeBytes = size
            )
        }
        val text = intent.getStringExtra(Intent.EXTRA_TEXT)
        if (!text.isNullOrBlank()) {
            return SharedPayload(
                filename = "shared_note.txt",
                mimeType = "text/plain",
                inlineText = text,
                sizeBytes = text.toByteArray().size.toLong()
            )
        }
        return null
    }

    private suspend fun sendPayload(
        store: SettingsStore,
        payload: SharedPayload?,
        note: String
    ): Result<String> = withContext(Dispatchers.IO) {
        runCatching {
            requireNotNull(payload) { "Nessun file valido ricevuto" }
            val settings = store.get()
            require(settings.apiKey.isNotBlank()) {
                "Configura prima Server URL e API Key in InkBrain"
            }
            val bytes = if (payload.inlineText != null) {
                payload.inlineText.toByteArray(Charsets.UTF_8)
            } else {
                val uri = requireNotNull(payload.uri)
                contentResolver.openInputStream(uri)?.use { input ->
                    val out = ByteArrayOutputStream()
                    val buf = ByteArray(16 * 1024)
                    var total = 0L
                    while (true) {
                        val n = input.read(buf)
                        if (n <= 0) break
                        total += n
                        if (total > MAX_UPLOAD_BYTES) {
                            error("File troppo grande (limite 60 MB)")
                        }
                        out.write(buf, 0, n)
                    }
                    out.toByteArray()
                } ?: error("Impossibile leggere il file condiviso")
            }
            val api = InkBrainApiClient(settings.serverUrl, settings.apiKey)
            api.uploadSharedFile(payload.filename, payload.mimeType, note, bytes).getOrThrow()
        }
    }
}

@Composable
private fun ShareScreen(
    payload: SharedPayload?,
    onCancel: () -> Unit,
    onSend: suspend (String) -> Result<String>
) {
    val scope = rememberCoroutineScope()
    var note by remember { mutableStateOf("") }
    var sending by remember { mutableStateOf(false) }
    var statusMsg by remember { mutableStateOf<String?>(null) }
    var isSuccess by remember { mutableStateOf(false) }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(20.dp),
        verticalArrangement = Arrangement.Center
    ) {
        Card(modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(20.dp)) {
                Text("Invia a InkBrain", style = MaterialTheme.typography.titleLarge)
                Spacer(Modifier.height(12.dp))

                if (payload == null) {
                    Text(
                        "Contenuto condiviso non supportato.",
                        color = MaterialTheme.colorScheme.error
                    )
                    Spacer(Modifier.height(16.dp))
                    OutlinedButton(onClick = onCancel) { Text("Chiudi") }
                } else {
                    val sizeLabel = payload.sizeBytes?.let { b ->
                        when {
                            b >= 1024 * 1024 -> String.format("%.1f MB", b / (1024.0 * 1024.0))
                            b >= 1024 -> "${b / 1024} KB"
                            else -> "$b B"
                        }
                    } ?: ""
                    Text(
                        text = payload.filename,
                        style = MaterialTheme.typography.titleMedium
                    )
                    Text(
                        text = listOf(payload.mimeType, sizeLabel).filter { it.isNotBlank() }.joinToString(" · "),
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant
                    )

                    Spacer(Modifier.height(14.dp))
                    OutlinedTextField(
                        value = note,
                        onValueChange = { note = it },
                        label = { Text("Nota opzionale (contesto, progetto, scadenza)") },
                        enabled = !sending && !isSuccess,
                        modifier = Modifier.fillMaxWidth(),
                        maxLines = 3
                    )

                    if (statusMsg != null) {
                        Spacer(Modifier.height(12.dp))
                        Text(
                            text = statusMsg!!,
                            color = if (isSuccess) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.error,
                            style = MaterialTheme.typography.bodyMedium
                        )
                    }

                    Spacer(Modifier.height(18.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.End,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        OutlinedButton(
                            onClick = onCancel,
                            enabled = !sending
                        ) {
                            Text(if (isSuccess) "Chiudi" else "Annulla")
                        }
                        if (!isSuccess) {
                            Spacer(Modifier.width(10.dp))
                            Button(
                                enabled = !sending,
                                onClick = {
                                    sending = true
                                    statusMsg = null
                                    scope.launch {
                                        val res = onSend(note.trim())
                                        sending = false
                                        res.onSuccess { msg ->
                                            isSuccess = true
                                            statusMsg = msg
                                        }.onFailure { err ->
                                            statusMsg = err.message ?: "Errore invio"
                                        }
                                    }
                                }
                            ) {
                                if (sending) {
                                    CircularProgressIndicator(
                                        modifier = Modifier.size(18.dp),
                                        strokeWidth = 2.dp
                                    )
                                    Spacer(Modifier.width(8.dp))
                                }
                                Text("Invia")
                            }
                        }
                    }
                }
            }
        }
    }
}
