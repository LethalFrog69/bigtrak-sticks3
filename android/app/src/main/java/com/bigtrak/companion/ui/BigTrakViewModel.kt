package com.bigtrak.companion.ui

import android.app.Application
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.bigtrak.companion.data.LocalProgramStore
import com.bigtrak.companion.model.CalibrationState
import com.bigtrak.companion.model.CommandStep
import com.bigtrak.companion.model.ConnectionStatus
import com.bigtrak.companion.model.LogEntry
import com.bigtrak.companion.model.OpCode
import com.bigtrak.companion.model.TelemetryState
import com.bigtrak.companion.model.TransportMode
import com.bigtrak.companion.transport.BleRoverTransport
import com.bigtrak.companion.transport.HttpRoverTransport
import com.bigtrak.companion.transport.RoverTransport
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch

data class BigTrakUiState(
    val transportMode: TransportMode = TransportMode.BLE,
    val connectionStatus: ConnectionStatus = ConnectionStatus.DISCONNECTED,
    val statusMessage: String = "Tap Connect to scan",
    val telemetry: TelemetryState = TelemetryState(),
    val queue: List<CommandStep> = emptyList(),
    val kidMode: Boolean = false,
    val muted: Boolean = false,
    val calibration: CalibrationState = CalibrationState(),
    val savedProgramNames: List<String> = emptyList(),
    val logs: List<LogEntry> = emptyList()
)

class BigTrakViewModel(app: Application) : AndroidViewModel(app) {
    companion object {
        const val ADULT_MAX_STEPS = 32
        const val KID_MAX_STEPS = 6
    }

    private val ble = BleRoverTransport(app.applicationContext, viewModelScope)
    private val http = HttpRoverTransport(viewModelScope)
    private val localPrograms = LocalProgramStore(app.applicationContext)

    private val _ui = MutableStateFlow(
        BigTrakUiState(savedProgramNames = localPrograms.listNames())
    )
    val ui: StateFlow<BigTrakUiState> = _ui

    private var activeTransport: RoverTransport = ble

    init {
        viewModelScope.launch {
            ble.connectionStatus.collect { st ->
                if (_ui.value.transportMode == TransportMode.BLE) {
                    _ui.update { it.copy(connectionStatus = st) }
                }
            }
        }
        viewModelScope.launch {
            ble.statusMessage.collect { msg ->
                if (_ui.value.transportMode == TransportMode.BLE) {
                    _ui.update { it.copy(statusMessage = msg) }
                }
            }
        }
        viewModelScope.launch {
            ble.telemetry.collect { tel ->
                if (_ui.value.transportMode == TransportMode.BLE) {
                    _ui.update { it.copy(telemetry = tel, muted = tel.muted) }
                }
            }
        }

        viewModelScope.launch {
            http.connectionStatus.collect { st ->
                if (_ui.value.transportMode == TransportMode.WIFI) {
                    _ui.update { it.copy(connectionStatus = st) }
                    if (st == ConnectionStatus.CONNECTED) {
                        refreshFromHttp()
                    }
                }
            }
        }
        viewModelScope.launch {
            http.statusMessage.collect { msg ->
                if (_ui.value.transportMode == TransportMode.WIFI) {
                    _ui.update { it.copy(statusMessage = msg) }
                }
            }
        }
        viewModelScope.launch {
            http.telemetry.collect { tel ->
                if (_ui.value.transportMode == TransportMode.WIFI) {
                    _ui.update { it.copy(telemetry = tel, muted = tel.muted) }
                }
            }
        }
    }

    fun selectTransport(mode: TransportMode) {
        if (_ui.value.transportMode == mode) return
        viewModelScope.launch {
            activeTransport.disconnect()
            activeTransport = if (mode == TransportMode.BLE) ble else http
            _ui.update {
                it.copy(
                    transportMode = mode,
                    connectionStatus = ConnectionStatus.DISCONNECTED,
                    statusMessage = if (mode == TransportMode.BLE) "BLE idle" else "Wi-Fi idle",
                    savedProgramNames = if (mode == TransportMode.BLE) localPrograms.listNames() else it.savedProgramNames
                )
            }
        }
    }

    fun toggleConnection() {
        viewModelScope.launch {
            if (_ui.value.connectionStatus == ConnectionStatus.DISCONNECTED) {
                activeTransport.connect()
            } else {
                activeTransport.disconnect()
            }
        }
    }

