package com.bigtrak.companion.ui.screens

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.automirrored.filled.ArrowForward
import androidx.compose.material.icons.automirrored.filled.RotateLeft
import androidx.compose.material.icons.automirrored.filled.RotateRight
import androidx.compose.material.icons.filled.ArrowDownward
import androidx.compose.material.icons.filled.ArrowUpward
import androidx.compose.material.icons.filled.CloseFullscreen
import androidx.compose.material.icons.filled.OpenInFull
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Stop
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.FilterChipDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.bigtrak.companion.model.CalibrationState
import com.bigtrak.companion.model.CommandStep
import com.bigtrak.companion.model.ConnectionStatus
import com.bigtrak.companion.model.OpCode
import com.bigtrak.companion.model.TransportMode
import com.bigtrak.companion.ui.BigTrakUiState
import com.bigtrak.companion.ui.BigTrakViewModel
import com.bigtrak.companion.ui.components.BatteryBadge
import com.bigtrak.companion.ui.components.CompassDial
import com.bigtrak.companion.ui.theme.BigTrakAmber
import com.bigtrak.companion.ui.theme.BigTrakBg
import com.bigtrak.companion.ui.theme.BigTrakBlue
import com.bigtrak.companion.ui.theme.BigTrakGreen
import com.bigtrak.companion.ui.theme.BigTrakKey
import com.bigtrak.companion.ui.theme.BigTrakLedBg
import com.bigtrak.companion.ui.theme.BigTrakLedFg
import com.bigtrak.companion.ui.theme.BigTrakPanel
import com.bigtrak.companion.ui.theme.BigTrakRed
import com.bigtrak.companion.ui.theme.KidContainer

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun BigTrakScreen(
    vm: BigTrakViewModel,
    onRequestBlePermissions: () -> Boolean
) {
    val state by vm.ui.collectAsState()
    val haptics = LocalHapticFeedback.current
    var showSheet by remember { mutableStateOf(false) }

    Scaffold(containerColor = BigTrakBg) { padding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(padding)
                .padding(12.dp)
        ) {
            TopControlBar(
                state = state,
                onToggleTransport = { mode ->
                    vm.selectTransport(mode)
                },
                onConnectClick = {
                    if (state.transportMode == TransportMode.BLE && !onRequestBlePermissions()) {
                        return@TopControlBar
                    }
                    vm.toggleConnection()
                },
                onToggleKidMode = {
                    haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    vm.toggleKidMode()
                },
                onToggleMute = {
                    haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    vm.toggleMute()
                },
                onOpenSheet = { showSheet = true }
            )

            Spacer(Modifier.height(10.dp))

            if (state.kidMode) {
                KidModeDeck(
                    state = state,
                    onPush = { op, param ->
                        haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        vm.pushStep(op, param)
                    },
                    onGo = {
                        haptics.performHapticFeedback(HapticFeedbackType.LongPress)
                        vm.runProgram()
                    },
                    onStop = {
                        haptics.performHapticFeedback(HapticFeedbackType.LongPress)
                        vm.kidStopOrClear()
                    }
                )
            } else {
                BoxWithConstraints(modifier = Modifier.fillMaxSize()) {
                    val isTablet = maxWidth >= 700.dp
                    if (isTablet) {
                        Row(
                            modifier = Modifier.fillMaxSize(),
                            horizontalArrangement = Arrangement.spacedBy(12.dp)
                        ) {
                            Column(
                                modifier = Modifier
                                    .weight(1.1f)
                                    .verticalScroll(rememberScrollState())
                            ) {
                                AdultKeypadPane(state = state, vm = vm)
                            }
                            Column(
                                modifier = Modifier
                                    .weight(0.9f)
                                    .verticalScroll(rememberScrollState())
                            ) {
                                TelemetryAndToolsPane(state = state, vm = vm)
                            }
                        }
                    } else {
                        Column(
                            modifier = Modifier
                                .fillMaxSize()
                                .verticalScroll(rememberScrollState())
                        ) {
                            AdultKeypadPane(state = state, vm = vm)
                            Spacer(Modifier.height(10.dp))
                            OutlinedButton(
                                onClick = { showSheet = true },
                                colors = ButtonDefaults.outlinedButtonColors(contentColor = Color(0xFFE8ECF1)),
                                border = BorderStroke(1.dp, Color(0xFF475060)),
                                modifier = Modifier.fillMaxWidth()
                            ) {
                                Icon(Icons.Default.Settings, contentDescription = null, modifier = Modifier.size(18.dp))
                                Spacer(Modifier.width(8.dp))
                                Text("Compass, Saved Programs & Tuning")
                            }
                        }
                    }
                }
            }
        }
    }

    if (showSheet && !state.kidMode) {
        ModalBottomSheet(
            onDismissRequest = { showSheet = false },
            containerColor = BigTrakPanel
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 16.dp, vertical = 8.dp)
            ) {
                TelemetryAndToolsPane(state = state, vm = vm)
                Spacer(Modifier.height(24.dp))
            }
        }
    }
}

