package com.inkbrain.companion.net

import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONArray
import org.json.JSONObject
import java.net.URLEncoder
import java.nio.charset.StandardCharsets
import java.util.concurrent.TimeUnit


data class DropItem(
    val id: String,
    val title: String,
    val filename: String,
    val mimeType: String,
    val sizeBytes: Long,
    val createdAt: String,
    val note: String
)

class InkBrainApiClient(
    private val baseUrl: String,
    private val apiKey: String
) {
    companion object {
        private val sharedClient: OkHttpClient by lazy {
            OkHttpClient.Builder()
                .connectTimeout(10, TimeUnit.SECONDS)
                .readTimeout(90, TimeUnit.SECONDS)
                .writeTimeout(90, TimeUnit.SECONDS)
                .build()
        }
    }

    private val client: OkHttpClient
        get() = sharedClient

    private val cleanBase = baseUrl.trim().trimEnd('/')

    private fun Request.Builder.withAuth(): Request.Builder = apply {
        if (apiKey.isNotBlank()) header("X-API-Key", apiKey)
    }

    fun checkHealth(): Result<String> = runCatching {
        val req = Request.Builder().url("$cleanBase/health").get().build()
        client.newCall(req).execute().use { resp ->
            val body = resp.body?.string().orEmpty()
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
            body
        }
    }

    fun uploadRecording(filename: String, highlights: String, wavBytes: ByteArray): Result<String> = runCatching {
        val req = Request.Builder()
            .url("$cleanBase/api/v1/recordings")
            .withAuth()
            .header("X-Filename", filename)
            .apply { if (highlights.isNotBlank()) header("X-Highlights", highlights) }
            .post(wavBytes.toRequestBody("audio/wav".toMediaType()))
            .build()
        client.newCall(req).execute().use { resp ->
            val body = resp.body?.string().orEmpty()
            if (!resp.isSuccessful) error("HTTP ${resp.code}: $body")
            val json = runCatching { JSONObject(body) }.getOrNull()
            json?.optString("summary", "") ?: ""
        }
    }

    fun uploadAsk(wavBytes: ByteArray): Result<String> = runCatching {
        val req = Request.Builder()
            .url("$cleanBase/api/v1/ask")
            .withAuth()
            .post(wavBytes.toRequestBody("audio/wav".toMediaType()))
            .build()
        client.newCall(req).execute().use { resp ->
            val body = resp.body?.string().orEmpty()
            if (!resp.isSuccessful) error("HTTP ${resp.code}: $body")
            val json = runCatching { JSONObject(body) }.getOrNull()
            json?.optString("reply", "Done.") ?: "Done."
        }
    }

    fun putVaultFile(relPath: String, content: ByteArray): Result<Unit> = runCatching {
        val enc = URLEncoder.encode(relPath, StandardCharsets.UTF_8.name()).replace("+", "%20")
        val req = Request.Builder()
            .url("$cleanBase/api/v1/vault/file?path=$enc")
            .withAuth()
            .put(content.toRequestBody("text/markdown; charset=utf-8".toMediaType()))
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
        }
    }

    fun postJson(endpoint: String, jsonBytes: ByteArray): Result<Unit> = runCatching {
        val req = Request.Builder()
            .url("$cleanBase$endpoint")
            .withAuth()
            .post(jsonBytes.toRequestBody("application/json; charset=utf-8".toMediaType()))
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
        }
    }

    fun getVaultTree(): Result<List<String>> = runCatching {
        val req = Request.Builder()
            .url("$cleanBase/api/v1/vault/tree")
            .withAuth()
            .get()
            .build()
        client.newCall(req).execute().use { resp ->
            val body = resp.body?.string().orEmpty()
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
            val arr = JSONArray(body)
            buildList {
                for (i in 0 until arr.length()) {
                    val p = arr.getJSONObject(i).optString("path", "")
                    if (p.isNotBlank() && !p.contains("..")) add(p)
                }
            }
        }
    }

    fun getVaultFile(relPath: String): Result<ByteArray> = runCatching {
        val enc = URLEncoder.encode(relPath, StandardCharsets.UTF_8.name()).replace("+", "%20")
        val req = Request.Builder()
            .url("$cleanBase/api/v1/vault/file?path=$enc")
            .withAuth()
            .get()
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
            resp.body?.bytes() ?: ByteArray(0)
        }
    }

    fun getReminders(): Result<ByteArray> = runCatching {
        val req = Request.Builder()
            .url("$cleanBase/api/v1/reminders")
            .withAuth()
            .get()
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
            resp.body?.bytes() ?: "[]".toByteArray()
        }
    }

    fun uploadSharedFile(
        filename: String,
        mimeType: String,
        note: String,
        bytes: ByteArray
    ): Result<String> = runCatching {
        val media = runCatching { mimeType.toMediaType() }
            .getOrElse { "application/octet-stream".toMediaType() }
        val req = Request.Builder()
            .url("$cleanBase/api/v1/ingest/file")
            .withAuth()
            .header("X-Filename", filename)
            .apply { if (note.isNotBlank()) header("X-Note", note) }
            .post(bytes.toRequestBody(media))
            .build()
        client.newCall(req).execute().use { resp ->
            val body = resp.body?.string().orEmpty()
            if (!resp.isSuccessful) error("HTTP ${resp.code}: $body")
            val json = runCatching { JSONObject(body) }.getOrNull()
            val kind = json?.optString("kind", "file") ?: "file"
            val stored = json?.optString("filename", filename) ?: filename
            "Inviato in coda ($kind): $stored"
        }
    }

    fun listDrops(): Result<List<DropItem>> = runCatching {
        val req = Request.Builder()
            .url("$cleanBase/api/v1/drops")
            .withAuth()
            .get()
            .build()
        client.newCall(req).execute().use { resp ->
            val body = resp.body?.string().orEmpty()
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
            val arr = JSONArray(body)
            buildList {
                for (i in 0 until arr.length()) {
                    val o = arr.getJSONObject(i)
                    add(
                        DropItem(
                            id = o.optString("id", ""),
                            title = o.optString("title", ""),
                            filename = o.optString("filename", "document.bin"),
                            mimeType = o.optString("mime_type", "application/octet-stream"),
                            sizeBytes = o.optLong("size_bytes", 0L),
                            createdAt = o.optString("created_at", ""),
                            note = o.optString("note", "")
                        )
                    )
                }
            }
        }
    }

    fun downloadDrop(id: String): Result<ByteArray> = runCatching {
        val req = Request.Builder()
            .url("$cleanBase/api/v1/drops/$id/download")
            .withAuth()
            .get()
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
            resp.body?.bytes() ?: ByteArray(0)
        }
    }

    fun deleteDrop(id: String): Result<Unit> = runCatching {
        val req = Request.Builder()
            .url("$cleanBase/api/v1/drops/$id")
            .withAuth()
            .delete()
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) error("HTTP ${resp.code}")
        }
    }
}
