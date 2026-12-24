#include <Arduino.h>
#include <Wire.h>
#include <cstring>

#include "controller/audio_pcm5101.h"
#include "controller/board_pins.h"
#include "controller/display_lgfx.h"
#include "controller/espnow_client.h"
#include "controller/power_batt.h"
#include "controller/preset_store.h"
#include "controller/touch_cst3530.h"
#include "controller/ui_bigtrak.h"

namespace {

bigtrak::ctrl::PowerBatt g_power;
bigtrak::ctrl::DisplayLgfx g_display;
bigtrak::ctrl::TouchCst3530 g_touch;
bigtrak::ctrl::AudioPcm5101 g_audio;
bigtrak::ctrl::PresetStore g_presets;
bigtrak::ctrl::EspNowClient g_espnow;
bigtrak::ctrl::BigTrakUi g_ui;

char g_repl_buf[64]{};
std::size_t g_repl_len = 0;

bool g_charge_sleep = false;

void enterChargeSleep() {
    if (g_charge_sleep) {
        return;
    }
    g_charge_sleep = true;
    Serial.println("[PWR] Entering low-power charge sleep (tap screen or PWR to wake)");
    g_display.setBrightness(0);
    g_espnow.stop();
    setCpuFrequencyMhz(80);
}

void exitChargeSleep() {
    if (!g_charge_sleep) {
        return;
    }
    g_charge_sleep = false;
    setCpuFrequencyMhz(240);
    g_espnow.begin();
    g_display.setBrightness(220);
    g_audio.play(bigtrak::ctrl::CtrlTone::LinkUp);
    g_ui.render(millis(), true);
    Serial.println("[PWR] Woke from charge sleep");
}

void handleReplLine(const char* line) {
    if (!line || line[0] == '\0') {
        return;
    }
    const uint32_t now_ms = millis();
    if (std::strcmp(line, "status") == 0) {
        const auto cb = g_power.battery();
        const auto& t = g_espnow.telemetry();
        Serial.printf("[CTRL] link=%d age=%lums touch=%d pwr_key=%d ctrl_batt=%d%%(%dmV %s dV=%+dmV) rover_batt=%d%%(%dmV) hdg=%.1f prog=%u\n",
                      g_espnow.isConnected(now_ms) ? 1 : 0,
                      static_cast<unsigned long>(g_espnow.lastRxAgeMs(now_ms)),
                      g_touch.isDetected() ? 1 : 0,
                      g_power.powerKeyDown() ? 1 : 0,
                      static_cast<int>(cb.pct),
                      static_cast<int>(cb.mv),
                      bigtrak::ctrl::PowerBatt::chargeStateStr(cb.state),
                      static_cast<int>(cb.delta_mv),
                      static_cast<int>(t.battery.pct),
                      static_cast<int>(t.battery.mv),
                      static_cast<double>(t.heading_deg),
                      static_cast<unsigned>(g_ui.programLength()));
    } else if (std::strcmp(line, "ping") == 0) {
        g_espnow.sendAction(bigtrak::core::EspNowAction::Ping, 0, now_ms);
        Serial.println("[CTRL] Ping sent");
    } else if (std::strcmp(line, "stop") == 0) {
        g_espnow.sendAction(bigtrak::core::EspNowAction::Stop, 0, now_ms);
        Serial.println("[CTRL] Stop sent");
    } else if (std::strcmp(line, "beep") == 0) {
        g_audio.play(bigtrak::ctrl::CtrlTone::Go);
        Serial.println("[CTRL] Beep queued");
    } else if (std::strcmp(line, "sleep") == 0) {
        if (g_charge_sleep) {
            exitChargeSleep();
        } else {
            enterChargeSleep();
        }
    } else if (std::strcmp(line, "i2c") == 0) {
        Serial.println("[CTRL] Scanning Wire1 (touch bus)...");
        for (uint8_t a = 1; a < 127; ++a) {
            Wire1.beginTransmission(a);
            if (Wire1.endTransmission() == 0) {
                Serial.printf("[CTRL] Wire1 found 0x%02X\n", a);
            }
        }
    }
}

void pollRepl() {
    while (Serial.available()) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\r') continue;
        if (c != '\n') {
            if (g_repl_len + 1 < sizeof(g_repl_buf)) {
                g_repl_buf[g_repl_len++] = c;
            }
            continue;
        }
        g_repl_buf[g_repl_len] = '\0';
        handleReplLine(g_repl_buf);
        g_repl_len = 0;
    }
}

} // namespace

void setup() {
    g_power.begin(); // Latch kPowerHold HIGH immediately for battery operation
    Serial.begin(115200);

    g_display.init();
    g_display.setRotation(0); // Portrait 240x320
    g_display.setBrightness(220);

    g_touch.begin();
    g_audio.begin();
    g_presets.begin();
    g_espnow.begin();

    const bool ui_ok = g_ui.begin(g_display, g_espnow, g_audio, g_power, g_presets);
    Serial.printf("[CTRL] BigTrak 2.8 V2 Controller ready (sprite=%d)\n", ui_ok ? 1 : 0);
    g_ui.render(millis(), true);
}

void loop() {
    const uint32_t now_ms = millis();
    pollRepl();

    g_power.update(now_ms);
    if (g_power.consumePowerKeyPressedEvent()) {
        if (g_charge_sleep) {
            exitChargeSleep();
        } else {
            g_audio.play(bigtrak::ctrl::CtrlTone::Stop);
            delay(120);
            enterChargeSleep();
        }
        return;
    }
    if (g_power.powerKeyHeldOff()) {
        g_audio.play(bigtrak::ctrl::CtrlTone::Stop);
        delay(160);
        if (!g_power.powerOff()) {
            enterChargeSleep();
        }
        return;
    }

    if (g_charge_sleep) {
        const auto pt = g_touch.poll(now_ms);
        if (pt.just_pressed) {
            exitChargeSleep();
        } else {
            delay(50);
        }
        return;
    }

    g_espnow.update(now_ms);
    if (g_espnow.consumeLinkUpEvent()) {
        g_audio.play(bigtrak::ctrl::CtrlTone::LinkUp);
    }

    const auto pt = g_touch.poll(now_ms);
    g_ui.handleTouch(pt, now_ms);
    if (g_ui.consumeSleepRequest()) {
        enterChargeSleep();
        return;
    }
    g_ui.render(now_ms);

    delay(5);
}
