#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/command.h"
#include "core/interfaces.h"
#include "core/motion_controller.h"

namespace bigtrak::core {

class Sequencer {
public:
    Sequencer(MotionController& motion, IMotorActuator& rover, ISoundPlayer& sfx) noexcept
        : motion_(motion), rover_(rover), sfx_(sfx) {}

    void load(const ProgramBuffer& buf, std::size_t length) noexcept;
    void start(uint32_t now_ms) noexcept;
    void stop() noexcept;

    bool update(uint32_t now_ms);

    [[nodiscard]] bool isRunning() const noexcept { return running_; }
    [[nodiscard]] std::size_t currentIndex() const noexcept { return index_; }
    [[nodiscard]] std::size_t length() const noexcept { return length_; }

    [[nodiscard]] const Command& currentCommand() const noexcept {
        static constexpr Command kNop{};
        return (running_ && index_ < length_) ? buffer_[index_] : kNop;
    }

    [[nodiscard]] const Command& nextCommand() const noexcept {
        static constexpr Command kNop{};
        return (running_ && (index_ + 1) < length_) ? buffer_[index_ + 1] : kNop;
    }

private:
    static constexpr std::size_t kMaxImmediateTransitions = 64;

    MotionController& motion_;
    IMotorActuator& rover_;
    ISoundPlayer& sfx_;
    ProgramBuffer buffer_{};
    std::size_t length_{0};
    std::size_t index_{0};

    bool running_{false};
    bool step_active_{false};
    bool in_pause_{false};
    uint32_t pause_end_ms_{0};

    uint8_t fire_shots_left_{0};
    uint32_t next_fire_ms_{0};

    std::array<uint8_t, kMaxProgramLength> repeat_remaining_{};
    std::array<bool, kMaxProgramLength> repeat_entered_{};

    void beginCurrentStep(uint32_t now_ms);
};

} // namespace bigtrak::core
