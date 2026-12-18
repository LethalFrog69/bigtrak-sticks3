package com.bigtrak.companion.transport

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.Build
import android.os.ParcelUuid
import com.bigtrak.companion.model.BigTrakJson
import com.bigtrak.companion.model.CalibrationState
import com.bigtrak.companion.model.CommandStep
import com.bigtrak.companion.model.ConnectionStatus
import com.bigtrak.companion.model.TelemetryState
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull
import java.util.UUID

@SuppressLint("MissingPermission")
class BleRoverTransport(
    private val context: Context,
    private val scope: CoroutineScope
) : RoverTransport {

    companion object {
        val SERVICE_UUID: UUID = UUID.fromString("6e400001-b5a3-f393-e0a9-e50e24dcca9e")
        val RX_CHAR_UUID: UUID = UUID.fromString("6e400002-b5a3-f393-e0a9-e50e24dcca9e")
        val TX_CHAR_UUID: UUID = UUID.fromString("6e400003-b5a3-f393-e0a9-e50e24dcca9e")
        val CCCD_UUID: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
        const val TARGET_NAME = "BigTrak-StickS3"
    }

    private val bluetoothManager = context.getSystemService(Context.BLUETOOTH_SERVICE) as? BluetoothManager
    private val adapter: BluetoothAdapter? get() = bluetoothManager?.adapter

    private val _connectionStatus = MutableStateFlow(ConnectionStatus.DISCONNECTED)
    override val connectionStatus: StateFlow<ConnectionStatus> = _connectionStatus

    private val _telemetry = MutableStateFlow(TelemetryState())
    override val telemetry: StateFlow<TelemetryState> = _telemetry

    private val _statusMessage = MutableStateFlow("BLE idle")
    override val statusMessage: StateFlow<String> = _statusMessage

    private var gatt: BluetoothGatt? = null
    private var rxChar: BluetoothGattCharacteristic? = null
    private var txChar: BluetoothGattCharacteristic? = null
    private var scanTimeoutJob: Job? = null
    private var scanning = false
    private val writeMutex = Mutex()
    private var pendingWrite: CompletableDeferred<Boolean>? = null

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            val dev = result.device ?: return
            val name = result.scanRecord?.deviceName ?: dev.name
            if (name == TARGET_NAME || result.scanRecord?.serviceUuids?.any { it.uuid == SERVICE_UUID } == true) {
                stopScan()
                connectToDevice(dev)
            }
        }

        override fun onScanFailed(errorCode: Int) {
            scanning = false
            _connectionStatus.value = ConnectionStatus.DISCONNECTED
            _statusMessage.value = "BLE scan failed ($errorCode)"
        }
    }

    private val gattCallback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                _statusMessage.value = "BLE connected, negotiating MTU..."
                g.requestMtu(512)
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                cleanupGatt()
                _connectionStatus.value = ConnectionStatus.DISCONNECTED
                _statusMessage.value = "BLE disconnected"
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            g.discoverServices()
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            if (status != BluetoothGatt.GATT_SUCCESS) {
                _statusMessage.value = "BLE service discovery failed"
                return
            }
            val svc = g.getService(SERVICE_UUID)
            rxChar = svc?.getCharacteristic(RX_CHAR_UUID)
            txChar = svc?.getCharacteristic(TX_CHAR_UUID)
            val tx = txChar
            if (tx == null || rxChar == null) {
                _statusMessage.value = "BigTrak BLE service missing"
                return
            }
            g.setCharacteristicNotification(tx, true)
            val cccd = tx.getDescriptor(CCCD_UUID)
            if (cccd != null) {
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                    g.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
                } else {
                    @Suppress("DEPRECATION")
                    cccd.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                    @Suppress("DEPRECATION")
                    g.writeDescriptor(cccd)
                }
            }
            _connectionStatus.value = ConnectionStatus.CONNECTED
            _statusMessage.value = "BLE ready ($TARGET_NAME)"
        }

        @Deprecated("Deprecated in API 33")
        override fun onCharacteristicChanged(g: BluetoothGatt, characteristic: BluetoothGattCharacteristic) {
            @Suppress("DEPRECATION")
            val bytes = characteristic.value ?: return
            handleTelemetryBytes(bytes)
        }

        override fun onCharacteristicChanged(
            g: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray
        ) {
            handleTelemetryBytes(value)
        }

        override fun onCharacteristicWrite(
            g: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int
        ) {
            pendingWrite?.complete(status == BluetoothGatt.GATT_SUCCESS)
        }
    }

    private fun handleTelemetryBytes(bytes: ByteArray) {
        try {
            val text = bytes.decodeToString()
            _telemetry.value = BigTrakJson.codec.decodeFromString(TelemetryState.serializer(), text)
        } catch (_: Exception) {
        }
    }

    override suspend fun connect() {
        val bt = adapter
        if (bt == null || !bt.isEnabled) {
            _connectionStatus.value = ConnectionStatus.DISCONNECTED
            _statusMessage.value = "Enable Bluetooth to connect"
            return
        }
        val scanner = bt.bluetoothLeScanner
        if (scanner == null) {
            _statusMessage.value = "BLE scanner unavailable"
            return
        }
        stopScan()
        cleanupGatt()
        _connectionStatus.value = ConnectionStatus.CONNECTING
        _statusMessage.value = "Scanning for $TARGET_NAME..."
        scanning = true

        val filters = listOf(
            ScanFilter.Builder().setServiceUuid(ParcelUuid(SERVICE_UUID)).build(),
            ScanFilter.Builder().setDeviceName(TARGET_NAME).build()
        )
        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
            .build()
        scanner.startScan(filters, settings, scanCallback)

        scanTimeoutJob?.cancel()
        scanTimeoutJob = scope.launch {
            delay(12_000)
            if (scanning) {
                stopScan()
                _connectionStatus.value = ConnectionStatus.DISCONNECTED
                _statusMessage.value = "$TARGET_NAME not found (BLE)"
            }
        }
    }

    private fun stopScan() {
        scanTimeoutJob?.cancel()
        scanTimeoutJob = null
        if (scanning) {
            scanning = false
            try {
                adapter?.bluetoothLeScanner?.stopScan(scanCallback)
            } catch (_: Exception) {
            }
        }
    }

    private fun connectToDevice(device: BluetoothDevice) {
        _statusMessage.value = "Connecting to ${device.name ?: device.address}..."
        gatt = device.connectGatt(context, false, gattCallback, BluetoothDevice.TRANSPORT_LE)
    }

    private fun cleanupGatt() {
        rxChar = null
        txChar = null
        try {
            gatt?.disconnect()
            gatt?.close()
        } catch (_: Exception) {
        }
        gatt = null
    }

    override suspend fun disconnect() {
        stopScan()
        cleanupGatt()
        _connectionStatus.value = ConnectionStatus.DISCONNECTED
        _statusMessage.value = "BLE disconnected"
    }

    private suspend fun sendCommand(payload: String): Boolean = writeMutex.withLock {
        val g = gatt ?: return false
        val rx = rxChar ?: return false
        val bytes = payload.encodeToByteArray()
        val deferred = CompletableDeferred<Boolean>()
        pendingWrite = deferred

        val started = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            g.writeCharacteristic(
                rx,
                bytes,
                BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
            ) == BluetoothGatt.GATT_SUCCESS || true
        } else {
            @Suppress("DEPRECATION")
            rx.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
            @Suppress("DEPRECATION")
            rx.value = bytes
            @Suppress("DEPRECATION")
            g.writeCharacteristic(rx)
        }
        if (!started) {
            pendingWrite = null
            return false
        }
        val ok = withTimeoutOrNull(1500) { deferred.await() } ?: false
        pendingWrite = null
        ok
    }

    override suspend fun runProgram(program: List<CommandStep>): Boolean =
        sendCommand(BigTrakJson.encodeBleRun(program))

    override suspend fun stop(): Boolean =
        sendCommand(BigTrakJson.encodeBleSimple("stop"))

    override suspend fun setMuted(muted: Boolean): Boolean =
        sendCommand(BigTrakJson.encodeBleAudio(muted))

    override suspend fun recalibrateImu(): Boolean =
        sendCommand(BigTrakJson.encodeBleSimple("recal"))

    override suspend fun saveCalibration(cal: CalibrationState): Boolean =
        sendCommand(BigTrakJson.encodeBleCal(cal))
}