@Composable
private fun TopControlBar(
    state: BigTrakUiState,
    onToggleTransport: (TransportMode) -> Unit,
    onConnectClick: () -> Unit,
    onToggleKidMode: () -> Unit,
    onToggleMute: () -> Unit,
    onOpenSheet: () -> Unit
) {
    Surface(
        color = BigTrakPanel,
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier
            .fillMaxWidth()
            .border(1.dp, Color(0xFF303742), RoundedCornerShape(12.dp))
    ) {
        Column(modifier = Modifier.padding(10.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Row(
                    modifier = Modifier.weight(1f),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    val dotColor = when (state.connectionStatus) {
                        ConnectionStatus.CONNECTED -> BigTrakGreen
                        ConnectionStatus.CONNECTING -> BigTrakAmber
                        ConnectionStatus.DISCONNECTED -> BigTrakRed
                    }
                    Box(
                        modifier = Modifier
                            .size(10.dp)
                            .clip(CircleShape)
                            .background(dotColor)
                    )
                    Text(
                        text = state.statusMessage,
                        fontSize = 12.sp,
                        color = Color(0xFFE2E8F0),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                }

                Spacer(Modifier.width(8.dp))

                BatteryBadge(
                    pct = state.telemetry.battPct,
                    mv = state.telemetry.battMv,
                    charging = state.telemetry.charging,
                    kidMode = state.kidMode
                )
            }

            Spacer(Modifier.height(8.dp))

            val chipColors = FilterChipDefaults.filterChipColors(
                selectedContainerColor = BigTrakBlue,
                selectedLabelColor = Color.White,
                labelColor = Color(0xFFCBD5E1)
            )

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                if (!state.kidMode) {
                    FilterChip(
                        selected = state.transportMode == TransportMode.BLE,
                        onClick = { onToggleTransport(TransportMode.BLE) },
                        colors = chipColors,
                        label = { Text("BLE", fontSize = 11.sp) }
                    )
                    FilterChip(
                        selected = state.transportMode == TransportMode.WIFI,
                        onClick = { onToggleTransport(TransportMode.WIFI) },
                        colors = chipColors,
                        label = { Text("Wi-Fi", fontSize = 11.sp) }
                    )
                }

                Button(
                    onClick = onConnectClick,
                    contentPadding = PaddingValues(horizontal = 10.dp, vertical = 4.dp),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = if (state.connectionStatus == ConnectionStatus.CONNECTED) BigTrakGreen else BigTrakBlue,
                        contentColor = Color.White
                    ),
                    modifier = Modifier.height(34.dp)
                ) {
                    Text(
                        text = when (state.connectionStatus) {
                            ConnectionStatus.CONNECTED -> "Connected"
                            ConnectionStatus.CONNECTING -> "Connecting"
                            ConnectionStatus.DISCONNECTED -> "Connect"
                        },
                        fontSize = 11.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }

                Spacer(Modifier.weight(1f))

                FilterChip(
                    selected = state.kidMode,
                    onClick = onToggleKidMode,
                    colors = chipColors,
                    label = { Text(if (state.kidMode) "Kid: ON" else "Kid", fontSize = 11.sp) }
                )
                FilterChip(
                    selected = state.muted,
                    onClick = onToggleMute,
                    colors = chipColors,
                    label = { Text(if (state.muted) "Mute" else "Sound", fontSize = 11.sp) }
                )
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun AdultKeypadPane(state: BigTrakUiState, vm: BigTrakViewModel) {
    val haptics = LocalHapticFeedback.current
    val tel = state.telemetry

    // LED telemetry bar
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .background(BigTrakLedBg, RoundedCornerShape(8.dp))
            .border(2.dp, Color(0xFF17271D), RoundedCornerShape(8.dp))
            .padding(10.dp)
    ) {
        val statusText = if (tel.running && tel.length > 0) {
            val rem = if (tel.isTurn) {
                "REM ${"%.1f".format(tel.remDeg)}°"
            } else if (tel.remUnits > 0f) {
                "REM ${"%.2f".format(tel.remUnits)} len"
            } else ""
            "HDG ${"%+.1f".format(tel.headingDeg)}° | STEP ${tel.step + 1}/${tel.length} ${tel.op}(${tel.param}) $rem"
        } else {
            val badge = if (tel.estop) " [E-STOP]" else ""
            "HDG ${"%+.1f".format(tel.headingDeg)}°$badge | READY"
        }
        Text(
            text = statusText,
            color = BigTrakLedFg,
            fontFamily = FontFamily.Monospace,
            fontSize = 12.sp
        )
    }

    Spacer(Modifier.height(8.dp))

    // Step chips
    if (state.queue.isNotEmpty()) {
        FlowRow(
            horizontalArrangement = Arrangement.spacedBy(4.dp),
            verticalArrangement = Arrangement.spacedBy(4.dp),
            modifier = Modifier.fillMaxWidth()
        ) {
            state.queue.forEachIndexed { idx, step ->
                val active = tel.running && idx == tel.step
                Box(
                    modifier = Modifier
                        .background(
                            if (active) BigTrakGreen else Color(0xFF1B1F24),
                            RoundedCornerShape(6.dp)
                        )
                        .border(1.dp, Color(0xFF2E343D), RoundedCornerShape(6.dp))
                        .padding(horizontal = 6.dp, vertical = 4.dp)
                ) {
                    Text(
                        text = step.displayChip(idx),
                        color = if (active) Color(0xFF0B140E) else Color(0xFF8FE8B3),
                        fontSize = 11.sp,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = if (active) FontWeight.Bold else FontWeight.Normal
                    )
                }
            }
        }
        Spacer(Modifier.height(8.dp))
    }

    // 5x3 Keypad
    val rows = listOf(
        listOf(
            Triple("↺ L45°", OpCode.TURN_L, 45 to 0),
            Triple("▲ FWD 1", OpCode.FWD, 1 to 0),
            Triple("↻ R45°", OpCode.TURN_R, 45 to 0)
        ),
        listOf(
            Triple("↺ L90°", OpCode.TURN_L, 90 to 0),
            Triple("WAIT 1s", OpCode.PAUSE, 10 to 0),
            Triple("↻ R90°", OpCode.TURN_R, 90 to 0)
        ),
        listOf(
            Triple("OPEN", OpCode.GRIP_OPEN, 0 to 0),
            Triple("▼ REV 1", OpCode.REV, 1 to 0),
            Triple("GRAB", OpCode.GRIP_CLOSE, 0 to 0)
        ),
        listOf(
            Triple("◀ STR L", OpCode.STRAFE_L, 1 to 0),
            Triple("⟲ 180°", OpCode.TURN_R, 180 to 0),
            Triple("STR R ▶", OpCode.STRAFE_R, 1 to 0)
        ),
        listOf(
            Triple("✦ FIRE 2", OpCode.FIRE, 2 to 0),
            Triple("RPT 2x2", OpCode.REPEAT, 2 to 2),
            Triple("RPT 4x2", OpCode.REPEAT, 4 to 2)
        )
    )

    rows.forEach { row ->
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(bottom = 8.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            row.forEach { (label, op, args) ->
                Button(
                    onClick = {
                        haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                        vm.pushStep(op, args.first, args.second)
                    },
                    shape = RoundedCornerShape(10.dp),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = if (op == OpCode.FIRE) BigTrakBlue else BigTrakKey,
                        contentColor = Color.White
                    ),
                    border = if (op == OpCode.FIRE) null else BorderStroke(1.dp, Color(0xFF475060)),
                    contentPadding = PaddingValues(vertical = 14.dp, horizontal = 4.dp),
                    modifier = Modifier.weight(1f)
                ) {
                    Text(label, fontSize = 14.sp, fontWeight = FontWeight.Bold, maxLines = 1)
                }
            }
        }
    }

    // DEL / CLR / STOP / GO
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        Button(
            onClick = {
                haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                vm.popLastStep()
            },
            colors = ButtonDefaults.buttonColors(containerColor = BigTrakAmber, contentColor = Color.White),
            shape = RoundedCornerShape(10.dp),
            modifier = Modifier.weight(1f)
        ) { Text("DEL", fontWeight = FontWeight.Bold) }

        Button(
            onClick = {
                haptics.performHapticFeedback(HapticFeedbackType.LongPress)
                vm.clearQueue()
            },
            colors = ButtonDefaults.buttonColors(containerColor = BigTrakKey, contentColor = Color.White),
            border = BorderStroke(1.dp, Color(0xFF475060)),
            shape = RoundedCornerShape(10.dp),
            modifier = Modifier.weight(1f)
        ) { Text("CLR", fontWeight = FontWeight.Bold) }

        Button(
            onClick = {
                haptics.performHapticFeedback(HapticFeedbackType.LongPress)
                vm.stopRover()
            },
            colors = ButtonDefaults.buttonColors(containerColor = BigTrakRed, contentColor = Color.White),
            shape = RoundedCornerShape(10.dp),
            modifier = Modifier.weight(1f)
        ) { Text("STOP", fontWeight = FontWeight.Bold) }

        Button(
            onClick = {
                haptics.performHapticFeedback(HapticFeedbackType.LongPress)
                vm.runProgram()
            },
            colors = ButtonDefaults.buttonColors(containerColor = BigTrakGreen, contentColor = Color.White),
            shape = RoundedCornerShape(10.dp),
            modifier = Modifier.weight(1.35f)
        ) { Text("▶ GO", fontWeight = FontWeight.Bold) }
    }
}

@Composable
private fun TelemetryAndToolsPane(state: BigTrakUiState, vm: BigTrakViewModel) {
    var progName by remember { mutableStateOf("") }
    var selectedName by remember { mutableStateOf("") }
    var cal by remember(state.calibration) { mutableStateOf(state.calibration) }

    LaunchedEffect(state.savedProgramNames) {
        if (selectedName.isEmpty() && state.savedProgramNames.isNotEmpty()) {
            selectedName = state.savedProgramNames.first()
        }
    }

    Surface(
        color = BigTrakPanel,
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier
            .fillMaxWidth()
            .border(1.dp, Color(0xFF2A303A), RoundedCornerShape(12.dp))
    ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(12.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            CompassDial(headingDeg = state.telemetry.headingDeg)
            Column(horizontalAlignment = Alignment.End) {
                Text(
                    text = if (state.telemetry.running) "RUNNING" else "READY",
                    color = if (state.telemetry.running) BigTrakAmber else BigTrakGreen,
                    fontWeight = FontWeight.Bold,
                    fontSize = 18.sp
                )
                Text(
                    text = "Next: ${state.telemetry.nextOp}",
                    color = Color(0xFF94A3B8),
                    fontSize = 12.sp
                )
                Spacer(Modifier.height(8.dp))
                OutlinedButton(onClick = { vm.recalibrateImu() }) {
                    Text("Recal IMU", fontSize = 12.sp)
                }
            }
        }
    }

    Spacer(Modifier.height(10.dp))

    // Saved Programs
    Surface(
        color = BigTrakPanel,
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier
            .fillMaxWidth()
            .border(1.dp, Color(0xFF2A303A), RoundedCornerShape(12.dp))
    ) {
        Column(modifier = Modifier.padding(12.dp)) {
            Text("Saved Programs", fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
            Spacer(Modifier.height(8.dp))
            Row(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically
            ) {
                OutlinedTextField(
                    value = progName,
                    onValueChange = { progName = it },
                    placeholder = { Text("program_name", fontSize = 12.sp) },
                    singleLine = true,
                    modifier = Modifier.weight(1f)
                )
                Button(onClick = { vm.saveProgram(progName) }) { Text("Save") }
            }
            if (state.savedProgramNames.isNotEmpty()) {
                Spacer(Modifier.height(8.dp))
                Row(
                    horizontalArrangement = Arrangement.spacedBy(6.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    state.savedProgramNames.take(4).forEach { name ->
                        FilterChip(
                            selected = selectedName == name,
                            onClick = { selectedName = name },
                            label = { Text(name, fontSize = 11.sp) }
                        )
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedButton(onClick = { vm.loadProgram(selectedName) }) { Text("Load") }
                    OutlinedButton(onClick = { vm.deleteProgram(selectedName) }) { Text("Del") }
                }
            }
        }
    }

    Spacer(Modifier.height(10.dp))

    // Tuning
    Surface(
        color = BigTrakPanel,
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier
            .fillMaxWidth()
            .border(1.dp, Color(0xFF2A303A), RoundedCornerShape(12.dp))
    ) {
        Column(modifier = Modifier.padding(12.dp)) {
            Text("Tuning (RoverC-Pro)", fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
            Spacer(Modifier.height(6.dp))
            TuningRow("ms / length", cal.msPerUnit.toString()) {
                it.toIntOrNull()?.let { v -> cal = cal.copy(msPerUnit = v) }
            }
            TuningRow("cruise_speed", cal.cruiseSpeed.toString()) {
                it.toIntOrNull()?.let { v -> cal = cal.copy(cruiseSpeed = v) }
            }
            TuningRow("max_turn_speed", cal.maxTurnSpeed.toString()) {
                it.toIntOrNull()?.let { v -> cal = cal.copy(maxTurnSpeed = v) }
            }
            TuningRow("kp_turn", cal.kpTurn.toString()) {
                it.toFloatOrNull()?.let { v -> cal = cal.copy(kpTurn = v) }
            }
            TuningRow("kd_turn", cal.kdTurn.toString()) {
                it.toFloatOrNull()?.let { v -> cal = cal.copy(kdTurn = v) }
            }
            TuningRow("deadband_pwm", cal.deadbandPwm.toString()) {
                it.toIntOrNull()?.let { v -> cal = cal.copy(deadbandPwm = v) }
            }
            TuningRow("grip_open_deg", cal.gripperOpenDeg.toString()) {
                it.toIntOrNull()?.let { v -> cal = cal.copy(gripperOpenDeg = v) }
            }
            TuningRow("grip_close_deg", cal.gripperCloseDeg.toString()) {
                it.toIntOrNull()?.let { v -> cal = cal.copy(gripperCloseDeg = v) }
            }
            Spacer(Modifier.height(8.dp))
            Button(
                onClick = { vm.saveCalibration(cal) },
                modifier = Modifier.fillMaxWidth()
            ) {
                Text("Save Calibration")
            }
        }
    }
}

@Composable
private fun TuningRow(label: String, value: String, onValueChange: (String) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 3.dp),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(label, fontSize = 13.sp, color = Color(0xFFCBD5E1))
        OutlinedTextField(
            value = value,
            onValueChange = onValueChange,
            singleLine = true,
            modifier = Modifier.width(110.dp)
        )
    }
}

@Composable
private fun KidModeDeck(
    state: BigTrakUiState,
    onPush: (OpCode, Int) -> Unit,
    onGo: () -> Unit,
    onStop: () -> Unit
) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        // 6-step visual icon bar
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(54.dp),
            horizontalArrangement = Arrangement.Center,
            verticalAlignment = Alignment.CenterVertically
        ) {
            state.queue.forEachIndexed { idx, step ->
                val active = state.telemetry.running && idx == state.telemetry.step
                Box(
                    modifier = Modifier
                        .padding(horizontal = 4.dp)
                        .size(48.dp)
                        .background(
                            if (active) BigTrakGreen else Color(0xFF1A2026),
                            RoundedCornerShape(12.dp)
                        )
                        .border(
                            2.dp,
                            if (active) Color(0xFF6EE7B7) else Color(0xFF2E3640),
                            RoundedCornerShape(12.dp)
                        ),
                    contentAlignment = Alignment.Center
                ) {
                    Icon(
                        imageVector = iconForOp(step.opCode),
                        contentDescription = step.op,
                        tint = if (active) Color(0xFF07140D) else Color(0xFFA7F3D0),
                        modifier = Modifier.size(28.dp)
                    )
                }
            }
        }

        // Large 2x2 directional + strafe + gripper buttons
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), modifier = Modifier.fillMaxWidth()) {
            KidActionButton(Icons.Default.ArrowUpward, "Forward", Modifier.weight(1f)) {
                onPush(OpCode.FWD, 1)
            }
            KidActionButton(Icons.Default.ArrowDownward, "Back", Modifier.weight(1f)) {
                onPush(OpCode.REV, 1)
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), modifier = Modifier.fillMaxWidth()) {
            KidActionButton(Icons.AutoMirrored.Filled.ArrowBack, "Strafe Left", Modifier.weight(1f)) {
                onPush(OpCode.STRAFE_L, 1)
            }
            KidActionButton(Icons.AutoMirrored.Filled.ArrowForward, "Strafe Right", Modifier.weight(1f)) {
                onPush(OpCode.STRAFE_R, 1)
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), modifier = Modifier.fillMaxWidth()) {
            KidActionButton(Icons.AutoMirrored.Filled.RotateLeft, "Turn Left", Modifier.weight(1f)) {
                onPush(OpCode.TURN_L, 90)
            }
            KidActionButton(Icons.AutoMirrored.Filled.RotateRight, "Turn Right", Modifier.weight(1f)) {
                onPush(OpCode.TURN_R, 90)
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp), modifier = Modifier.fillMaxWidth()) {
            KidActionButton(Icons.Default.OpenInFull, "OPEN", Modifier.weight(1f), label = "OPEN") {
                onPush(OpCode.GRIP_OPEN, 0)
            }
            KidActionButton(Icons.Default.CloseFullscreen, "GRAB", Modifier.weight(1f), label = "GRAB") {
                onPush(OpCode.GRIP_CLOSE, 0)
            }
        }

        // Always-visible GO & STOP
        Button(
            onClick = onGo,
            colors = ButtonDefaults.buttonColors(containerColor = BigTrakGreen, contentColor = Color.White),
            shape = RoundedCornerShape(16.dp),
            modifier = Modifier
                .fillMaxWidth()
                .height(60.dp)
        ) {
            Icon(Icons.Default.PlayArrow, contentDescription = null, modifier = Modifier.size(30.dp))
            Spacer(Modifier.width(8.dp))
            Text("GO", fontSize = 22.sp, fontWeight = FontWeight.Bold)
        }

        Button(
            onClick = onStop,
            colors = ButtonDefaults.buttonColors(containerColor = BigTrakRed, contentColor = Color.White),
            shape = RoundedCornerShape(16.dp),
            modifier = Modifier
                .fillMaxWidth()
                .height(60.dp)
        ) {
            Icon(Icons.Default.Stop, contentDescription = null, modifier = Modifier.size(30.dp))
            Spacer(Modifier.width(8.dp))
            Text("STOP", fontSize = 22.sp, fontWeight = FontWeight.Bold)
        }
    }
}

