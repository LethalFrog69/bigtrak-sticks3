#include <Arduino.h>
#include <ArduinoJson.h>
#include <M5Unified.h>
#include <Wire.h>
#include <WiFi.h>
#include <algorithm>
#include <cstring>
#include <esp_wifi.h>

#include "app_state.h"
#include "core/espnow_protocol.h"
#include "core/event_log.h"
#include "core/motion_controller.h"
#include "core/sequencer.h"
#include "core/storage.h"
#include "core/telemetry.h"
#include "diag/serial_repl.h"
#include "hw/ble_service.h"
#include "hw/imu_heading.h"
#include "hw/rover_hal.h"
#include "hw/sound_fx.h"
#include "net/espnow_link.h"
#include "net/web_api.h"
#include "ui/hud.h"

namespace {
constexpr const char* kApSsid = "BigTrak-StickS3";
constexpr const char* kApPass = "12345678";

bigtrak::hw::RoverHal g_rover;
bigtrak::hw::ImuHeading g_imu;
bigtrak::hw::SoundFx g_sfx;
bigtrak::core::MotionController g_motion(g_rover, g_imu);
bigtrak::core::Sequencer g_sequencer(g_motion, g_rover, g_sfx);
bigtrak::core::Storage g_storage;
bigtrak::core::EventLog g_log;
bigtrak::hw::BleService g_ble;
bigtrak::net::WebApi g_web;
#if defined(ENABLE_ESPNOW)
bigtrak::net::EspNowLink g_espnow;
#endif
bigtrak::ui::Hud g_hud;
bigtrak::diag::SerialRepl g_repl;

bigtrak::AppContext g_ctx{
    g_rover,
    g_imu,
    g_sfx,
    g_motion,
    g_sequencer,
    g_storage,
    g_log
};

bigtrak::core::BatteryInfo readBatteryInfo() {
    bigtrak::core::BatteryInfo b{};
    const int32_t lvl = M5.Power.getBatteryLevel();
    b.pct = (lvl >= 0) ? static_cast<int8_t>(std::clamp<int32_t>(lvl, 0, 100)) : -1;
    b.mv = M5.Power.getBatteryVoltage();
    b.vbus_mv = M5.Power.getVBUSVoltage();
    b.charging = M5.Power.isCharging();
    b.ext_power = (b.vbus_mv >= 4000);
    return b;
}

bigtrak::core::TelemetrySnapshot getSnapshotSafe(uint32_t now_ms) {
    xSemaphoreTake(g_ctx.state_mtx, portMAX_DELAY);
    const auto snap = bigtrak::core::captureTelemetry(
        g_sequencer, g_motion, g_imu, now_ms, g_ctx.battery,
        g_sfx.isMuted(), g_ctx.estop_active.load());
    xSemaphoreGive(g_ctx.state_mtx);
    return snap;
}

#if defined(ENABLE_BLE)
void handleBleCommand(const char* raw_json) {
    JsonDocument doc;
    if (deserializeJson(doc, raw_json)) {
        g_sfx.play(bigtrak::hw::SoundEffect::Error, millis());
        return;
    }

    const char* cmd = doc["cmd"] | "";
    const uint32_t now_ms = millis();

    if (std::strcmp(cmd, "run") == 0) {
        bigtrak::ProgramBuffer buf{};
        std::size_t len = 0;
        for (JsonObjectConst item : doc["program"].as<JsonArrayConst>()) {
            if (len >= bigtrak::kMaxProgramLength) {
                break;
            }
            bigtrak::Command c{};
            c.op    = bigtrak::parseOp(item["op"] | "NOP");
            c.param = item["param"] | 0;
            c.aux   = item["aux"] | 0;
            if (c.isValid()) {
                buf[len++] = c;
            }
        }
        if (len == 0) {
            g_sfx.play(bigtrak::hw::SoundEffect::Error, now_ms);
            return;
        }
        g_ctx.estop_active.store(false);
        xSemaphoreTake(g_ctx.state_mtx, portMAX_DELAY);
        g_sequencer.load(buf, len);
        g_sequencer.start(now_ms);
        g_log.push(now_ms, "BLE RUN started");
        xSemaphoreGive(g_ctx.state_mtx);
        g_sfx.play(bigtrak::hw::SoundEffect::Go, now_ms);
    } else if (std::strcmp(cmd, "stop") == 0) {
        xSemaphoreTake(g_ctx.state_mtx, portMAX_DELAY);
        g_sequencer.stop();
        g_log.push(now_ms, "BLE stop");
        xSemaphoreGive(g_ctx.state_mtx);
        g_sfx.play(bigtrak::hw::SoundEffect::Clear, now_ms);
    } else if (std::strcmp(cmd, "audio") == 0) {
        const bool muted = doc["muted"] | g_sfx.isMuted();
        g_sfx.setMuted(muted);
    } else if (std::strcmp(cmd, "recal") == 0) {
        g_ctx.recal_requested.store(true);
    } else if (std::strcmp(cmd, "cal") == 0) {
        bigtrak::core::CalibrationData cal{};
        xSemaphoreTake(g_ctx.state_mtx, portMAX_DELAY);
        cal.motion            = g_motion.params();
        cal.deadband_pwm      = g_rover.config().deadband_pwm;
        cal.gripper_open_deg  = g_rover.config().gripper_open_deg;
        cal.gripper_close_deg = g_rover.config().gripper_close_deg;

        cal.motion.ms_per_unit = static_cast<uint32_t>(
            std::clamp<int>(doc["ms_per_unit"] | static_cast<int>(cal.motion.ms_per_unit), 100, 5000));
        cal.motion.cruise_speed = static_cast<int8_t>(
            std::clamp<int>(doc["cruise_speed"] | static_cast<int>(cal.motion.cruise_speed), 15, 100));
        cal.motion.max_turn_speed = static_cast<int8_t>(
            std::clamp<int>(doc["max_turn_speed"] | static_cast<int>(cal.motion.max_turn_speed), 15, 100));
        cal.motion.kp_turn = std::clamp<float>(
            doc["kp_turn"] | cal.motion.kp_turn, 0.1f, 10.0f);
        cal.motion.kd_turn = std::clamp<float>(
            doc["kd_turn"] | cal.motion.kd_turn, 0.0f, 5.0f);
        cal.deadband_pwm = static_cast<int8_t>(
            std::clamp<int>(doc["deadband_pwm"] | static_cast<int>(cal.deadband_pwm), 0, 60));
        cal.gripper_open_deg = static_cast<uint8_t>(
            std::clamp<int>(doc["gripper_open_deg"] | static_cast<int>(cal.gripper_open_deg), 0, 180));
        cal.gripper_close_deg = static_cast<uint8_t>(
            std::clamp<int>(doc["gripper_close_deg"] | static_cast<int>(cal.gripper_close_deg), 0, 180));

        g_motion.setParams(cal.motion);
        g_rover.setDeadband(cal.deadband_pwm);
        g_rover.setGripperAngles(cal.gripper_open_deg, cal.gripper_close_deg);
        g_log.push(now_ms, "BLE cal updated");
        xSemaphoreGive(g_ctx.state_mtx);

        g_storage.saveCalibration(cal);
    }
}
#endif

void motionTask(void* /*arg*/) {
    TickType_t last_wake = xTaskGetTickCount();
    constexpr TickType_t kPeriod = pdMS_TO_TICKS(5); // 200 Hz
    uint32_t last_batt_ms = 0;

    for (;;) {
        const uint32_t now_us = micros();
        const uint32_t now_ms = millis();

        if (g_ctx.recal_requested.exchange(false)) {
            xSemaphoreTake(g_ctx.state_mtx, portMAX_DELAY);
            const bool idle = !g_sequencer.isRunning();
            xSemaphoreGive(g_ctx.state_mtx);

            if (idle) {
                g_imu.calibrateBias(250, 4);
                g_sfx.play(bigtrak::hw::SoundEffect::Go, millis());
                xSemaphoreTake(g_ctx.state_mtx, portMAX_DELAY);
                g_log.push(millis(), "IMU recalibrated");
                xSemaphoreGive(g_ctx.state_mtx);
                last_wake = xTaskGetTickCount();
                continue;
            }
        }

        float gx = 0.0f, gy = 0.0f, gz = 0.0f;
        const bool imu_ok = g_imu.readGyroSample(gx, gy, gz);

        const bool poll_batt = (now_ms - last_batt_ms) >= 1000;
        bigtrak::core::BatteryInfo batt{};
        if (poll_batt) {
            last_batt_ms = now_ms;
            batt = readBatteryInfo();
        }

        xSemaphoreTake(g_ctx.state_mtx, portMAX_DELAY);
        if (imu_ok) {
            g_imu.integrateSample(gx, gy, gz, now_us);
        }
        if (poll_batt) {
            g_ctx.battery = batt;
        }
        if (g_sequencer.isRunning()) {
            g_sequencer.update(now_ms);
        }
        xSemaphoreGive(g_ctx.state_mtx);

        g_sfx.update(now_ms);

        vTaskDelayUntil(&last_wake, kPeriod);
    }
}

void commsUiTask(void* /*arg*/) {
    uint32_t last_ui_ms = 0;

    for (;;) {
        const uint32_t now_ms = millis();

#if defined(ENABLE_WIFI_WEB)
        g_web.handleClient();
#endif
#if defined(ENABLE_ESPNOW)
        g_espnow.poll(g_ctx);
        g_espnow.broadcastTelemetry(getSnapshotSafe(now_ms), g_ctx.i2c_ok, now_ms);
#endif
#if defined(ENABLE_BLE)
        static char ble_cmd_buf[1024];
        if (g_ble.popCommand(ble_cmd_buf, sizeof(ble_cmd_buf))) {
            handleBleCommand(ble_cmd_buf);
        }
        if (g_ble.shouldNotify(now_ms)) {
            g_ble.notifyTelemetry(getSnapshotSafe(now_ms), now_ms);
        }
#endif

        if ((now_ms - last_ui_ms) >= 100) {
            last_ui_ms = now_ms;
            const auto snap = getSnapshotSafe(now_ms);
            const bool estop = g_ctx.estop_active.load();
            g_hud.drawStatus(estop ? "ESTP" : (snap.running ? "RUN" : "RDY"),
                             snap,
                             kApSsid,
                             estop,
                             g_sfx.isMuted(),
                             g_ctx.i2c_ok);
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
} // namespace

void setup() {
    Serial.begin(115200);
    auto cfg = M5.config();
    M5.begin(cfg);
    M5.Display.setRotation(1);
    g_hud.begin();

    g_storage.begin();
    bigtrak::core::CalibrationData cal{};
    cal.deadband_pwm      = g_rover.config().deadband_pwm;
    cal.gripper_open_deg  = g_rover.config().gripper_open_deg;
    cal.gripper_close_deg = g_rover.config().gripper_close_deg;
    g_storage.loadCalibration(cal);
    g_motion.setParams(cal.motion);
    g_rover.setDeadband(cal.deadband_pwm);
    g_rover.setGripperAngles(cal.gripper_open_deg, cal.gripper_close_deg);

    g_ctx.ap_ssid = kApSsid;
    g_ctx.i2c_ok = g_rover.begin(Wire);
    Serial.printf("[ROVER] STM32F030 @ 0x%02X: %s (custom_fw=%s)\n",
                  g_rover.config().i2c_address,
                  g_ctx.i2c_ok ? "OK" : "NOT FOUND",
                  g_rover.hasCustomStm32Fw() ? "yes" : "no");

    g_imu.begin();
    const bool sfx_ok = g_sfx.begin(200);
    Serial.printf("[SFX] Speaker: %s\n", sfx_ok ? "OK" : "FAILED");

    g_ctx.battery = readBatteryInfo();
    bigtrak::core::TelemetrySnapshot cal_snap{};
    cal_snap.battery = g_ctx.battery;
    g_hud.drawStatus("CAL", cal_snap, kApSsid, false, g_sfx.isMuted(), g_ctx.i2c_ok);
    g_imu.calibrateBias(250, 4);
    {
        const auto& cal_imu = g_imu.calibration();
        Serial.printf("[IMU] cal=%d up=(%.2f,%.2f,%.2f) bias=(%.2f,%.2f,%.2f)\n",
                      cal_imu.is_calibrated ? 1 : 0,
                      cal_imu.up_x, cal_imu.up_y, cal_imu.up_z,
                      cal_imu.gyro_bias_x_dps, cal_imu.gyro_bias_y_dps, cal_imu.gyro_bias_z_dps);
    }

    g_ctx.state_mtx = xSemaphoreCreateMutex();
    configASSERT(g_ctx.state_mtx != nullptr);
    g_log.push(millis(), g_ctx.i2c_ok ? "Boot OK (0x38)" : "Boot: 0x38 NACK");

#if defined(ENABLE_WIFI_WEB) || defined(ENABLE_ESPNOW)
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(kApSsid, kApPass, bigtrak::core::kEspNowChannel);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
#if defined(ENABLE_WIFI_WEB)
    g_web.begin(g_ctx);
#endif
#if defined(ENABLE_ESPNOW)
    g_espnow.begin();
#endif
#endif

#if defined(ENABLE_BLE)
    g_ble.begin(kApSsid);
#endif

    xTaskCreatePinnedToCore(motionTask, "MotionTask", 4096, nullptr, 3, &g_ctx.motion_task, 1);
    xTaskCreatePinnedToCore(commsUiTask, "CommsUiTask", 8192, nullptr, 1, &g_ctx.comms_task, 0);
    Serial.printf("[BOOT] Ready — AP: %s\n", kApSsid);
}

void loop() {
    M5.update();
    g_repl.poll(g_ctx);

    if (M5.BtnA.wasPressed()) {
        bool was_running = false;
        xSemaphoreTake(g_ctx.state_mtx, portMAX_DELAY);
        if (g_sequencer.isRunning()) {
            g_sequencer.stop();
            g_log.push(millis(), "E-STOP BtnA");
            was_running = true;
        }
        xSemaphoreGive(g_ctx.state_mtx);
        if (was_running) {
            g_ctx.estop_active.store(true);
            g_sfx.play(bigtrak::hw::SoundEffect::Clear, millis());
        }
    }

    if (M5.BtnA.pressedFor(1200)) {
        g_ctx.recal_requested.store(true);
        while (M5.BtnA.isPressed()) {
            M5.update();
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }

    vTaskDelay(pdMS_TO_TICKS(20));
}
