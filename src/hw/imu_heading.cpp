#include "hw/imu_heading.h"

#include <Arduino.h>
#include <M5Unified.h>
#include <cmath>

namespace bigtrak::hw {

bool ImuHeading::begin() {
    last_us_ = micros();
    return M5.Imu.isEnabled();
}

void ImuHeading::calibrateBias(uint16_t samples, uint16_t delay_ms) {
    float sum_gx = 0.0f, sum_gy = 0.0f, sum_gz = 0.0f;
    float sum_ax = 0.0f, sum_ay = 0.0f, sum_az = 0.0f;
    uint16_t gyro_cnt = 0;
    uint16_t accel_cnt = 0;

    for (uint16_t i = 0; i < samples; ++i) {
        float gx = 0.0f, gy = 0.0f, gz = 0.0f;
        float ax = 0.0f, ay = 0.0f, az = 0.0f;
        if (M5.Imu.getGyroData(&gx, &gy, &gz)) {
            sum_gx += gx;
            sum_gy += gy;
            sum_gz += gz;
            ++gyro_cnt;
        }
        if (M5.Imu.getAccelData(&ax, &ay, &az)) {
            sum_ax += ax;
            sum_ay += ay;
            sum_az += az;
            ++accel_cnt;
        }
        delay(delay_ms);
    }

    if (gyro_cnt > 0) {
        const float inv_g = 1.0f / static_cast<float>(gyro_cnt);
        cal_.gyro_bias_x_dps = sum_gx * inv_g;
        cal_.gyro_bias_y_dps = sum_gy * inv_g;
        cal_.gyro_bias_z_dps = sum_gz * inv_g;
    } else {
        cal_.gyro_bias_x_dps = 0.0f;
        cal_.gyro_bias_y_dps = 0.0f;
        cal_.gyro_bias_z_dps = 0.0f;
    }

    if (accel_cnt > 0) {
        const float inv_a = 1.0f / static_cast<float>(accel_cnt);
        const float avg_ax = sum_ax * inv_a;
        const float avg_ay = sum_ay * inv_a;
        const float avg_az = sum_az * inv_a;
        const float mag = std::sqrt(avg_ax * avg_ax + avg_ay * avg_ay + avg_az * avg_az);
        if (mag > 0.2f) {
            cal_.up_x = avg_ax / mag;
            cal_.up_y = avg_ay / mag;
            cal_.up_z = avg_az / mag;
        } else {
            cal_.up_x = 0.0f;
            cal_.up_y = 0.0f;
            cal_.up_z = 1.0f;
        }
    }

    cal_.is_calibrated = (gyro_cnt > 0);
    heading_deg_ = 0.0f;
    yaw_rate_dps_ = 0.0f;
    last_us_ = micros();
}

bool ImuHeading::readGyroSample(float& gx, float& gy, float& gz) const {
    return M5.Imu.getGyroData(&gx, &gy, &gz);
}

void ImuHeading::integrateSample(float gx, float gy, float gz, uint32_t now_us) noexcept {
    const uint32_t dt_us = now_us - last_us_;
    last_us_ = now_us;
    if (dt_us == 0 || dt_us > 100000UL) {
        return;
    }

    const float cgx = gx - cal_.gyro_bias_x_dps;
    const float cgy = gy - cal_.gyro_bias_y_dps;
    const float cgz = gz - cal_.gyro_bias_z_dps;
    const float rate = (cgx * cal_.up_x + cgy * cal_.up_y + cgz * cal_.up_z) *
                       static_cast<float>(cal_.yaw_sign);

    yaw_rate_dps_ = (std::fabs(rate) < 0.35f) ? 0.0f : rate;
    heading_deg_ += yaw_rate_dps_ * (static_cast<float>(dt_us) * 1e-6f);
}

void ImuHeading::update(uint32_t now_us) {
    float gx = 0.0f, gy = 0.0f, gz = 0.0f;
    if (!readGyroSample(gx, gy, gz)) {
        last_us_ = now_us;
        return;
    }
    integrateSample(gx, gy, gz, now_us);
}

} // namespace bigtrak::hw
