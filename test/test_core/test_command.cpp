#include <unity.h>

#include <cstdint>
#include <vector>

#include "core/command.h"
#include "core/event_log.h"
#include "core/interfaces.h"
#include "core/motion_controller.h"
#include "core/program_name.h"
#include "core/sequencer.h"
#include "core/telemetry.h"

using namespace bigtrak;
using namespace bigtrak::core;

namespace {

class FakeMotorActuator final : public IMotorActuator {
public:
    int8_t last_linear{0};
    int8_t last_angular{0};
    int8_t last_strafe{0};
    int drive_calls{0};
    int stop_calls{0};
    int grip_calls{0};
    bool last_grip_open{false};
    uint8_t last_grip_override{0};

    void drive(int8_t linear, int8_t angular, int8_t strafe = 0) override {
        last_linear = linear;
        last_angular = angular;
        last_strafe = strafe;
        ++drive_calls;
    }

    void setGripper(bool open, uint8_t angle_override_deg = 0) override {
        last_grip_open = open;
        last_grip_override = angle_override_deg;
        ++grip_calls;
    }

    void stop() override {
        last_linear = 0;
        last_angular = 0;
        last_strafe = 0;
        ++stop_calls;
    }
};

class FakeHeadingSensor final : public IHeadingSensor {
public:
    float heading{0.0f};
    float rate{0.0f};
    int reset_calls{0};

    void resetHeading() noexcept override {
        heading = 0.0f;
        ++reset_calls;
    }

    float headingDeg() const noexcept override { return heading; }
    float yawRateDps() const noexcept override { return rate; }
};

class FakeSoundPlayer final : public ISoundPlayer {
public:
    std::vector<SoundEffect> played;
    std::vector<uint32_t> timestamps;

    void play(SoundEffect fx, uint32_t now_ms) noexcept override {
        played.push_back(fx);
        timestamps.push_back(now_ms);
    }
};

} // namespace

void test_parse_and_stringify_roundtrip() {
    TEST_ASSERT_EQUAL(OpCode::Forward,   parseOp("FWD"));
    TEST_ASSERT_EQUAL(OpCode::Reverse,   parseOp("REV"));
    TEST_ASSERT_EQUAL(OpCode::TurnLeft,  parseOp("TURN_L"));
    TEST_ASSERT_EQUAL(OpCode::TurnRight, parseOp("TURN_R"));
    TEST_ASSERT_EQUAL(OpCode::Pause,     parseOp("PAUSE"));
    TEST_ASSERT_EQUAL(OpCode::Fire,      parseOp("FIRE"));
    TEST_ASSERT_EQUAL(OpCode::Repeat,    parseOp("REPEAT"));
    TEST_ASSERT_EQUAL(OpCode::GripOpen,    parseOp("GRIP_OPEN"));
    TEST_ASSERT_EQUAL(OpCode::GripClose,   parseOp("GRIP_CLOSE"));
    TEST_ASSERT_EQUAL(OpCode::StrafeLeft,  parseOp("STRAFE_L"));
    TEST_ASSERT_EQUAL(OpCode::StrafeRight, parseOp("STRAFE_R"));
    TEST_ASSERT_EQUAL(OpCode::Nop,         parseOp("INVALID"));
    TEST_ASSERT_EQUAL(OpCode::Nop,         parseOp(nullptr));

    TEST_ASSERT_EQUAL_STRING("GRIP_OPEN",  opToString(OpCode::GripOpen));
    TEST_ASSERT_EQUAL_STRING("GRIP_CLOSE", opToString(OpCode::GripClose));
    TEST_ASSERT_EQUAL_STRING("STRAFE_L",   opToString(OpCode::StrafeLeft));
    TEST_ASSERT_EQUAL_STRING("STRAFE_R",   opToString(OpCode::StrafeRight));
    TEST_ASSERT_EQUAL_STRING("NOP",        opToString(OpCode::Nop));
}

void test_command_validity() {
    Command nop{};
    TEST_ASSERT_FALSE(nop.isValid());

    Command fwd{OpCode::Forward, 3, 0};
    TEST_ASSERT_TRUE(fwd.isValid());
}

void test_sanitize_program_name() {
    TEST_ASSERT_EQUAL_STRING("", sanitizeProgramName(nullptr).c_str());
    TEST_ASSERT_EQUAL_STRING("", sanitizeProgramName("///..!!").c_str());
    TEST_ASSERT_EQUAL_STRING("myrun-01", sanitizeProgramName("My Run-01!@#").c_str());
    TEST_ASSERT_EQUAL_STRING("123456789012345678901234",
                             sanitizeProgramName("123456789012345678901234567890").c_str());
}

