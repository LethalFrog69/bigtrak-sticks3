#include "hw/rover_hal.h"

#include <Arduino.h>
#include <algorithm>
#include <cstdlib>

namespace bigtrak::hw {

namespace {
constexpr uint8_t kMotorReg       = 0x00; // RoverC-Pro STM32F030 base motor register
constexpr uint8_t kRegBrakeMode   = 0x04; // Custom STM32 firmware: 0 = Coast, 1 = Short-Brake
constexpr uint8_t kRegFwVersion   = 0xFE; // Custom STM32 firmware signature
constexpr uint8_t kCustomFwSig    = 0xA3;
} // namespace

bool RoverHal::begin(TwoWire& bus) {
    wire_ = &bus;
    wire_->begin(cfg_.sda_pin, cfg_.scl_pin, cfg_.i2c_freq_hz);

    wire_->beginTransmission(cfg_.i2c_address);
    connected_ = (wire_->endTransmission() == 0);
    custom_stm32_fw_ = false;

    if (connected_) {
        wire_->beginTransmission(cfg_.i2c_address);
        wire_->write(kRegFwVersion);
        if (wire_->endTransmission(false) == 0 &&
            wire_->requestFrom(cfg_.i2c_address, static_cast<uint8_t>(1)) == 1) {
            const uint8_t sig = wire_->read();
            if (sig == kCustomFwSig) {
                custom_stm32_fw_ = true;
#if !defined(DISABLE_MOTORS) && !defined(DRY_RUN)
                wire_->beginTransmission(cfg_.i2c_address);
                wire_->write(kRegBrakeMode);
                wire_->write(static_cast<uint8_t>(1));
                wire_->endTransmission();
#endif
            }
        }
    }

    return connected_;
}

int8_t RoverHal::applyDeadband(int8_t value) const noexcept {
    if (value == 0) {
        return 0;
    }
    const int abs_val = std::abs(static_cast<int>(value));
    if (abs_val < cfg_.deadband_pwm) {
        return (value > 0) ? cfg_.deadband_pwm : -cfg_.deadband_pwm;
    }
    return static_cast<int8_t>(std::clamp(static_cast<int>(value), -100, 100));
}

void RoverHal::drive(int8_t linear, int8_t angular, int8_t strafe) {
    // Standard RoverC-Pro mecanum mixing:
    //   +linear = forward, +strafe = right, +angular = CCW (left)
    int m0 = static_cast<int>(linear) + static_cast<int>(strafe) - static_cast<int>(angular); // FL
    int m1 = static_cast<int>(linear) - static_cast<int>(strafe) + static_cast<int>(angular); // FR
    int m2 = static_cast<int>(linear) - static_cast<int>(strafe) - static_cast<int>(angular); // RL
    int m3 = static_cast<int>(linear) + static_cast<int>(strafe) + static_cast<int>(angular); // RR

    const int max_mag = std::max(std::max(std::abs(m0), std::abs(m1)),
                                 std::max(std::abs(m2), std::abs(m3)));
    if (max_mag > 100) {
        m0 = (m0 * 100) / max_mag;
        m1 = (m1 * 100) / max_mag;
        m2 = (m2 * 100) / max_mag;
        m3 = (m3 * 100) / max_mag;
    }

    setMotorsRaw(applyDeadband(static_cast<int8_t>(m0)),
                 applyDeadband(static_cast<int8_t>(m1)),
                 applyDeadband(static_cast<int8_t>(m2)),
                 applyDeadband(static_cast<int8_t>(m3)));
}

void RoverHal::setMotorsRaw(int8_t m0, int8_t m1, int8_t m2, int8_t m3) {
#if defined(DISABLE_MOTORS) || defined(DRY_RUN)
    static uint32_t last_log_ms = 0;
    static int8_t last_m[4] = {0, 0, 0, 0};
    const uint32_t now = millis();
    const bool changed = (m0 != last_m[0] || m1 != last_m[1] || m2 != last_m[2] || m3 != last_m[3]);
    const bool moving  = (m0 != 0 || m1 != 0 || m2 != 0 || m3 != 0);
    if (changed || (moving && (now - last_log_ms >= 250))) {
        last_log_ms = now;
        last_m[0] = m0; last_m[1] = m1; last_m[2] = m2; last_m[3] = m3;
        Serial.printf("[DRY_RUN] Motors FL=%d FR=%d RL=%d RR=%d\n", m0, m1, m2, m3);
    }
    return;
#else
    if (!wire_) {
        return;
    }
    wire_->beginTransmission(cfg_.i2c_address);
    wire_->write(kMotorReg);
    wire_->write(static_cast<uint8_t>(m0));
    wire_->write(static_cast<uint8_t>(m1));
    wire_->write(static_cast<uint8_t>(m2));
    wire_->write(static_cast<uint8_t>(m3));
    wire_->endTransmission();
#endif
}

void RoverHal::setServoAngle(uint8_t channel, uint8_t angle_deg) {
    const uint8_t clamped = static_cast<uint8_t>(std::min<uint8_t>(angle_deg, 180));
#if defined(DISABLE_MOTORS) || defined(DRY_RUN)
    Serial.printf("[DRY_RUN] Servo ch=%u angle=%u deg\n", channel, clamped);
    return;
#else
    if (!wire_) {
        return;
    }
    wire_->beginTransmission(cfg_.i2c_address);
    wire_->write(static_cast<uint8_t>(cfg_.servo_angle_reg + channel));
    wire_->write(clamped);
    wire_->endTransmission();
#endif
}

void RoverHal::setGripper(bool open, uint8_t angle_override_deg) {
    const uint8_t target = (angle_override_deg > 0)
        ? angle_override_deg
        : (open ? cfg_.gripper_open_deg : cfg_.gripper_close_deg);
    setServoAngle(0, target);
}

void RoverHal::stop() {
    setMotorsRaw(0, 0, 0, 0);
}

} // namespace bigtrak::hw
