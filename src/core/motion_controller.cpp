#include "core/motion_controller.h"

#include <algorithm>
#include <cmath>

namespace bigtrak::core {

void MotionController::startDrive(int16_t units, uint32_t now_ms) {
    if (units == 0) {
        stop();
        return;
    }
    imu_.resetHeading();
    mode_ = Mode::Driving;
    start_ms_ = now_ms;
    drive_dir_ = (units > 0) ? 1 : -1;
    drive_duration_ms_ = static_cast<uint32_t>(std::abs(static_cast<int32_t>(units))) * params_.ms_per_unit;
    settled_ticks_ = 0;
}

void MotionController::startStrafe(int16_t units, uint32_t now_ms) {
    if (units == 0) {
        stop();
        return;
    }
    imu_.resetHeading();
    mode_ = Mode::Strafing;
    start_ms_ = now_ms;
    strafe_dir_ = (units > 0) ? 1 : -1;
    drive_duration_ms_ = static_cast<uint32_t>(std::abs(static_cast<int32_t>(units))) * params_.ms_per_unit;
    settled_ticks_ = 0;
}

void MotionController::startTurn(float delta_deg, uint32_t now_ms) {
    if (std::fabs(delta_deg) < params_.turn_tolerance_deg) {
        stop();
        return;
    }
    imu_.resetHeading();
    mode_ = Mode::Turning;
    start_ms_ = now_ms;
    target_deg_ = delta_deg;
    settled_ticks_ = 0;
}

bool MotionController::update(uint32_t now_ms) {
    if (mode_ == Mode::Idle) {
        return false;
    }

    if (mode_ == Mode::Driving || mode_ == Mode::Strafing) {
        if ((now_ms - start_ms_) >= drive_duration_ms_) {
            stop();
            return false;
        }
        // Gentle heading-hold correction while driving straight or strafing
        const float err = -imu_.headingDeg();
        const float clamped = std::clamp(err * 1.2f, -20.0f, 20.0f);
        const int8_t corr = static_cast<int8_t>(std::lround(clamped));
        if (mode_ == Mode::Driving) {
            rover_.drive(static_cast<int8_t>(drive_dir_ * params_.cruise_speed), corr, 0);
        } else {
            rover_.drive(0, corr, static_cast<int8_t>(strafe_dir_ * params_.cruise_speed));
        }
        return true;
    }

    if (mode_ == Mode::Turning) {
        if ((now_ms - start_ms_) >= params_.turn_timeout_ms) {
            stop();
            return false;
        }
        const float err = target_deg_ - imu_.headingDeg();
        const float rate = imu_.yawRateDps();
        if (std::fabs(err) <= params_.turn_tolerance_deg && std::fabs(rate) < 10.0f) {
            if (++settled_ticks_ >= 6) {
                stop();
                return false;
            }
            rover_.stop();
            return true;
        }
        settled_ticks_ = 0;
        float out = (params_.kp_turn * err) - (params_.kd_turn * rate);
        // Anti-stall nudge: if outside tolerance and nearly stationary, keep a +/-1
        // command so the motor actuator's deadband applies minimum overcoming torque.
        if (std::fabs(err) > params_.turn_tolerance_deg &&
            std::fabs(rate) < 5.0f &&
            std::fabs(out) < 1.0f) {
            out = (err > 0.0f) ? 1.0f : -1.0f;
        }
        const float max_spd = static_cast<float>(params_.max_turn_speed);
        const int8_t angular = static_cast<int8_t>(std::lround(std::clamp(out, -max_spd, max_spd)));
        rover_.drive(0, angular);
        return true;
    }

    return false;
}

void MotionController::stop() {
    mode_ = Mode::Idle;
    settled_ticks_ = 0;
    rover_.stop();
}

MotionTelemetry MotionController::telemetry(uint32_t now_ms) const noexcept {
    MotionTelemetry t{};
    if (mode_ == Mode::Idle) {
        return t;
    }

    t.active = true;
    if (mode_ == Mode::Turning) {
        t.is_turn = true;
        t.target_deg = target_deg_;
        t.remaining_deg = target_deg_ - imu_.headingDeg();
    } else if (mode_ == Mode::Driving || mode_ == Mode::Strafing) {
        const uint32_t elapsed = now_ms - start_ms_;
        t.remaining_ms = (elapsed < drive_duration_ms_) ? (drive_duration_ms_ - elapsed) : 0;
        t.remaining_units = (params_.ms_per_unit > 0)
            ? static_cast<float>(t.remaining_ms) / static_cast<float>(params_.ms_per_unit)
            : 0.0f;
    }
    return t;
}

} // namespace bigtrak::core