void test_event_log_ring_buffer() {
    EventLog log;
    TEST_ASSERT_EQUAL_UINT(0, log.count());

    log.push(10, nullptr);
    TEST_ASSERT_EQUAL_UINT(1, log.count());
    TEST_ASSERT_EQUAL_STRING("", log.at(0).msg);

    log.clear();
    TEST_ASSERT_EQUAL_UINT(0, log.count());

    for (uint32_t i = 0; i < 40; ++i) {
        char buf[16];
        snprintf(buf, sizeof(buf), "evt_%u", static_cast<unsigned>(i));
        log.push(i * 100, buf);
    }
    TEST_ASSERT_EQUAL_UINT(EventLog::kCapacity, log.count());
    TEST_ASSERT_EQUAL_STRING("evt_8", log.at(0).msg);
    TEST_ASSERT_EQUAL_UINT32(800, log.at(0).ms);
    TEST_ASSERT_EQUAL_STRING("evt_39", log.at(31).msg);
    TEST_ASSERT_EQUAL_UINT32(3900, log.at(31).ms);
}

void test_motion_drive_and_heading_hold() {
    FakeMotorActuator motor;
    FakeHeadingSensor imu;
    MotionParams params{};
    params.ms_per_unit = 1000;
    params.cruise_speed = 40;

    MotionController mc(motor, imu, params);
    mc.startDrive(2, 100);
    TEST_ASSERT_TRUE(mc.isActive());
    TEST_ASSERT_EQUAL(1, imu.reset_calls);

    // Drifted +5 deg -> negative angular correction to steer back to 0
    imu.heading = 5.0f;
    TEST_ASSERT_TRUE(mc.update(500));
    TEST_ASSERT_EQUAL_INT8(40, motor.last_linear);
    TEST_ASSERT_LESS_THAN_INT8(0, motor.last_angular);

    const auto tel = mc.telemetry(1100);
    TEST_ASSERT_TRUE(tel.active);
    TEST_ASSERT_FALSE(tel.is_turn);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, tel.remaining_units);

    // Complete at 2100 ms
    TEST_ASSERT_FALSE(mc.update(2100));
    TEST_ASSERT_FALSE(mc.isActive());
    TEST_ASSERT_EQUAL_INT8(0, motor.last_linear);
}

void test_motion_turn_pd_settle_and_antistall() {
    FakeMotorActuator motor;
    FakeHeadingSensor imu;
    MotionParams params{};
    params.max_turn_speed = 48;
    params.kp_turn = 1.8f;
    params.kd_turn = 0.18f;
    params.turn_tolerance_deg = 2.5f;
    params.turn_timeout_ms = 2000;

    MotionController mc(motor, imu, params);
    mc.startTurn(90.0f, 0);
    TEST_ASSERT_TRUE(mc.isActive());

    // Far from target: positive angular command
    imu.heading = 0.0f;
    imu.rate = 0.0f;
    TEST_ASSERT_TRUE(mc.update(10));
    TEST_ASSERT_EQUAL_INT8(0, motor.last_linear);
    TEST_ASSERT_GREATER_THAN_INT8(0, motor.last_angular);

    // Near tolerance but still outside (err = 2.6 deg, rate = 4.6 deg/s -> kp*err - kd*rate ~ 3.85,
    // test explicit anti-stall when kp*err - kd*rate < 1.0)
    imu.heading = 87.4f; // err = 2.6 > 2.5
    imu.rate = 25.0f;    // test normal PD first
    TEST_ASSERT_TRUE(mc.update(20));

    // Stalled just outside tolerance: err = 2.6, rate = 4.5, kp=0.3 -> out = 0.78 - 0.81 = -0.03
    MotionParams low_kp = params;
    low_kp.kp_turn = 0.3f;
    mc.setParams(low_kp);
    imu.heading = 87.4f;
    imu.rate = 4.5f;
    TEST_ASSERT_TRUE(mc.update(30));
    TEST_ASSERT_EQUAL_INT8(1, motor.last_angular); // Anti-stall nudge keeps +1

    // Inside tolerance & low rate for 6 ticks -> settles
    imu.heading = 89.0f;
    imu.rate = 1.0f;
    for (int i = 0; i < 5; ++i) {
        TEST_ASSERT_TRUE(mc.update(40 + i * 5));
    }
    TEST_ASSERT_FALSE(mc.update(70));
    TEST_ASSERT_FALSE(mc.isActive());
}

void test_motion_turn_timeout_and_trivial_commands() {
    FakeMotorActuator motor;
    FakeHeadingSensor imu;
    MotionParams params{};
    params.turn_timeout_ms = 500;

    MotionController mc(motor, imu, params);
    mc.startDrive(0, 0);
    TEST_ASSERT_FALSE(mc.isActive());

    mc.startTurn(1.0f, 0); // Below 2.5 deg tolerance
    TEST_ASSERT_FALSE(mc.isActive());

    mc.startTurn(-90.0f, 100);
    TEST_ASSERT_TRUE(mc.isActive());
    TEST_ASSERT_TRUE(mc.update(200));
    TEST_ASSERT_LESS_THAN_INT8(0, motor.last_angular);
    TEST_ASSERT_FALSE(mc.update(600)); // Timeout
    TEST_ASSERT_FALSE(mc.isActive());
}

