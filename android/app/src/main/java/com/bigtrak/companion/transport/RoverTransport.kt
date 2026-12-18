package com.bigtrak.companion.transport

import com.bigtrak.companion.model.CalibrationState
import com.bigtrak.companion.model.CommandStep
import com.bigtrak.companion.model.ConnectionStatus
import com.bigtrak.companion.model.TelemetryState
import kotlinx.coroutines.flow.StateFlow

interface RoverTransport {
    val connectionStatus: StateFlow<ConnectionStatus>
    val telemetry: StateFlow<TelemetryState>
    val statusMessage: StateFlow<String>

    suspend fun connect()
    suspend fun disconnect()

    suspend fun runProgram(program: List<CommandStep>): Boolean
    suspend fun stop(): Boolean
    suspend fun setMuted(muted: Boolean): Boolean
    suspend fun recalibrateImu(): Boolean
    suspend fun saveCalibration(cal: CalibrationState): Boolean
}
