#pragma once

#include <cstdint>

#include "core/interfaces.h"

namespace bigtrak::core {

struct MotionParams {
    uint32_t ms_per_unit{450};
    int8_t cruise_speed{45};
    int8_t max_turn_speed{48};
    float kp_turn{1.8f};
    float kd_turn{0.18f};
    float turn_tolerance_deg{2.5f};
    uint32_t turn_timeout_ms{4000};
};

struct MotionTelemetry {
    bool active{false};
    bool is_turn{false};
    float target_deg{0.0f};
    float remaining_deg{0.0f};
    uint32_t remaining_ms{0};
    float remaining_units{0.0f};
};

class MotionController {
public:
    MotionController(IMotorActuator& rover, IHeadingSensor& imu, MotionParams params = {}) noexcept
        : rover_(rover), imu_(imu), params_(params) {}

    void startDrive(int16_t units, uint32_t now_ms);
    void startStrafe(int16_t units, uint32_t now_ms);
    void startTurn(float delta_deg, uint32_t now_ms);
    bool update(uint32_t now_ms);
    void stop();

    void setParams(const MotionParams& p) noexcept { params_ = p; }
    [[nodiscard]] const MotionParams& params() const noexcept { return params_; }
    [[nodiscard]] bool isActive() const noexcept { return mode_ != Mode::Idle; }
    [[nodiscard]] MotionTelemetry telemetry(uint32_t now_ms) const noexcept;

private:
    enum class Mode : uint8_t { Idle, Driving, Strafing, Turning };

    IMotorActuator& rover_;
    IHeadingSensor& imu_;
    MotionParams params_;

    Mode mode_{Mode::Idle};
    uint32_t start_ms_{0};
    uint32_t drive_duration_ms_{0};
    int8_t drive_dir_{1};
    int8_t strafe_dir_{1};
    float target_deg_{0.0f};
    uint8_t settled_ticks_{0};
};

} // namespace bigtrak::core