void test_sequencer_basic_steps_and_fire() {
    FakeMotorActuator motor;
    FakeHeadingSensor imu;
    FakeSoundPlayer sfx;
    MotionParams params{};
    params.ms_per_unit = 100;
    MotionController mc(motor, imu, params);
    Sequencer seq(mc, motor, sfx);

    ProgramBuffer buf{};
    buf[0] = {OpCode::Forward, 1, 0};
    buf[1] = {OpCode::GripOpen, 0, 0};
    buf[2] = {OpCode::Fire, 12, 0}; // Clamped to 9 shots
    seq.load(buf, 3);
    seq.start(0);
    TEST_ASSERT_TRUE(seq.isRunning());
    TEST_ASSERT_EQUAL_UINT(0, seq.currentIndex());

    // Advance past Forward (100 ms)
    TEST_ASSERT_TRUE(seq.update(50));
    TEST_ASSERT_TRUE(seq.update(100));
    TEST_ASSERT_EQUAL_UINT(1, seq.currentIndex());
    TEST_ASSERT_EQUAL(1, motor.grip_calls);
    TEST_ASSERT_TRUE(motor.last_grip_open);

    // Advance past GripOpen (500 ms -> 600 ms)
    TEST_ASSERT_TRUE(seq.update(600));
    TEST_ASSERT_EQUAL_UINT(2, seq.currentIndex());

    // Step through 9 Fire shots (every 220 ms from t=600)
    uint32_t t = 600;
    while (seq.isRunning() && t < 5000) {
        seq.update(t);
        t += 50;
    }
    TEST_ASSERT_FALSE(seq.isRunning());
    TEST_ASSERT_EQUAL_UINT(9, sfx.played.size());
    TEST_ASSERT_EQUAL(SoundEffect::FireShot, sfx.played[0]);
}

void test_sequencer_sequential_and_nested_repeats() {
    FakeMotorActuator motor;
    FakeHeadingSensor imu;
    FakeSoundPlayer sfx;
    MotionController mc(motor, imu);
    Sequencer seq(mc, motor, sfx);

    // Sequential repeats:
    // [0] GripOpen, [1] Repeat(2, span=1) -> GripOpen x2
    // [2] GripClose, [3] Repeat(3, span=1) -> GripClose x3
    ProgramBuffer buf{};
    buf[0] = {OpCode::GripOpen, 0, 0};
    buf[1] = {OpCode::Repeat, 2, 1};
    buf[2] = {OpCode::GripClose, 0, 0};
    buf[3] = {OpCode::Repeat, 3, 1};
    seq.load(buf, 4);
    seq.start(0);

    uint32_t t = 0;
    while (seq.isRunning() && t < 10000) {
        seq.update(t);
        t += 500;
    }
    TEST_ASSERT_FALSE(seq.isRunning());
    TEST_ASSERT_EQUAL(5, motor.grip_calls);

    // Nested repeats:
    // [0] GripOpen
    // [1] Repeat(2, span=1)  -> 2x GripOpen
    // [2] Repeat(2, span=2)  -> 2x (2x GripOpen) = 4x GripOpen
    motor.grip_calls = 0;
    ProgramBuffer nested{};
    nested[0] = {OpCode::GripOpen, 0, 0};
    nested[1] = {OpCode::Repeat, 2, 1};
    nested[2] = {OpCode::Repeat, 2, 2};
    seq.load(nested, 3);
    seq.start(0);

    t = 0;
    while (seq.isRunning() && t < 10000) {
        seq.update(t);
        t += 500;
    }
    TEST_ASSERT_FALSE(seq.isRunning());
    TEST_ASSERT_EQUAL(4, motor.grip_calls);
}

void test_sequencer_malformed_repeat_and_stop() {
    FakeMotorActuator motor;
    FakeHeadingSensor imu;
    FakeSoundPlayer sfx;
    MotionController mc(motor, imu);
    Sequencer seq(mc, motor, sfx);

    // Malformed: Repeat at index 0 with span=2, plus trailing Nop
    ProgramBuffer bad{};
    bad[0] = {OpCode::Repeat, 3, 2};
    bad[1] = {OpCode::Nop, 0, 0};
    seq.load(bad, 2);
    seq.start(0);
    TEST_ASSERT_FALSE(seq.isRunning());

    // Stop mid-execution
    ProgramBuffer prog{};
    prog[0] = {OpCode::Pause, 20, 0};
    seq.load(prog, 1);
    seq.start(100);
    TEST_ASSERT_TRUE(seq.isRunning());
    seq.stop();
    TEST_ASSERT_FALSE(seq.isRunning());
    TEST_ASSERT_FALSE(mc.isActive());
}