@Composable
private fun KidActionButton(
    icon: ImageVector,
    contentDescription: String,
    modifier: Modifier = Modifier,
    label: String? = null,
    onClick: () -> Unit
) {
    Box(
        modifier = modifier
            .height(70.dp)
            .clip(RoundedCornerShape(16.dp))
            .background(KidContainer)
            .border(2.dp, Color(0xFF48505E), RoundedCornerShape(16.dp))
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Icon(icon, contentDescription = contentDescription, tint = Color.White, modifier = Modifier.size(36.dp))
            if (label != null) {
                Text(label, color = Color.White, fontSize = 18.sp, fontWeight = FontWeight.Bold)
            }
        }
    }
}

private fun iconForOp(op: OpCode): ImageVector = when (op) {
    OpCode.FWD -> Icons.Default.ArrowUpward
    OpCode.REV -> Icons.Default.ArrowDownward
    OpCode.TURN_L -> Icons.AutoMirrored.Filled.RotateLeft
    OpCode.TURN_R -> Icons.AutoMirrored.Filled.RotateRight
    OpCode.STRAFE_L -> Icons.AutoMirrored.Filled.ArrowBack
    OpCode.STRAFE_R -> Icons.AutoMirrored.Filled.ArrowForward
    OpCode.GRIP_OPEN -> Icons.Default.OpenInFull
    OpCode.GRIP_CLOSE -> Icons.Default.CloseFullscreen
    else -> Icons.Default.PlayArrow
}
