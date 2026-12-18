package com.bigtrak.companion.model

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put

enum class OpCode(
    val wireName: String,
    val shortLabel: String,
    val defaultParam: Int = 1,
    val defaultAux: Int = 0
) {
    FWD("FWD", "FWD", 1),
    REV("REV", "REV", 1),
    STRAFE_L("STRAFE_L", "STR L", 1),
    STRAFE_R("STRAFE_R", "STR R", 1),
    TURN_L("TURN_L", "L", 90),
    TURN_R("TURN_R", "R", 90),
    PAUSE("PAUSE", "WAIT", 10),
    FIRE("FIRE", "FIRE", 2),
    REPEAT("REPEAT", "RPT", 2, 2),
    GRIP_OPEN("GRIP_OPEN", "OPEN", 0),
    GRIP_CLOSE("GRIP_CLOSE", "GRAB", 0),
    NOP("NOP", "NOP", 0);

    companion object {
        fun fromWire(raw: String?): OpCode =
            entries.firstOrNull { it.wireName == raw } ?: NOP
    }
}

@Serializable
data class CommandStep(
    val op: String,
    val param: Int = 0,
    val aux: Int = 0
) {
    val opCode: OpCode get() = OpCode.fromWire(op)

    fun displayChip(index: Int): String = "${index + 1}:$op($param)"
}

@Serializable
data class TelemetryState(
    val running: Boolean = false,
    val step: Int = 0,
    val length: Int = 0,
    val op: String = "NOP",
    val param: Int = 0,
    @SerialName("next_op") val nextOp: String = "NOP",
    @SerialName("next_param") val nextParam: Int = 0,
    @SerialName("heading_deg") val headingDeg: Float = 0f,
    @SerialName("gyro_z_dps") val gyroZDps: Float = 0f,
    @SerialName("is_turn") val isTurn: Boolean = false,
    @SerialName("target_deg") val targetDeg: Float = 0f,
    @SerialName("rem_deg") val remDeg: Float = 0f,
    @SerialName("rem_units") val remUnits: Float = 0f,
    @SerialName("uptime_ms") val uptimeMs: Long = 0L,
    @SerialName("batt_pct") val battPct: Int = -1,
    @SerialName("batt_mv") val battMv: Int = 0,
    @SerialName("vbus_mv") val vbusMv: Int = 0,
    val charging: Boolean = false,
    @SerialName("ext_power") val extPower: Boolean = false,
    val muted: Boolean = false,
    val estop: Boolean = false
)

@Serializable
data class CalibrationState(
    @SerialName("ms_per_unit") val msPerUnit: Int = 450,
    @SerialName("cruise_speed") val cruiseSpeed: Int = 45,
    @SerialName("max_turn_speed") val maxTurnSpeed: Int = 48,
    @SerialName("kp_turn") val kpTurn: Float = 1.8f,
    @SerialName("kd_turn") val kdTurn: Float = 0.18f,
    @SerialName("deadband_pwm") val deadbandPwm: Int = 18,
    @SerialName("gripper_open_deg") val gripperOpenDeg: Int = 10,
    @SerialName("gripper_close_deg") val gripperCloseDeg: Int = 90
)

@Serializable
data class SavedProgram(
    val name: String,
    val program: List<CommandStep>
)

@Serializable
data class ProgramsListResponse(
    val programs: List<String> = emptyList()
)

@Serializable
data class LogEntry(
    val ms: Long = 0L,
    val msg: String = ""
)

@Serializable
data class LogsResponse(
    val logs: List<LogEntry> = emptyList()
)

enum class TransportMode { BLE, WIFI }

enum class ConnectionStatus { DISCONNECTED, CONNECTING, CONNECTED }

object BigTrakJson {
    val codec = Json {
        ignoreUnknownKeys = true
        encodeDefaults = true
    }

    fun encodeProgramPayload(program: List<CommandStep>): String =
        buildJsonObject {
            put(
                "program",
                JsonArray(
                    program.map { step ->
                        buildJsonObject {
                            put("op", step.op)
                            put("param", step.param)
                            put("aux", step.aux)
                        }
                    }
                )
            )
        }.toString()

    fun encodeBleRun(program: List<CommandStep>): String =
        buildJsonObject {
            put("cmd", "run")
            put(
                "program",
                JsonArray(
                    program.map { step ->
                        buildJsonObject {
                            put("op", step.op)
                            put("param", step.param)
                            put("aux", step.aux)
                        }
                    }
                )
            )
        }.toString()

    fun encodeBleSimple(cmd: String): String =
        buildJsonObject { put("cmd", cmd) }.toString()

    fun encodeBleAudio(muted: Boolean): String =
        buildJsonObject {
            put("cmd", "audio")
            put("muted", JsonPrimitive(muted))
        }.toString()

    fun encodeBleCal(cal: CalibrationState): String =
        buildJsonObject {
            put("cmd", "cal")
            put("ms_per_unit", cal.msPerUnit)
            put("cruise_speed", cal.cruiseSpeed)
            put("max_turn_speed", cal.maxTurnSpeed)
            put("kp_turn", cal.kpTurn)
            put("kd_turn", cal.kdTurn)
            put("deadband_pwm", cal.deadbandPwm)
            put("gripper_open_deg", cal.gripperOpenDeg)
            put("gripper_close_deg", cal.gripperCloseDeg)
        }.toString()
}