void test_sequencer_next_command_and_battery_telemetry() {
    FakeMotorActuator motor;
    FakeHeadingSensor imu;
    FakeSoundPlayer sfx;
    MotionParams params{};
    params.ms_per_unit = 200;
    MotionController mc(motor, imu, params);
    Sequencer seq(mc, motor, sfx);

    ProgramBuffer buf{};
    buf[0] = {OpCode::Forward, 1, 0};
    buf[1] = {OpCode::TurnLeft, 90, 0};
    seq.load(buf, 2);
    seq.start(0);

    BatteryInfo batt{};
    batt.pct = 82;
    batt.mv = 4080;
    batt.vbus_mv = 5020;
    batt.charging = true;
    batt.ext_power = true;

    const auto snap0 = captureTelemetry(seq, mc, imu, 50, batt);
    TEST_ASSERT_EQUAL(OpCode::Forward, snap0.op);
    TEST_ASSERT_EQUAL(OpCode::TurnLeft, snap0.next_op);
    TEST_ASSERT_EQUAL_UINT16(90, snap0.next_param);
    TEST_ASSERT_EQUAL_INT8(82, snap0.battery.pct);
    TEST_ASSERT_EQUAL_INT16(4080, snap0.battery.mv);
    TEST_ASSERT_TRUE(snap0.battery.charging);
    TEST_ASSERT_TRUE(snap0.battery.ext_power);

    // Advance to step 1 (final step) -> next_op should be Nop
    TEST_ASSERT_TRUE(seq.update(200));
    const auto snap1 = captureTelemetry(seq, mc, imu, 210, batt);
    TEST_ASSERT_EQUAL(OpCode::TurnLeft, snap1.op);
    TEST_ASSERT_EQUAL(OpCode::Nop, snap1.next_op);
}

void test_motion_and_sequencer_strafe() {
    FakeMotorActuator motor;
    FakeHeadingSensor imu;
    FakeSoundPlayer sfx;
    MotionController mc(motor, imu); // default ms_per_unit = 450, cruise_speed = 45
    Sequencer seq(mc, motor, sfx);

    TEST_ASSERT_EQUAL_UINT32(450, mc.params().ms_per_unit);

    ProgramBuffer buf{};
    buf[0] = {OpCode::StrafeLeft, 1, 0};
    buf[1] = {OpCode::StrafeRight, 1, 0};
    seq.load(buf, 2);
    seq.start(0);

    // During StrafeLeft: linear=0, strafe=-45, heading-hold active
    imu.heading = -5.0f;
    TEST_ASSERT_TRUE(seq.update(200));
    TEST_ASSERT_EQUAL_INT8(0, motor.last_linear);
    TEST_ASSERT_EQUAL_INT8(-45, motor.last_strafe);
    TEST_ASSERT_GREATER_THAN_INT8(0, motor.last_angular);

    const auto tel = mc.telemetry(225);
    TEST_ASSERT_TRUE(tel.active);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.5f, tel.remaining_units);

    // Advance past StrafeLeft (450 ms) into StrafeRight
    imu.heading = 0.0f;
    TEST_ASSERT_TRUE(seq.update(450));
    TEST_ASSERT_EQUAL_UINT(1, seq.currentIndex());
    TEST_ASSERT_TRUE(seq.update(600));
    TEST_ASSERT_EQUAL_INT8(0, motor.last_linear);
    TEST_ASSERT_EQUAL_INT8(45, motor.last_strafe);

    // Finish StrafeRight at 900 ms
    TEST_ASSERT_FALSE(seq.update(900));
    TEST_ASSERT_FALSE(seq.isRunning());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_parse_and_stringify_roundtrip);
    RUN_TEST(test_command_validity);
    RUN_TEST(test_sanitize_program_name);
    RUN_TEST(test_event_log_ring_buffer);
    RUN_TEST(test_motion_drive_and_heading_hold);
    RUN_TEST(test_motion_turn_pd_settle_and_antistall);
    RUN_TEST(test_motion_turn_timeout_and_trivial_commands);
    RUN_TEST(test_sequencer_basic_steps_and_fire);
    RUN_TEST(test_sequencer_sequential_and_nested_repeats);
    RUN_TEST(test_sequencer_malformed_repeat_and_stop);
    RUN_TEST(test_sequencer_next_command_and_battery_telemetry);
    RUN_TEST(test_motion_and_sequencer_strafe);
    return UNITY_END();
}
