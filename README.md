# Big Trak — M5Stack StickS3 + RoverC-Pro

A modular PlatformIO C++17 firmware turning an **M5Stack StickS3** mounted on a **RoverC-Pro** base (STM32F030 @ I2C `0x38`) into a programmable, Big Trak-inspired robot with closed-loop IMU turns, gripper servo control, retro synthesized audio, a self-hosted Wi-Fi Web UI, NimBLE telemetry, and a sensory-friendly **Kid Mode**.

## Quick Start (Antigravity / PlatformIO)

```bash
# 1. Run host-side unit tests
pio test -e native

# 2. Build & flash safe bench target (motors/servo suppressed)
pio run -e sticks3-bench -t upload
pio run -e sticks3-bench -t uploadfs
pio device monitor

# 3. Build & flash live rover target
pio run -e m5stack-sticks3 -t upload
pio run -e m5stack-sticks3 -t uploadfs
```

## USB-CDC Diagnostic REPL
While connected to `pio device monitor` (115200 baud):
- `scan` — Scan I2C bus (`1..126`)
- `cal` — Queue IMU gyro bias recalibration on Core 1
- `stop` — Immediately halt sequencer and motors
- `heap` — Print free heap and FreeRTOS task stack high-water marks
- `grip <deg>` — Move RoverC-Pro gripper servo (`0..180`)
- `spin <0..3> <pwm>` — Spin a single wheel (`FL=0, FR=1, RL=2, RR=3`) for 400 ms

## Details to Watch

### 1. Dual-Core Thread Safety & Mutexes
- **Use a FreeRTOS mutex (`g_state_mtx`), never a spinlock around I2C:** `portENTER_CRITICAL` disables interrupts and will cause an I2C panic when `Sequencer::update()` drives motors over `Wire`.
- **Keep `g_state_mtx` tight:** Wrap only in-memory mutations/snapshots of `g_sequencer`, `g_motion`, `g_rover`, and `g_log`. Keep all `LittleFS` reads/writes, `WebServer::send()`, `BleService::notifyTelemetry()`, and `M5Canvas` calls strictly **outside** the mutex.
- **Core boundaries:**
  - **Core 1 (`motionTask`, 200 Hz):** `ImuHeading::update()`, `MotionController::update()`, `Sequencer::update()`, `SoundFx::update()`, and queued IMU bias recalibration.
  - **Core 0 (`commsUiTask`):** Wi-Fi AP, `WebServer`, NimBLE telemetry (5 Hz), `LittleFS`, and double-buffered `M5Canvas` HUD updates (~10 Hz).

### 2. Hardware & I2C Bring-Up
- **StickS3 dual-row Hat adapter:** Double-check `ROVER_I2C_SDA` and `ROVER_I2C_SCL` in `platformio.ini` before powering on. Leave `ROVER_I2C_FREQ` at `100000` Hz until signal integrity over the adapter is verified.
- **Boot-time I2C scan:** Watch Serial on boot (`[I2C] Found device at 0x38`) to confirm the RoverC-Pro STM32F030 co-processor is reachable before testing motion.
- **Wheel-off first:** Use `[env:sticks3-bench]` (`-DDISABLE_MOTORS=1` / `-DDRY_RUN=1`) for desk verification, then lift the wheels to verify `FL/FR/RL/RR` direction and IMU yaw sign before any floor run.
- **RoverC-Pro servo register:** Confirm `servo_angle_reg` (`0x10` default in `RoverConfig`) and `gripper_open_deg` / `gripper_close_deg` match your tested `m5-mini-rovers` STM32 mapping.

### 3. Wi-Fi + BLE Coexistence
- **Use NimBLE, not Bluedroid:** Keeps RAM headroom comfortable alongside `WebServer`, `LittleFS`, and `ArduinoJson` v7.
- **Modem sleep required:** Keep `esp_wifi_set_ps(WIFI_PS_MIN_MODEM)` enabled when both Wi-Fi AP and BLE are active so the shared 2.4 GHz radio schedules cleanly.
- **Throttle telemetry:** Keep `BleService::notifyTelemetry()` at ~5 Hz (200 ms) so notifications do not saturate the radio.

### 4. LittleFS & Storage
- **Filename length & sanitisation:** Named programs under `/programs/` are lowercased and sanitised to max 24 characters (`[a-z0-9_-]`) to stay safely within ESP32 LittleFS path limits.
- **Upload filesystem after editing UI/defaults:** Any change to `data/index.html` or `data/calibration.json` requires running `pio run -t uploadfs`.

## Kid Mode (Accessible / Sensory-Friendly View)

Designed for young children (~4+) and sensory-sensitive users:
- **Toggle:** Tap **Kid Mode: OFF** at the top of the Web UI (or Android companion) to hide numeric digits, `REPEAT`, `HOLD`, saved program management, and tuning drawers.
- **Visual-first keypad:** Large 2x2 directional arrows plus gripper buttons (`OPEN` / `GRAB`) rendered with crisp inline SVGs—zero reading required.
- **Short, error-free queue:** Capped at **6 steps** so sequences complete quickly. Extra taps are silently ignored with no error buzzes.
- **Active step highlight:** Each queued move appears as a large icon chip that highlights as the rover executes it.
- **Always-visible STOP:** A dedicated red **STOP** button sits below **GO** at all times and immediately posts `/api/stop`; StickS3 **Button A** remains active as a hardware E-Stop.
- **Quiet default:** Entering Kid Mode automatically sends `{ "muted": true }` to `POST /api/audio` (which silences all chimes and `FIRE` sweeps, and can be toggled back on manually).

### Physical Safety Note
Before handing the rover over for supervised play, ensure the StickS3 dual-row Hat adapter and any exposed header pins or loose jumper wires are covered or securely housed.

## Android Companion UI Architecture (Jetpack Compose)
- **Adaptive Layout:** Use Material 3 Adaptive (`SupportingPaneScaffold`) so the same codebase renders a compact single-pane keypad + `ModalBottomSheet` on Pixel 10 and a two-pane command deck (keypad left, live IMU dial + programs + tuning right) on Pixel Tablet.
- **Material 3 Expressive:** Use expressive button/slider tokens and dynamic colour for the standard Big Trak mode.
- **Kid Mode Theme:** Dedicated low-glare, high-contrast, reduced-motion theme (bold rounded containers, inline vector icons, max 6 steps, no flashing animations, muted by default).
- **Haptics:** Use `LocalHapticFeedback` (`TextHandleMove` for keypad taps, `Confirm` / `LongPress` for `GO` and `STOP`) for tactile feedback without loud audio.
