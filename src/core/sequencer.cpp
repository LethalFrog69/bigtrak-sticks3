#include "core/sequencer.h"

#include <algorithm>

namespace bigtrak::core {

void Sequencer::load(const ProgramBuffer& buf, std::size_t length) noexcept {
    stop();
    length_ = std::min(length, kMaxProgramLength);
    for (std::size_t i = 0; i < length_; ++i) {
        buffer_[i] = buf[i];
    }
}

void Sequencer::start(uint32_t now_ms) noexcept {
    if (length_ == 0) {
        return;
    }
    index_ = 0;
    running_ = true;
    step_active_ = false;
    in_pause_ = false;
    fire_shots_left_ = 0;
    repeat_remaining_.fill(0);
    repeat_entered_.fill(false);
    beginCurrentStep(now_ms);
}

void Sequencer::stop() noexcept {
    running_ = false;
    step_active_ = false;
    in_pause_ = false;
    fire_shots_left_ = 0;
    repeat_remaining_.fill(0);
    repeat_entered_.fill(false);
    motion_.stop();
}

void Sequencer::beginCurrentStep(uint32_t now_ms) {
    for (std::size_t transitions = 0; transitions < kMaxImmediateTransitions; ++transitions) {
        if (index_ >= length_) {
            stop();
            return;
        }

        const Command& cmd = buffer_[index_];
        step_active_ = true;
        in_pause_ = false;
        fire_shots_left_ = 0;

        switch (cmd.op) {
            case OpCode::Forward:
                motion_.startDrive(static_cast<int16_t>(cmd.param), now_ms);
                if (motion_.isActive()) {
                    return;
                }
                ++index_;
                break;

            case OpCode::Reverse:
                motion_.startDrive(-static_cast<int16_t>(cmd.param), now_ms);
                if (motion_.isActive()) {
                    return;
                }
                ++index_;
                break;

            case OpCode::StrafeLeft:
                motion_.startStrafe(-static_cast<int16_t>(cmd.param), now_ms);
                if (motion_.isActive()) {
                    return;
                }
                ++index_;
                break;

            case OpCode::StrafeRight:
                motion_.startStrafe(static_cast<int16_t>(cmd.param), now_ms);
                if (motion_.isActive()) {
                    return;
                }
                ++index_;
                break;

            case OpCode::TurnLeft:
                motion_.startTurn(static_cast<float>(cmd.param), now_ms);
                if (motion_.isActive()) {
                    return;
                }
                ++index_;
                break;

            case OpCode::TurnRight:
                motion_.startTurn(-static_cast<float>(cmd.param), now_ms);
                if (motion_.isActive()) {
                    return;
                }
                ++index_;
                break;

            case OpCode::Pause:
                in_pause_ = true;
                pause_end_ms_ = now_ms + (static_cast<uint32_t>(cmd.param) * 100UL);
                return;

            case OpCode::Fire: {
                const uint8_t shots = static_cast<uint8_t>(std::max<uint16_t>(1, std::min<uint16_t>(cmd.param, 9)));
                fire_shots_left_ = shots;
                next_fire_ms_ = now_ms;
                in_pause_ = true;
                pause_end_ms_ = now_ms + (static_cast<uint32_t>(shots) * 220UL);
                return;
            }

            case OpCode::GripOpen:
                rover_.setGripper(true, static_cast<uint8_t>(cmd.param));
                in_pause_ = true;
                pause_end_ms_ = now_ms + 500UL;
                return;

            case OpCode::GripClose:
                rover_.setGripper(false, static_cast<uint8_t>(cmd.param));
                in_pause_ = true;
                pause_end_ms_ = now_ms + 500UL;
                return;

            case OpCode::Repeat: {
                const std::size_t span = std::max<std::size_t>(1, cmd.aux);
                if (!repeat_entered_[index_]) {
                    if (cmd.param > 1 && index_ >= span) {
                        repeat_entered_[index_] = true;
                        repeat_remaining_[index_] = static_cast<uint8_t>(std::min<uint16_t>(cmd.param - 1, 255));
                    } else {
                        ++index_;
                        break;
                    }
                }

                if (repeat_remaining_[index_] > 0 && index_ >= span) {
                    --repeat_remaining_[index_];
                    const std::size_t target = index_ - span;
                    for (std::size_t j = target; j < index_; ++j) {
                        repeat_entered_[j] = false;
                        repeat_remaining_[j] = 0;
                    }
                    index_ = target;
                } else {
                    repeat_entered_[index_] = false;
                    repeat_remaining_[index_] = 0;
                    ++index_;
                }
                break;
            }

            case OpCode::Nop:
            default:
                ++index_;
                break;
        }
    }

    // Safety guard against malformed zero-duration/repeat loops
    stop();
}

bool Sequencer::update(uint32_t now_ms) {
    if (!running_) {
        return false;
    }

    if (step_active_) {
        if (in_pause_) {
            if (fire_shots_left_ > 0 && static_cast<int32_t>(now_ms - next_fire_ms_) >= 0) {
                sfx_.play(SoundEffect::FireShot, now_ms);
                --fire_shots_left_;
                next_fire_ms_ = now_ms + 220UL;
            }
            if (static_cast<int32_t>(now_ms - pause_end_ms_) >= 0) {
                in_pause_ = false;
                step_active_ = false;
                fire_shots_left_ = 0;
            }
        } else {
            if (!motion_.update(now_ms)) {
                step_active_ = false;
            }
        }
    }

    if (!step_active_) {
        ++index_;
        if (index_ >= length_) {
            stop();
            return false;
        }
        beginCurrentStep(now_ms);
    }

    return running_;
}

} // namespace bigtrak::core
