#pragma once

#include <cstdint>

namespace bigtrak::core {

enum class SoundEffect : uint8_t {
    None = 0,
    KeyPress,
    Go,
    Clear,
    Error,
    FireShot
};

class IMotorActuator {
public:
    virtual ~IMotorActuator() = default;
    virtual void drive(int8_t linear, int8_t angular, int8_t strafe = 0) = 0;
    virtual void setGripper(bool open, uint8_t angle_override_deg = 0) = 0;
    virtual void stop() = 0;
};

class IHeadingSensor {
public:
    virtual ~IHeadingSensor() = default;
    virtual void resetHeading() noexcept = 0;
    [[nodiscard]] virtual float headingDeg() const noexcept = 0;
    [[nodiscard]] virtual float yawRateDps() const noexcept = 0;
};

class ISoundPlayer {
public:
    virtual ~ISoundPlayer() = default;
    virtual void play(SoundEffect fx, uint32_t now_ms) noexcept = 0;
};

} // namespace bigtrak::core
