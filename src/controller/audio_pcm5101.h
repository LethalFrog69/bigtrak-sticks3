#pragma once

#include <atomic>
#include <cstdint>

namespace bigtrak::ctrl {

enum class CtrlTone : uint8_t {
    None = 0,
    KeyClick,
    Go,
    Stop,
    Fire,
    Error,
    Preset,
    LinkUp
};

class AudioPcm5101 {
public:
    bool begin();
    void play(CtrlTone tone) noexcept;
    void setMuted(bool muted) noexcept { muted_.store(muted); }
    bool isMuted() const noexcept { return muted_.load(); }

private:
    std::atomic<bool> muted_{false};
    std::atomic<uint8_t> pending_tone_{0};
    bool ready_{false};

    static void audioTask(void* arg);
    void playToneBlocking(CtrlTone tone);
    void writeToneSamples(uint16_t freq_hz, uint16_t duration_ms, int16_t amp);
    void writeSilenceMs(uint16_t duration_ms);
};

} // namespace bigtrak::ctrl
