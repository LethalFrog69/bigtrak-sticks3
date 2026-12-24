#pragma once

#include <cstddef>
#include <cstdint>

#include "controller/audio_pcm5101.h"
#include "controller/display_lgfx.h"
#include "controller/espnow_client.h"
#include "controller/power_batt.h"
#include "controller/preset_store.h"
#include "controller/touch_cst3530.h"
#include "core/command.h"

namespace bigtrak::ctrl {

enum class UiTab : uint8_t {
    Keypad  = 0,
    Kid     = 1,
    Presets = 2,
    Compass = 3
};

class BigTrakUi {
public:
    static constexpr std::size_t kKidMaxSteps = 6;

    bool begin(DisplayLgfx& display,
               EspNowClient& espnow,
               AudioPcm5101& audio,
               PowerBatt& power,
               PresetStore& presets);

    void handleTouch(const TouchPoint& pt, uint32_t now_ms);
    void render(uint32_t now_ms, bool force = false);

    std::size_t programLength() const noexcept { return prog_len_; }
    UiTab activeTab() const noexcept { return tab_; }
    bool consumeSleepRequest() noexcept {
        const bool v = sleep_requested_;
        sleep_requested_ = false;
        return v;
    }

private:
    DisplayLgfx* display_{nullptr};
    EspNowClient* espnow_{nullptr};
    AudioPcm5101* audio_{nullptr};
    PowerBatt* power_{nullptr};
    PresetStore* presets_{nullptr};

    LGFX_Sprite canvas_;
    bool sprite_ok_{false};
    bool dirty_{true};
    bool sleep_requested_{false};
    uint32_t last_render_ms_{0};

    UiTab tab_{UiTab::Keypad};
    ProgramBuffer prog_{};
    std::size_t prog_len_{0};
    bool kid_grip_next_open_{false};
    bool digit_fresh_{true};

    int16_t flash_btn_id_{-1};
    uint32_t flash_until_ms_{0};

    char toast_[28]{};
    uint32_t toast_until_ms_{0};

    void showToast(const char* msg, uint32_t now_ms, uint32_t duration_ms = 1400);
    void appendCommand(OpCode op, uint16_t param, uint8_t aux, uint32_t now_ms, bool allow_coalesce = false);
    void applyDigit(uint8_t digit, uint32_t now_ms);
    void deleteLast();
    void clearProgram(uint32_t now_ms);
    void sendGo(uint32_t now_ms);
    void sendStop(uint32_t now_ms);
    void triggerFlash(int16_t btn_id, uint32_t now_ms);

    void handleTopBarTouch(int16_t x, int16_t y, uint32_t now_ms);
    void handleKeypadTouch(int16_t x, int16_t y, uint32_t now_ms);
    void handleKidTouch(int16_t x, int16_t y, uint32_t now_ms);
    void handlePresetsTouch(int16_t x, int16_t y, uint32_t now_ms);
    void handleCompassTouch(int16_t x, int16_t y, uint32_t now_ms);

    void drawReadoutBar(uint32_t now_ms);
    void drawKeypadTab(uint32_t now_ms);
    void drawKidTab(uint32_t now_ms);
    void drawPresetsTab(uint32_t now_ms);
    void drawCompassTab(uint32_t now_ms);
    void drawRetroKey(int x, int y, int w, int h, const char* label,
                      uint32_t fill, uint32_t text_col,
                      bool flashed, uint8_t text_size = 1);
    void drawArrowKey(int x, int y, int w, int h, int dir, bool flashed);
};

} // namespace bigtrak::ctrl
