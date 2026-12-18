package com.bigtrak.companion.transport

import com.bigtrak.companion.model.BigTrakJson
import com.bigtrak.companion.model.CalibrationState
import com.bigtrak.companion.model.CommandStep
import com.bigtrak.companion.model.ConnectionStatus
import com.bigtrak.companion.model.LogEntry
import com.bigtrak.companion.model.LogsResponse
import com.bigtrak.companion.model.ProgramsListResponse
import com.bigtrak.companion.model.SavedProgram
import com.bigtrak.companion.model.TelemetryState
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import java.net.URLEncoder
import java.util.concurrent.TimeUnit

class HttpRoverTransport(
    private val scope: CoroutineScope,
    private val baseUrl: String = "http://192.168.4.1"
) : RoverTransport {

    private val client = OkHttpClient.Builder()
        .connectTimeout(1500, TimeUnit.MILLISECONDS)
        .readTimeout(1500, TimeUnit.MILLISECONDS)
        .writeTimeout(1500, TimeUnit.MILLISECONDS)
        .build()

    private val jsonMedia = "application/json; charset=utf-8".toMediaType()
    private var pollJob: Job? = null

    private val _connectionStatus = MutableStateFlow(ConnectionStatus.DISCONNECTED)
    override val connectionStatus: StateFlow<ConnectionStatus> = _connectionStatus

    private val _telemetry = MutableStateFlow(TelemetryState())
    override val telemetry: StateFlow<TelemetryState> = _telemetry

    private val _statusMessage = MutableStateFlow("Wi-Fi idle ($baseUrl)")
    override val statusMessage: StateFlow<String> = _statusMessage

    override suspend fun connect() {
        pollJob?.cancel()
        _connectionStatus.value = ConnectionStatus.CONNECTING
        _statusMessage.value = "Polling $baseUrl..."
        pollJob = scope.launch(Dispatchers.IO) {
            while (isActive) {
                val ok = fetchStatus()
                _connectionStatus.value = if (ok) ConnectionStatus.CONNECTED else ConnectionStatus.CONNECTING
                if (ok) {
                    _statusMessage.value = "Wi-Fi connected ($baseUrl)"
                } else {
                    _statusMessage.value = "Waiting for BigTrak-StickS3 AP..."
                }
                delay(250)
            }
        }
    }

    override suspend fun disconnect() {
        pollJob?.cancel()
        pollJob = null
        _connectionStatus.value = ConnectionStatus.DISCONNECTED
        _statusMessage.value = "Wi-Fi disconnected"
    }

    private fun fetchStatus(): Boolean {
        return try {
            val req = Request.Builder().url("$baseUrl/api/status").get().build()
            client.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return false
                val body = res.body?.string() ?: return false
                _telemetry.value = BigTrakJson.codec.decodeFromString(TelemetryState.serializer(), body)
                true
            }
        } catch (_: Exception) {
            false
        }
    }

    private suspend fun postJson(path: String, json: String): Boolean = withContext(Dispatchers.IO) {
        try {
            val req = Request.Builder()
                .url("$baseUrl$path")
                .post(json.toRequestBody(jsonMedia))
                .build()
            client.newCall(req).execute().use { it.isSuccessful }
        } catch (_: Exception) {
            false
        }
    }

    override suspend fun runProgram(program: List<CommandStep>): Boolean =
        postJson("/api/run", BigTrakJson.encodeProgramPayload(program))

    override suspend fun stop(): Boolean =
        postJson("/api/stop", "{}")

    override suspend fun setMuted(muted: Boolean): Boolean =
        postJson("/api/audio", buildJsonObject { put("muted", muted) }.toString())

    override suspend fun recalibrateImu(): Boolean =
        postJson("/api/recal", "{}")

    override suspend fun saveCalibration(cal: CalibrationState): Boolean =
        postJson("/api/calibration", BigTrakJson.codec.encodeToString(CalibrationState.serializer(), cal))

    suspend fun loadCalibration(): CalibrationState? = withContext(Dispatchers.IO) {
        try {
            val req = Request.Builder().url("$baseUrl/api/calibration").get().build()
            client.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return@withContext null
                val body = res.body?.string() ?: return@withContext null
                BigTrakJson.codec.decodeFromString(CalibrationState.serializer(), body)
            }
        } catch (_: Exception) {
            null
        }
    }

    suspend fun listPrograms(): List<String>? = withContext(Dispatchers.IO) {
        try {
            val req = Request.Builder().url("$baseUrl/api/programs").get().build()
            client.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return@withContext null
                val body = res.body?.string() ?: return@withContext null
                BigTrakJson.codec.decodeFromString(ProgramsListResponse.serializer(), body).programs
            }
        } catch (_: Exception) {
            null
        }
    }

    suspend fun loadProgram(name: String): SavedProgram? = withContext(Dispatchers.IO) {
        try {
            val enc = URLEncoder.encode(name, "UTF-8")
            val req = Request.Builder().url("$baseUrl/api/programs?name=$enc").get().build()
            client.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return@withContext null
                val body = res.body?.string() ?: return@withContext null
                BigTrakJson.codec.decodeFromString(SavedProgram.serializer(), body)
            }
        } catch (_: Exception) {
            null
        }
    }

    suspend fun saveProgram(name: String, program: List<CommandStep>): Boolean {
        val payload = BigTrakJson.codec.encodeToString(SavedProgram.serializer(), SavedProgram(name, program))
        return postJson("/api/programs", payload)
    }

    suspend fun deleteProgram(name: String): Boolean = withContext(Dispatchers.IO) {
        try {
            val enc = URLEncoder.encode(name, "UTF-8")
            val req = Request.Builder().url("$baseUrl/api/programs?name=$enc").delete().build()
            client.newCall(req).execute().use { it.isSuccessful }
        } catch (_: Exception) {
            false
        }
    }

    suspend fun fetchLogs(): List<LogEntry>? = withContext(Dispatchers.IO) {
        try {
            val req = Request.Builder().url("$baseUrl/api/logs").get().build()
            client.newCall(req).execute().use { res ->
                if (!res.isSuccessful) return@withContext null
                val body = res.body?.string() ?: return@withContext null
                BigTrakJson.codec.decodeFromString(LogsResponse.serializer(), body).logs
            }
        } catch (_: Exception) {
            null
        }
    }
}
