#pragma once

#include <Arduino.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "core/event_log.h"
#include "core/motion_controller.h"
#include "core/sequencer.h"
#include "core/storage.h"
#include "core/telemetry.h"
#include "hw/imu_heading.h"
#include "hw/rover_hal.h"
#include "hw/sound_fx.h"

namespace bigtrak {

struct AppContext {
    hw::RoverHal& rover;
    hw::ImuHeading& imu;
    hw::SoundFx& sfx;
    core::MotionController& motion;
    core::Sequencer& sequencer;
    core::Storage& storage;
    core::EventLog& log;

    SemaphoreHandle_t state_mtx{nullptr};
    std::atomic<bool> recal_requested{false};
    std::atomic<bool> estop_active{false};
    TaskHandle_t motion_task{nullptr};
    TaskHandle_t comms_task{nullptr};
    bool i2c_ok{false};
    const char* ap_ssid{""};
    core::BatteryInfo battery{};
};

} // namespace bigtrak
