package com.inkbrain.companion.sync

import android.bluetooth.BluetoothDevice
import android.content.Context
import com.inkbrain.companion.ble.InkBrainBleClient
import com.inkbrain.companion.data.SettingsStore
import com.inkbrain.companion.net.InkBrainApiClient
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.time.Instant
import java.time.LocalDateTime
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.TimeZone

class SyncOrchestrator(
    private val context: Context,
    private val settingsStore: SettingsStore
) {
    suspend fun runSync(
        targetDevice: BluetoothDevice? = null,
        onStatus: (String, Float?) -> Unit
    ): Result<String> = withContext(Dispatchers.IO) {
        val settings = settingsStore.get()
        if (settings.serverUrl.isBlank()) {
            return@withContext Result.failure(IllegalStateException("Server URL is not configured"))
        }

        val api = InkBrainApiClient(settings.serverUrl, settings.apiKey)
        val ble = InkBrainBleClient(context)
        val ts = LocalDateTime.now().format(DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm:ss"))

        try {
            onStatus("Checking backend health...", null)
            api.checkHealth().getOrElse {
                error("Backend unreachable (${it.message}). Check Tailscale.")
            }

            val device = targetDevice ?: run {
                onStatus("Scanning for InkBrain-PaperMono...", null)
                ble.scanForDevice(25_000L)
            }

            onStatus("Connecting to PaperMono...", null)
            ble.connect(device) { msg -> onStatus(msg, null) }

            val nowSec = Instant.now().epochSecond
            val tzOffSec = TimeZone.getDefault().getOffset(nowSec * 1000L) / 1000
            val hello = ble.hello(settings.apiKey, nowSec, tzOffSec)
            val mode = hello.optString("mode", "full")

            onStatus("Reading device queue...", null)
            val stateJson = JSONObject(ble.getFile("@state.json").toString(Charsets.UTF_8))

            var uploaded = 0
            var failed = 0
            var askUnreadInc = 0
            var lastSummary = ""
            var askReply = ""
            val stillDirty = mutableSetOf<String>()

            // 1. Upload pending recordings
            val recs = stateJson.optJSONArray("recordings")
            if (recs != null) {
                for (i in 0 until recs.length()) {
                    val item = recs.getJSONObject(i)
                    val path = item.getString("path")
                    val name = item.getString("name")
                    val highlights = item.optString("highlights", "")
                    onStatus("BLE: Recording ${i + 1}/${recs.length()}...", null)
                    ble.sendStatus("BLE: Sending rec ${i + 1}/${recs.length()}...")

                    val wavBytes = ble.getFile(path) { rx, tot ->
                        if (tot > 0) onStatus("Downloading $name (${rx * 100 / tot}%)", rx.toFloat() / tot)
                    }
                    onStatus("Uploading $name to InkBrain...", null)
                    val res = api.uploadRecording(name, highlights, wavBytes)
                    if (res.isSuccess) {
                        ble.deleteFile(path)
                        uploaded++
                        val s = res.getOrNull().orEmpty()
                        if (s.isNotBlank()) lastSummary = s
                    } else {
                        failed++
                    }
                }
            }

            // 2. Upload queued offline ASK_*.wav
            val asks = stateJson.optJSONArray("asks")
            if (asks != null) {
                for (i in 0 until asks.length()) {
                    val item = asks.getJSONObject(i)
                    val path = item.getString("path")
                    onStatus("BLE: Queued ASK ${i + 1}/${asks.length()}...", null)
                    val wavBytes = ble.getFile(path)
                    if (api.uploadAsk(wavBytes).isSuccess) {
                        ble.deleteFile(path)
                        uploaded++
                        askUnreadInc++
                    } else {
                        failed++
                    }
                }
            }

            // 3. Push dirty Vault files
            val dirty = stateJson.optJSONArray("dirty")
            if (dirty != null && dirty.length() > 0) {
                ble.sendStatus("BLE: Pushing Vault edits...")
                for (i in 0 until dirty.length()) {
                    val rel = dirty.getString(i)
                    onStatus("Pushing $rel...", null)
                    val mdBytes = runCatching { ble.getFile("/vault/$rel") }.getOrNull()
                    if (mdBytes != null && api.putVaultFile(rel, mdBytes).isSuccess) {
                        ble.clearDirty(rel)
                    } else {
                        stillDirty.add(rel)
                    }
                }
            }

            // 4. Push queued EDIT_*.json and VPASS_*.json
            val edits = stateJson.optJSONArray("edits")
            if (edits != null) {
                for (i in 0 until edits.length()) {
                    val path = edits.getString(i)
                    val bytes = ble.getFile(path)
                    if (api.postJson("/api/v1/vault/edit", bytes).isSuccess) ble.deleteFile(path)
                }
            }
            val vpass = stateJson.optJSONArray("vpass")
            if (vpass != null) {
                for (i in 0 until vpass.length()) {
                    val path = vpass.getString(i)
                    val bytes = ble.getFile(path)
                    if (api.postJson("/api/v1/voiceprints/assign", bytes).isSuccess) ble.deleteFile(path)
                }
            }

            // 5. Handle live ASK mode
            val askPath = stateJson.optString("ask_path", "")
            if (mode == "ask" && askPath.isNotBlank()) {
                onStatus("Downloading ASK audio...", null)
                ble.sendStatus("BLE: Sending question...")
                val wavBytes = ble.getFile(askPath) { rx, tot ->
                    if (tot > 0) onStatus("ASK audio (${rx * 100 / tot}%)", rx.toFloat() / tot)
                }
                onStatus("Waiting for InkBrain reply...", null)
                val replyRes = api.uploadAsk(wavBytes)
                if (replyRes.isSuccess) {
                    ble.deleteFile(askPath)
                    askReply = replyRes.getOrThrow()
                    if (askReply.toByteArray(Charsets.UTF_8).size > 220) {
                        ble.putFile("@ask_reply.txt", askReply.toByteArray(Charsets.UTF_8))
                    }
                } else {
                    failed++
                }
            }

            // 6. Pull Vault tree
            onStatus("Updating Vault...", null)
            ble.sendStatus("BLE: Updating Vault...")
            val treeRes = api.getVaultTree()
            val vaultOk = treeRes.isSuccess
            if (treeRes.isSuccess) {
                val paths = treeRes.getOrThrow()
                for ((idx, rel) in paths.withIndex()) {
                    if (stillDirty.contains(rel)) continue
                    onStatus("Syncing Vault (${idx + 1}/${paths.size})...", (idx + 1).toFloat() / paths.size.coerceAtLeast(1))
                    val fileBytes = api.getVaultFile(rel).getOrNull() ?: continue
                    ble.putFile("/vault/$rel", fileBytes)
                }
            }

            // 7. Pull reminders
            api.getReminders().onSuccess { remBytes ->
                ble.putFile("/vault/.inkbrain_reminders.json", remBytes)
            }

            val summary = "BLE Sync OK: Sent=$uploaded Err=$failed Vault=${if (vaultOk) "OK" else "ERR"}"
            ble.sendDone(
                ok = failed == 0,
                uploaded = uploaded,
                failed = failed,
                askUnreadInc = askUnreadInc,
                vaultOk = vaultOk,
                summary = lastSummary,
                reply = askReply
            )
            settingsStore.recordSyncResult(summary, askReply.ifBlank { null }, "[$ts] $summary")
            onStatus(summary, 1f)
            Result.success(summary)
        } catch (t: Throwable) {
            val errMsg = t.message ?: t.javaClass.simpleName
            settingsStore.recordSyncResult("Error: $errMsg", null, "[$ts] ERR: $errMsg")
            onStatus("Sync failed: $errMsg", null)
            Result.failure(t)
        } finally {
            ble.close()
        }
    }
}
