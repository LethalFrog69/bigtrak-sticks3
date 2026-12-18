#pragma once

#include <cstdint>

#include "core/interfaces.h"

namespace bigtrak::hw {

struct ImuCalibration {
    float gyro_bias_x_dps{0.0f};
    float gyro_bias_y_dps{0.0f};
    float gyro_bias_z_dps{0.0f};
    float up_x{0.0f};
    float up_y{0.0f};
    float up_z{1.0f};
    int8_t yaw_sign{1};
    bool is_calibrated{false};
};

class ImuHeading final : public core::IHeadingSensor {
public:
    bool begin();
    void calibrateBias(uint16_t samples = 250, uint16_t delay_ms = 4);
    void resetHeading() noexcept override { heading_deg_ = 0.0f; }

    bool readGyroSample(float& gx, float& gy, float& gz) const;
    void integrateSample(float gx, float gy, float gz, uint32_t now_us) noexcept;
    void update(uint32_t now_us);

    void setYawSign(int8_t sign) noexcept { cal_.yaw_sign = (sign < 0) ? -1 : 1; }

    [[nodiscard]] float headingDeg() const noexcept override { return heading_deg_; }
    [[nodiscard]] float yawRateDps() const noexcept override { return yaw_rate_dps_; }
    [[nodiscard]] float gyroZDps() const noexcept { return yaw_rate_dps_; }
    [[nodiscard]] const ImuCalibration& calibration() const noexcept { return cal_; }

private:
    ImuCalibration cal_{};
    float heading_deg_{0.0f};
    float yaw_rate_dps_{0.0f};
    uint32_t last_us_{0};
};

} // namespace bigtrak::hw
