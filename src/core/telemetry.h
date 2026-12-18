#pragma once

#include <cstdint>

#include "core/command.h"
#include "core/interfaces.h"
#include "core/motion_controller.h"
#include "core/sequencer.h"

#if __has_include(<ArduinoJson.h>)
#include <ArduinoJson.h>
#define BIGTRAK_TELEM_HAS_ARDUINOJSON 1
#else
#define BIGTRAK_TELEM_HAS_ARDUINOJSON 0
#endif

namespace bigtrak::core {

struct BatteryInfo {
    int8_t pct{-1};
    int16_t mv{0};
    int16_t vbus_mv{0};
    bool charging{false};
    bool ext_power{false};
};

struct TelemetrySnapshot {
    bool running{false};
    std::size_t step{0};
    std::size_t length{0};
    OpCode op{OpCode::Nop};
    uint16_t param{0};
    OpCode next_op{OpCode::Nop};
    uint16_t next_param{0};
    float heading_deg{0.0f};
    float gyro_z_dps{0.0f};
    bool is_turn{false};
    float target_deg{0.0f};
    float rem_deg{0.0f};
    float rem_units{0.0f};
    uint32_t uptime_ms{0};
    BatteryInfo battery{};
    bool muted{false};
    bool estop{false};
};

inline TelemetrySnapshot captureTelemetry(const Sequencer& seq,
                                          const MotionController& motion,
                                          const IHeadingSensor& imu,
                                          uint32_t now_ms,
                                          const BatteryInfo& batt = {},
                                          bool muted = false,
                                          bool estop = false) noexcept {
    const auto mt = motion.telemetry(now_ms);
    const auto& cmd = seq.currentCommand();
    const auto& next = seq.nextCommand();

    TelemetrySnapshot snap{};
    snap.running     = seq.isRunning();
    snap.step        = seq.currentIndex();
    snap.length      = seq.length();
    snap.op          = cmd.op;
    snap.param       = cmd.param;
    snap.next_op     = next.op;
    snap.next_param  = next.param;
    snap.heading_deg = imu.headingDeg();
    snap.gyro_z_dps  = imu.yawRateDps();
    snap.is_turn     = mt.is_turn;
    snap.target_deg  = mt.target_deg;
    snap.rem_deg     = mt.remaining_deg;
    snap.rem_units   = mt.remaining_units;
    snap.uptime_ms   = now_ms;
    snap.battery     = batt;
    snap.muted       = muted;
    snap.estop       = estop;
    return snap;
}

#if BIGTRAK_TELEM_HAS_ARDUINOJSON
inline void telemetryToJson(const TelemetrySnapshot& s, JsonDocument& doc) {
    doc["running"]     = s.running;
    doc["step"]        = s.step;
    doc["length"]      = s.length;
    doc["op"]          = opToString(s.op);
    doc["param"]       = s.param;
    doc["next_op"]     = opToString(s.next_op);
    doc["next_param"]  = s.next_param;
    doc["heading_deg"] = s.heading_deg;
    doc["gyro_z_dps"]  = s.gyro_z_dps;
    doc["is_turn"]     = s.is_turn;
    doc["target_deg"]  = s.target_deg;
    doc["rem_deg"]     = s.rem_deg;
    doc["rem_units"]   = s.rem_units;
    doc["uptime_ms"]   = s.uptime_ms;
    doc["batt_pct"]    = s.battery.pct;
    doc["batt_mv"]     = s.battery.mv;
    doc["vbus_mv"]     = s.battery.vbus_mv;
    doc["charging"]    = s.battery.charging;
    doc["ext_power"]   = s.battery.ext_power;
    doc["muted"]       = s.muted;
    doc["estop"]       = s.estop;
}
#endif

} // namespace bigtrak::core
