package com.bigtrak.companion

import com.bigtrak.companion.model.BigTrakJson
import com.bigtrak.companion.model.CalibrationState
import com.bigtrak.companion.model.CommandStep
import com.bigtrak.companion.model.OpCode
import com.bigtrak.companion.model.TelemetryState
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class BigTrakModelsTest {
    @Test
    fun opCodeWireRoundtripIncludesStrafe() {
        assertEquals(OpCode.STRAFE_L, OpCode.fromWire("STRAFE_L"))
        assertEquals(OpCode.STRAFE_R, OpCode.fromWire("STRAFE_R"))
        assertEquals(OpCode.NOP, OpCode.fromWire("UNKNOWN"))
    }

    @Test
    fun telemetryParsesBatteryNextOpAndMuted() {
        val raw = """
            {
              "running": true,
              "step": 1,
              "length": 4,
              "op": "STRAFE_L",
              "param": 1,
              "next_op": "TURN_R",
              "next_param": 90,
              "heading_deg": 12.5,
              "batt_pct": 88,
              "batt_mv": 4110,
              "charging": true,
              "muted": false,
              "estop": false
            }
        """.trimIndent()
        val tel = BigTrakJson.codec.decodeFromString(TelemetryState.serializer(), raw)
        assertTrue(tel.running)
        assertEquals("STRAFE_L", tel.op)
        assertEquals("TURN_R", tel.nextOp)
        assertEquals(90, tel.nextParam)
        assertEquals(88, tel.battPct)
        assertEquals(4110, tel.battMv)
        assertTrue(tel.charging)
    }

    @Test
    fun bleRunAndCalPayloadsContainExpectedFields() {
        val steps = listOf(CommandStep("FWD", 1), CommandStep("STRAFE_R", 1))
        val runJson = BigTrakJson.encodeBleRun(steps)
        assertTrue(runJson.contains("\"cmd\":\"run\""))
        assertTrue(runJson.contains("\"op\":\"STRAFE_R\""))

        val calJson = BigTrakJson.encodeBleCal(CalibrationState(msPerUnit = 450))
        assertTrue(calJson.contains("\"cmd\":\"cal\""))
        assertTrue(calJson.contains("\"ms_per_unit\":450"))
    }
}