    fun connectIfDisconnected() {
        if (_ui.value.connectionStatus == ConnectionStatus.DISCONNECTED) {
            viewModelScope.launch { activeTransport.connect() }
        }
    }

    fun pushStep(op: OpCode, param: Int = op.defaultParam, aux: Int = op.defaultAux) {
        val max = if (_ui.value.kidMode) KID_MAX_STEPS else ADULT_MAX_STEPS
        _ui.update { state ->
            if (state.queue.size >= max) state
            else state.copy(queue = state.queue + CommandStep(op.wireName, param, aux))
        }
    }

    fun popLastStep() {
        _ui.update { state ->
            if (state.queue.isEmpty()) state
            else state.copy(queue = state.queue.dropLast(1))
        }
    }

    fun clearQueue() {
        _ui.update { it.copy(queue = emptyList()) }
        viewModelScope.launch { activeTransport.stop() }
    }

    fun runProgram() {
        val prog = _ui.value.queue
        if (prog.isEmpty()) return
        viewModelScope.launch { activeTransport.runProgram(prog) }
    }

    fun stopRover() {
        viewModelScope.launch { activeTransport.stop() }
    }

    fun kidStopOrClear() {
        if (_ui.value.telemetry.running) {
            stopRover()
        } else {
            clearQueue()
        }
    }

    fun toggleKidMode() {
        val entering = !_ui.value.kidMode
        _ui.update { state ->
            val trimmed = if (entering && state.queue.size > KID_MAX_STEPS) {
                state.queue.take(KID_MAX_STEPS)
            } else {
                state.queue
            }
            state.copy(kidMode = entering, queue = trimmed)
        }
        if (entering && !_ui.value.muted) {
            toggleMute()
        }
    }

    fun toggleMute() {
        val next = !_ui.value.muted
        _ui.update { it.copy(muted = next) }
        viewModelScope.launch { activeTransport.setMuted(next) }
    }

    fun recalibrateImu() {
        viewModelScope.launch { activeTransport.recalibrateImu() }
    }

    fun updateCalibrationDraft(cal: CalibrationState) {
        _ui.update { it.copy(calibration = cal) }
    }

    fun saveCalibration(cal: CalibrationState) {
        _ui.update { it.copy(calibration = cal) }
        viewModelScope.launch { activeTransport.saveCalibration(cal) }
    }

    fun saveProgram(name: String) {
        val prog = _ui.value.queue
        if (name.isBlank() || prog.isEmpty()) return
        localPrograms.save(name, prog)
        viewModelScope.launch {
            if (_ui.value.transportMode == TransportMode.WIFI) {
                http.saveProgram(name, prog)
                refreshPrograms()
            } else {
                _ui.update { it.copy(savedProgramNames = localPrograms.listNames()) }
            }
        }
    }

    fun loadProgram(name: String) {
        if (name.isBlank()) return
        viewModelScope.launch {
            val loaded = if (_ui.value.transportMode == TransportMode.WIFI) {
                http.loadProgram(name) ?: localPrograms.load(name)
            } else {
                localPrograms.load(name)
            }
            if (loaded != null) {
                _ui.update { it.copy(queue = loaded.program) }
            }
        }
    }

    fun deleteProgram(name: String) {
        if (name.isBlank()) return
        localPrograms.delete(name)
        viewModelScope.launch {
            if (_ui.value.transportMode == TransportMode.WIFI) {
                http.deleteProgram(name)
                refreshPrograms()
            } else {
                _ui.update { it.copy(savedProgramNames = localPrograms.listNames()) }
            }
        }
    }

    fun refreshLogs() {
        if (_ui.value.transportMode != TransportMode.WIFI) return
        viewModelScope.launch {
            val fetched = http.fetchLogs()
            if (fetched != null) {
                _ui.update { it.copy(logs = fetched) }
            }
        }
    }

    private fun refreshPrograms() {
        viewModelScope.launch {
            val names = if (_ui.value.transportMode == TransportMode.WIFI) {
                http.listPrograms() ?: localPrograms.listNames()
            } else {
                localPrograms.listNames()
            }
            _ui.update { it.copy(savedProgramNames = names) }
        }
    }

    private fun refreshFromHttp() {
        viewModelScope.launch {
            http.loadCalibration()?.let { cal ->
                _ui.update { it.copy(calibration = cal) }
            }
            refreshPrograms()
        }
    }

    override fun onCleared() {
        super.onCleared()
        viewModelScope.launch { activeTransport.disconnect() }
    }
}
