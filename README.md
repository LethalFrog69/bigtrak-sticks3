# Big Trak — M5Stack StickS3 + RoverC-Pro

A modular PlatformIO C++17 firmware and Jetpack Compose Android companion app turning an **M5Stack StickS3** mounted on a **RoverC-Pro** base (STM32F030 @ I2C `0x38`) into a programmable, Big Trak-inspired mecanum robot with closed-loop IMU turns, strafe (`STRAFE_L` / `STRAFE_R`), gripper servo control, ES8311 synthesized audio, a graphical vector HUD, a self-hosted Wi-Fi Web UI, bidirectional NimBLE GATT control + telemetry, and a sensory-friendly **Kid Mode**.

## Quick Start (PlatformIO)

```bash
# 1. Run host-side unit tests (12 C++17 unit tests)
pio test -e native

# 2. Build & flash safe bench target (motors/servo suppressed)
pio run -e sticks3-bench -t upload
pio run -e sticks3-bench -t uploadfs
pio device monitor

# 3. Build & flash live rover target
pio run -e m5stack-sticks3 -t upload
pio run -e m5stack-sticks3 -t uploadfs

# 4. Build & flash Waveshare ESP32-S3-Touch-LCD-2.8 V2 ESP-NOW controller
pio run -e waveshare-28-controller -t upload
```

## Waveshare 2.8" V2 Touch Controller (`waveshare-28-controller`)
Dedicated handheld controller firmware (`src/controller/`) for the **Waveshare ESP32-S3-Touch-LCD-2.8 V2** (`boards/waveshare-s3-touch-lcd-28.json`, 16 MB Flash, 8 MB OPI PSRAM):
- **Display & Touch:** `ST7789` 240×320 Portrait SPI (`MOSI=45`, `SCLK=40`, `CS=42`, `DC=41`, `RST=39`, `BL=5`) via LovyanGFX + **V2 `CST3530`** capacitive touch on `Wire1` (`SDA=1`, `SCL=3`, `INT=4`, `RST=2`, I2C `0x58`, 32-bit `0xD0070000` / `0xD00002AB` protocol).
- **Audio & Power:** `PCM5101A` I2S DAC (`BCLK=48`, `LRC=38`, `DOUT=47`), `kPowerHold=7` latched `HIGH` at boot for battery operation, `kPowerKey=6` (2 s hold to power off), and `kBatteryAdc=8`.
- **ESP-NOW Link (Channel 1):** Coexists with StickS3 Wi-Fi AP (`192.168.4.1`) and NimBLE BLE. Broadcasts 5 Hz telemetry from the StickS3 and sends CRC16-protected `RunProgram` / `Action` packets with automatic unicast peer discovery and 3× ACK retry.
- **Portrait 240×320 Touch UI:** `KEYPAD` (15-key + `DEL`/`CLR`/`STOP`/`GO`), `KID` (6-step cap, large buttons, strafe & claw toggle), `PRESETS` (4 built-in missions + 4 NVS-persisted user slots), and `COMPASS` (live vector compass, dual Rover/Controller battery telemetry, mute toggles, IMU zero, power-off).

## USB-CDC Diagnostic REPL
While connected to `pio device monitor` (115200 baud):
- `scan` — Scan I2C bus (`1..126`, reports active `SDA`/`SCL` pins)
- `cal` — Queue IMU gyro bias & gravity `up`-vector recalibration on Core 1
- `stop` — Immediately halt sequencer and motors
- `heap` — Print free heap (and internal DRAM) + FreeRTOS task stack high-water marks
- `beep` — Play test chime via `SoundFx` on Core 1
- `imu` — Print IMU calibration state, `up` vector, gyro biases, live heading, and yaw rate
- `status` — Print sequencer state, RoverC I2C / custom STM32 status, mute, e-stop, and battery telemetry
- `grip <deg>` — Move RoverC-Pro gripper servo (`0..180`)
- `spin <0..3> <pwm>` — Spin a single wheel (`FL=0, FR=1, RL=2, RR=3`) for 400 ms

## Hardware & Firmware Details

### 1. StickS3 Board & Hat2-Bus I2C Pinout
- **Board & Platform:** `boards/m5stack-sticks3.json` (`esp32s3`, 8 MB QIO flash, 8 MB OPI PSRAM) on `espressif32@8.0.0` (`CONFIG_I2S_ISR_IRAM_SAFE=1` for ES8311 speaker GDMA + PSRAM).
- **RoverC-Pro I2C (`0x38`):** StickS3 Hat2-Bus left row maps legacy StickC `G26` (SCL) to **`G0`** and legacy `G0` (SDA) to **`G8`**, so `platformio.ini` sets `-DROVER_I2C_SDA=8 -DROVER_I2C_SCL=0` at `100000` Hz.
- **Gripper & Motion Defaults:** `ms_per_unit = 450` (calibrated for 1 rover length on carpet), `cruise_speed = 45`, `max_turn_speed = 48`, `gripper_open_deg = 10`, `gripper_close_deg = 90`. Custom STM32 firmware (`0xFE == 0xA3`) enables active short-brake mode automatically.

### 2. Dual-Core Thread Safety & Audio
- **Core 1 (`motionTask`, 200 Hz):** `ImuHeading::readGyroSample()`, 1 Hz `M5.Power` battery polling, `ImuHeading::integrateSample()`, `MotionController::update()`, `Sequencer::update()`, `SoundFx::update()`, and queued IMU recalibration.
- **Core 0 (`commsUiTask`):** Wi-Fi AP (`BigTrak-StickS3` / `12345678`), `WebApi` (`192.168.4.1`), `BleService` (GATT service `6e400001-...`: RX `6e400002-...`, TX notify `6e400003-...` @ 5 Hz), `LittleFS`, and graphical PSRAM `M5Canvas` HUD (`Hud::drawStatus()` @ 10 Hz).
- **ES8311 Speaker Pre-roll:** `SoundFx` queues a 65 ms silent I2S pre-roll when waking from idle so short chimes are not clipped while the codec/amp powers up.

### 3. LittleFS & Storage
- Named programs under `/programs/` are lowercased and sanitized to max 24 characters (`[a-z0-9_-]`).
- Firmware-only uploads (`pio run -t upload`) preserve LittleFS; `uploadfs` replaces the LittleFS partition with `data/`.

## Kid Mode (Accessible / Sensory-Friendly View)
Available in both the **Web UI** (`data/index.html`) and the **Android Companion App** (`android/`):
- **Visual-first keypad:** Large 2×2 buttons for Forward, Back, Strafe Left, Strafe Right, Turn Left, Turn Right, `OPEN`, and `GRAB`.
- **Short, error-free queue:** Capped at **6 steps** with active step highlighting and a live battery pill.
- **Always-visible STOP & Quiet Default:** Dedicated red **STOP** halts while running and clears steps when idle; entering Kid Mode mutes audio automatically.

## Android Companion App (`android/`)
Adaptive Jetpack Compose Material 3 app supporting both **BLE** (`6e400001-...`) and **Wi-Fi HTTP** (`http://192.168.4.1`), with a two-pane command deck on tablets (`>= 700.dp`) and single-pane + bottom sheet on phones, live IMU compass dial, battery badge, haptics, and local saved programs:

```bash
cd android
.\gradlew.bat testDebugUnitTest assembleDebug
adb install -r app\build\outputs\apk\debug\app-debug.apk
```
