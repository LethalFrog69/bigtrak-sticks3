#pragma once

#include <Wire.h>
#include <cstdint>

#include "core/interfaces.h"

namespace bigtrak::hw {

struct RoverConfig {
    uint8_t i2c_address{0x38};
    int sda_pin{ROVER_I2C_SDA};
    int scl_pin{ROVER_I2C_SCL};
    uint32_t i2c_freq_hz{ROVER_I2C_FREQ};
    int8_t deadband_pwm{18};

    // RoverC-Pro gripper servo defaults (matches tested m5-mini-rovers linkage)
    uint8_t servo_angle_reg{0x10};
    uint8_t gripper_open_deg{10};
    uint8_t gripper_close_deg{90};
};

class RoverHal final : public core::IMotorActuator {
public:
    explicit RoverHal(RoverConfig cfg = {}) noexcept : cfg_(cfg) {}

    bool begin(TwoWire& bus);
    void drive(int8_t linear, int8_t angular, int8_t strafe = 0) override;
    void setMotorsRaw(int8_t m0, int8_t m1, int8_t m2, int8_t m3);
    void setServoAngle(uint8_t channel, uint8_t angle_deg);
    void setGripper(bool open, uint8_t angle_override_deg = 0) override;
    void stop() override;

    void setDeadband(int8_t deadband) noexcept { cfg_.deadband_pwm = deadband; }
    void setGripperAngles(uint8_t open_deg, uint8_t close_deg) noexcept {
        cfg_.gripper_open_deg = open_deg;
        cfg_.gripper_close_deg = close_deg;
    }
    [[nodiscard]] const RoverConfig& config() const noexcept { return cfg_; }
    [[nodiscard]] bool isConnected() const noexcept { return connected_; }
    [[nodiscard]] bool hasCustomStm32Fw() const noexcept { return custom_stm32_fw_; }

private:
    int8_t applyDeadband(int8_t value) const noexcept;

    RoverConfig cfg_;
    TwoWire* wire_{nullptr};
    bool connected_{false};
    bool custom_stm32_fw_{false};
};

} // namespace bigtrak::hw
