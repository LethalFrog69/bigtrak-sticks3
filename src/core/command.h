#pragma once

#include <array>
#include <cstdint>
#include <cstring>

namespace bigtrak {

enum class OpCode : uint8_t {
    Nop = 0,
    Forward,    // param = distance units (1 unit = 1 rover length)
    Reverse,    // param = distance units
    TurnLeft,   // param = angle in degrees (e.g. 45, 90, 180)
    TurnRight,  // param = angle in degrees
    Pause,      // param = tenths of a second (e.g. 10 = 1.0 s)
    Fire,       // param = shot count (1..9)
    Repeat,     // param = count (loops previous `aux` instructions)
    GripOpen,   // param = optional angle override (0 = use calibrated open angle)
    GripClose,  // param = optional angle override (0 = use calibrated close angle)
    StrafeLeft, // param = distance units (mecanum slide left)
    StrafeRight // param = distance units (mecanum slide right)
};

struct Command {
    OpCode op{OpCode::Nop};
    uint16_t param{0};
    uint8_t aux{0};

    constexpr bool isValid() const noexcept {
        return op != OpCode::Nop;
    }
};

constexpr std::size_t kMaxProgramLength = 32;
using ProgramBuffer = std::array<Command, kMaxProgramLength>;

inline const char* opToString(OpCode op) noexcept {
    switch (op) {
        case OpCode::Forward:   return "FWD";
        case OpCode::Reverse:   return "REV";
        case OpCode::TurnLeft:  return "TURN_L";
        case OpCode::TurnRight: return "TURN_R";
        case OpCode::Pause:     return "PAUSE";
        case OpCode::Fire:      return "FIRE";
        case OpCode::Repeat:    return "REPEAT";
        case OpCode::GripOpen:    return "GRIP_OPEN";
        case OpCode::GripClose:   return "GRIP_CLOSE";
        case OpCode::StrafeLeft:  return "STRAFE_L";
        case OpCode::StrafeRight: return "STRAFE_R";
        default:                  return "NOP";
    }
}

inline OpCode parseOp(const char* s) noexcept {
    if (!s) return OpCode::Nop;
    if (std::strcmp(s, "FWD") == 0)        return OpCode::Forward;
    if (std::strcmp(s, "REV") == 0)        return OpCode::Reverse;
    if (std::strcmp(s, "TURN_L") == 0)     return OpCode::TurnLeft;
    if (std::strcmp(s, "TURN_R") == 0)     return OpCode::TurnRight;
    if (std::strcmp(s, "PAUSE") == 0)      return OpCode::Pause;
    if (std::strcmp(s, "FIRE") == 0)       return OpCode::Fire;
    if (std::strcmp(s, "REPEAT") == 0)     return OpCode::Repeat;
    if (std::strcmp(s, "GRIP_OPEN") == 0)  return OpCode::GripOpen;
    if (std::strcmp(s, "GRIP_CLOSE") == 0) return OpCode::GripClose;
    if (std::strcmp(s, "STRAFE_L") == 0)   return OpCode::StrafeLeft;
    if (std::strcmp(s, "STRAFE_R") == 0)   return OpCode::StrafeRight;
    return OpCode::Nop;
}

} // namespace bigtrak
