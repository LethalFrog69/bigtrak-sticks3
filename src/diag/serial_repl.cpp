#include "diag/serial_repl.h"

#include <Arduino.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace bigtrak::diag {

namespace {

void scanI2CBus(TwoWire& bus, int sda, int scl) {
    Serial.printf("[I2C] Scanning SDA=%d SCL=%d...\n", sda, scl);
    uint8_t found = 0;
    for (uint8_t addr = 1; addr < 127; ++addr) {
        bus.beginTransmission(addr);
        if (bus.endTransmission() == 0) {
            Serial.printf("[I2C] Found device at 0x%02X\n", addr);
            ++found;
        }
    }
    if (found == 0) {
        Serial.println("[I2C] No devices found — check SDA/SCL pins & Hat adapter");
    }
}

char* trimInPlace(char* s) {
    while (*s && std::isspace(static_cast<unsigned char>(*s))) {
        ++s;
    }
    std::size_t len = std::strlen(s);
    while (len > 0 && std::isspace(static_cast<unsigned char>(s[len - 1]))) {
        s[--len] = '\0';
    }
    return s;
}

} // namespace

void SerialRepl::poll(AppContext& ctx) {
    while (Serial.available()) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\r') {
            continue;
        }
        if (c != '\n') {
            if (line_len_ + 1 < kMaxLineLen) {
                line_buf_[line_len_++] = c;
            }
            continue;
        }
        line_buf_[line_len_] = '\0';
        handleLine(ctx, trimInPlace(line_buf_));
        line_len_ = 0;
    }
}

void SerialRepl::handleLine(AppContext& ctx, char* line) {
    if (line[0] == '\0') {
        return;
    }

    if (std::strcmp(line, "scan") == 0) {
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        scanI2CBus(Wire, ctx.rover.config().sda_pin, ctx.rover.config().scl_pin);
        xSemaphoreGive(ctx.state_mtx);
    } else if (std::strcmp(line, "cal") == 0) {
        ctx.recal_requested.store(true);
        Serial.println("[REPL] IMU recalibration queued");
    } else if (std::strcmp(line, "stop") == 0) {
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        ctx.sequencer.stop();
        ctx.log.push(millis(), "REPL stop");
        xSemaphoreGive(ctx.state_mtx);
        Serial.println("[REPL] Stopped");
    } else if (std::strcmp(line, "heap") == 0) {
        Serial.printf("[REPL] Free heap: %lu B (internal: %lu B) | Motion HWM: %u | Comms HWM: %u\n",
                      static_cast<unsigned long>(ESP.getFreeHeap()),
                      static_cast<unsigned long>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
                      ctx.motion_task ? static_cast<unsigned>(uxTaskGetStackHighWaterMark(ctx.motion_task)) : 0U,
                      ctx.comms_task ? static_cast<unsigned>(uxTaskGetStackHighWaterMark(ctx.comms_task)) : 0U);
    } else if (std::strcmp(line, "beep") == 0) {
        ctx.sfx.play(hw::SoundEffect::Go, millis());
        Serial.println("[REPL] Beep queued");
    } else if (std::strcmp(line, "imu") == 0) {
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        const auto cal = ctx.imu.calibration();
        const float hdg = ctx.imu.headingDeg();
        const float rate = ctx.imu.yawRateDps();
        xSemaphoreGive(ctx.state_mtx);
        Serial.printf("[REPL] IMU cal=%d up=(%.2f,%.2f,%.2f) bias=(%.2f,%.2f,%.2f) hdg=%.2f rate=%.2f\n",
                      cal.is_calibrated ? 1 : 0,
                      cal.up_x, cal.up_y, cal.up_z,
                      cal.gyro_bias_x_dps, cal.gyro_bias_y_dps, cal.gyro_bias_z_dps,
                      hdg, rate);
    } else if (std::strcmp(line, "status") == 0) {
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        const bool running = ctx.sequencer.isRunning();
        const std::size_t step = ctx.sequencer.currentIndex();
        const std::size_t len = ctx.sequencer.length();
        const auto batt = ctx.battery;
        xSemaphoreGive(ctx.state_mtx);
        Serial.printf("[REPL] run=%d (%u/%u) i2c=%d custom_stm32=%d muted=%d estop=%d batt=%d%% (%dmV chg=%d ext=%d)\n",
                      running ? 1 : 0,
                      static_cast<unsigned>(step),
                      static_cast<unsigned>(len),
                      ctx.i2c_ok ? 1 : 0,
                      ctx.rover.hasCustomStm32Fw() ? 1 : 0,
                      ctx.sfx.isMuted() ? 1 : 0,
                      ctx.estop_active.load() ? 1 : 0,
                      static_cast<int>(batt.pct),
                      static_cast<int>(batt.mv),
                      batt.charging ? 1 : 0,
                      batt.ext_power ? 1 : 0);
    } else if (std::strncmp(line, "grip ", 5) == 0) {
        int deg = 0;
        if (std::sscanf(line + 5, "%d", &deg) == 1) {
            const uint8_t clamped = static_cast<uint8_t>(std::clamp(deg, 0, 180));
            xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
            ctx.rover.setGripper(true, clamped);
            xSemaphoreGive(ctx.state_mtx);
            Serial.printf("[REPL] Gripper -> %u deg\n", clamped);
        }
    } else if (std::strncmp(line, "spin ", 5) == 0) {
        int ch = 0, pwm = 0;
        if (std::sscanf(line + 5, "%d %d", &ch, &pwm) == 2 && ch >= 0 && ch <= 3) {
            int8_t m[4] = {0, 0, 0, 0};
            m[ch] = static_cast<int8_t>(std::clamp(pwm, -100, 100));
            xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
            ctx.sequencer.stop();
            ctx.rover.setMotorsRaw(m[0], m[1], m[2], m[3]);
            xSemaphoreGive(ctx.state_mtx);

            vTaskDelay(pdMS_TO_TICKS(400));

            xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
            ctx.rover.stop();
            xSemaphoreGive(ctx.state_mtx);
            Serial.printf("[REPL] Spun m%d at %d for 400 ms\n", ch, m[ch]);
        }
    } else {
        Serial.println("[REPL] Commands: scan | cal | stop | heap | beep | imu | status | grip <deg> | spin <0..3> <pwm>");
    }
}

} // namespace bigtrak::diag
