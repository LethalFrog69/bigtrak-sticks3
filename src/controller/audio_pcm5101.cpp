#include "controller/audio_pcm5101.h"

#include <Arduino.h>
#include <ESP_I2S.h>
#include <algorithm>
#include <array>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "controller/board_pins.h"

namespace bigtrak::ctrl {

namespace {
constexpr uint32_t kSampleRate = 22050;
I2SClass g_i2s;
} // namespace

bool AudioPcm5101::begin() {
    g_i2s.setPins(pins::kI2sBclk, pins::kI2sLrc, pins::kI2sDout);
    if (!g_i2s.begin(I2S_MODE_STD, kSampleRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
        Serial.println("[AUDIO] PCM5101A I2S begin failed");
        return false;
    }
    ready_ = true;
    xTaskCreatePinnedToCore(audioTask, "CtrlAudio", 4096, this, 1, nullptr, 0);
    Serial.println("[AUDIO] PCM5101A I2S ready");
    return true;
}

void AudioPcm5101::play(CtrlTone tone) noexcept {
    if (!ready_ || muted_.load() || tone == CtrlTone::None) {
        return;
    }
    pending_tone_.store(static_cast<uint8_t>(tone));
}

void AudioPcm5101::writeToneSamples(uint16_t freq_hz, uint16_t duration_ms, int16_t amp) {
    if (!ready_ || freq_hz == 0 || duration_ms == 0) {
        return;
    }
    const uint32_t total_frames = (kSampleRate * duration_ms) / 1000U;
    const uint32_t half_period  = std::max<uint32_t>(1U, kSampleRate / (2U * freq_hz));
    const uint32_t fade_frames  = std::min<uint32_t>(total_frames / 4U, 160U);

    std::array<int16_t, 256> stereo_buf{}; // 128 stereo frames
    uint32_t frame = 0;
    while (frame < total_frames) {
        const uint32_t chunk = std::min<uint32_t>(128U, total_frames - frame);
        for (uint32_t i = 0; i < chunk; ++i) {
            const uint32_t f = frame + i;
            int32_t sample = ((f / half_period) & 1U) ? amp : -amp;
            if (fade_frames > 0 && f + fade_frames >= total_frames) {
                const uint32_t rem = total_frames - f;
                sample = (sample * static_cast<int32_t>(rem)) / static_cast<int32_t>(fade_frames);
            }
            stereo_buf[2 * i]     = static_cast<int16_t>(sample);
            stereo_buf[2 * i + 1] = static_cast<int16_t>(sample);
        }
        g_i2s.write(reinterpret_cast<const uint8_t*>(stereo_buf.data()), chunk * 4U);
        frame += chunk;
    }
}

void AudioPcm5101::writeSilenceMs(uint16_t duration_ms) {
    if (!ready_ || duration_ms == 0) {
        return;
    }
    const uint32_t total_frames = (kSampleRate * duration_ms) / 1000U;
    const std::array<int16_t, 256> zeros{};
    uint32_t frame = 0;
    while (frame < total_frames) {
        const uint32_t chunk = std::min<uint32_t>(128U, total_frames - frame);
        g_i2s.write(reinterpret_cast<const uint8_t*>(zeros.data()), chunk * 4U);
        frame += chunk;
    }
}

void AudioPcm5101::playToneBlocking(CtrlTone tone) {
    constexpr int16_t kAmp = 3200;
    switch (tone) {
        case CtrlTone::KeyClick:
            writeToneSamples(1200, 22, kAmp);
            break;
        case CtrlTone::Go:
            writeToneSamples(523, 55, kAmp);
            writeToneSamples(659, 55, kAmp);
            writeToneSamples(784, 80, kAmp);
            break;
        case CtrlTone::Stop:
            writeToneSamples(620, 60, kAmp);
            writeToneSamples(380, 95, kAmp);
            break;
        case CtrlTone::Fire:
            writeToneSamples(1500, 30, kAmp);
            writeToneSamples(950, 35, kAmp);
            writeToneSamples(600, 45, kAmp);
            break;
        case CtrlTone::Error:
            writeToneSamples(260, 110, kAmp);
            break;
        case CtrlTone::Preset:
            writeToneSamples(880, 40, kAmp);
            writeToneSamples(1175, 60, kAmp);
            break;
        case CtrlTone::LinkUp:
            writeToneSamples(659, 45, kAmp);
            writeToneSamples(988, 65, kAmp);
            break;
        default:
            break;
    }
    writeSilenceMs(15);
}

void AudioPcm5101::audioTask(void* arg) {
    auto* self = static_cast<AudioPcm5101*>(arg);
    for (;;) {
        const uint8_t raw = self->pending_tone_.exchange(0);
        if (raw != 0) {
            self->playToneBlocking(static_cast<CtrlTone>(raw));
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

} // namespace bigtrak::ctrl
