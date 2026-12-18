#include "ui/hud.h"

#include <M5Unified.h>
#include <WiFi.h>
#include <algorithm>
#include <cstdio>

#include "core/command.h"

namespace bigtrak::ui {

void Hud::begin() {
    canvas_.setPsram(true);
    canvas_.setColorDepth(16);
    ready_ = canvas_.createSprite(M5.Display.width(), M5.Display.height());
}

void Hud::drawStatus(const char* status_line,
                     const core::TelemetrySnapshot& s,
                     const char* ap_ssid,
                     bool estop,
                     bool muted) {
    if (!ready_) {
        return;
    }

    const int w = canvas_.width();
    const int h = canvas_.height();

    uint16_t bar_col = TFT_DARKGREEN;
    if (estop) {
        bar_col = TFT_RED;
    } else if (s.running) {
        bar_col = TFT_ORANGE;
    }
#if defined(DISABLE_MOTORS) || defined(DRY_RUN)
    if (!estop && !s.running) {
        bar_col = TFT_NAVY;
    }
#endif

    canvas_.fillSprite(TFT_BLACK);

    canvas_.fillRect(0, 0, w, 20, bar_col);
    canvas_.setTextColor(TFT_WHITE, bar_col);
    canvas_.setTextSize(1);
    canvas_.setCursor(6, 6);
#if defined(DISABLE_MOTORS) || defined(DRY_RUN)
    canvas_.printf("BIG TRAK [BENCH:%s]", status_line);
#else
    canvas_.printf("BIG TRAK [%s]", status_line);
#endif
    if (muted) {
        canvas_.setCursor(w - 30, 6);
        canvas_.print("MUTE");
    }

    canvas_.setTextColor(TFT_GREEN, TFT_BLACK);
    if (s.running && s.length > 0) {
        canvas_.setTextSize(2);
        canvas_.setCursor(6, 30);
        canvas_.printf("%s %u", opToString(s.op), s.param);

        canvas_.setTextSize(1);
        canvas_.setCursor(6, 54);
        if (s.is_turn) {
            canvas_.printf("STEP %u/%u | REM %+5.1f deg",
                           static_cast<unsigned>(s.step + 1),
                           static_cast<unsigned>(s.length),
                           s.rem_deg);
        } else {
            canvas_.printf("STEP %u/%u | REM %.2f len",
                           static_cast<unsigned>(s.step + 1),
                           static_cast<unsigned>(s.length),
                           s.rem_units);
        }

        const int bar_w = w - 12;
        const int fill_w = static_cast<int>(
            (static_cast<float>(s.step + 1) / static_cast<float>(s.length)) * bar_w
        );
        canvas_.drawRect(6, 70, bar_w, 8, TFT_DARKGREY);
        canvas_.fillRect(7, 71, std::max(0, fill_w - 2), 6, TFT_GREEN);
    } else {
        canvas_.setTextSize(2);
        canvas_.setCursor(6, 34);
        canvas_.print(estop ? "E-STOP" : "READY");
        canvas_.setTextSize(1);
        canvas_.setCursor(6, 60);
        canvas_.print(ap_ssid ? ap_ssid : "");
    }

    canvas_.drawFastHLine(0, h - 18, w, TFT_DARKGREY);
    canvas_.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    canvas_.setTextSize(1);
    canvas_.setCursor(6, h - 12);
    char ip_buf[20] = "BOOTING";
    if ((WiFi.getMode() & WIFI_MODE_AP) != 0) {
        const IPAddress ip = WiFi.softAPIP();
        std::snprintf(ip_buf, sizeof(ip_buf), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    }
    canvas_.printf("HDG %+5.1f  %s", s.heading_deg, ip_buf);

    canvas_.pushSprite(&M5.Display, 0, 0);
}

} // namespace bigtrak::ui
