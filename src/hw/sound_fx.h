#pragma once

#include <atomic>
#include <cstdint>

#include "core/interfaces.h"

namespace bigtrak::hw {

using core::SoundEffect;

class SoundFx final : public core::ISoundPlayer {
public:
    bool begin(uint8_t volume = 128) noexcept;
    void play(SoundEffect fx, uint32_t now_ms) noexcept override;
    void update(uint32_t now_ms) noexcept;

    void setMuted(bool muted) noexcept { muted_.store(muted, std::memory_order_release); }
    [[nodiscard]] bool isMuted() const noexcept { return muted_.load(std::memory_order_acquire); }

private:
    SoundEffect active_{SoundEffect::None};
    uint8_t step_{0};
    uint32_t next_step_ms_{0};
    std::atomic<uint8_t> pending_fx_{0};
    std::atomic<bool> muted_{false};
};

} // namespace bigtrak::hw
