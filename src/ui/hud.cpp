#include "ui/hud.h"

#include <M5Unified.h>
#include <WiFi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/command.h"

namespace bigtrak::ui {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr uint16_t kCardBg     = 0x10A2; // dark slate
constexpr uint16_t kCardBorder = 0x31A6;
constexpr uint16_t kMutedGrey  = 0x7BEF;
constexpr uint16_t kSkyBlue    = 0x3DDF;
constexpr uint16_t kAmber      = 0xFD20;

void drawThickArc(M5Canvas& c, int cx, int cy, int r, float deg_start, float deg_end, uint16_t col) {
    constexpr int kSegs = 20;
    for (int dr = -1; dr <= 1; ++dr) {
        const int rr = r + dr;
        int prev_x = 0;
        int prev_y = 0;
        for (int s = 0; s <= kSegs; ++s) {
            const float deg = deg_start + (deg_end - deg_start) * (static_cast<float>(s) / kSegs);
            const float rad = deg * (kPi / 180.0f);
            const int px = cx + static_cast<int>(std::lround(std::sin(rad) * rr));
            const int py = cy - static_cast<int>(std::lround(std::cos(rad) * rr));
            if (s > 0) {
                c.drawLine(prev_x, prev_y, px, py, col);
            }
            prev_x = px;
            prev_y = py;
        }
    }
}

void drawBatteryWidget(M5Canvas& c, int x, int y, uint16_t bg_col, const bigtrak::core::BatteryInfo& b) {
    const int pct = (b.pct >= 0) ? std::clamp<int>(b.pct, 0, 100) : -1;
    uint16_t fill_col = TFT_GREEN;
    if (pct < 0) {
        fill_col = kMutedGrey;
    } else if (pct < 20) {
        fill_col = TFT_RED;
    } else if (pct < 50) {
        fill_col = kAmber;
    }

    // Battery outline (22x11) + right terminal nub
    c.drawRoundRect(x, y, 22, 11, 2, TFT_WHITE);
    c.fillRect(x + 22, y + 3, 2, 5, TFT_WHITE);

    if (pct >= 0) {
        const int fill_w = std::max(1, (18 * pct) / 100);
        c.fillRect(x + 2, y + 2, fill_w, 7, fill_col);
    }

    // Tiny lightning bolt if charging
    if (b.charging) {
        c.fillTriangle(x + 11, y + 1, x + 7, y + 6, x + 11, y + 6, TFT_YELLOW);
        c.fillTriangle(x + 10, y + 5, x + 14, y + 5, x + 10, y + 10, TFT_YELLOW);
    }

    c.setTextColor(TFT_WHITE, bg_col);
    c.setTextSize(1);
    c.setCursor(x + 27, y + 2);
    if (pct >= 0) {
        c.printf("%3d%%", pct);
    } else {
        c.print(" --%");
    }
}

void drawMuteIcon(M5Canvas& c, int x, int y) {
    // Small speaker + X
    c.fillRect(x, y + 3, 3, 5, TFT_YELLOW);
    c.fillTriangle(x + 3, y + 3, x + 7, y, x + 7, y + 10, TFT_YELLOW);
    c.drawLine(x + 9, y + 2, x + 13, y + 8, TFT_RED);
    c.drawLine(x + 13, y + 2, x + 9, y + 8, TFT_RED);
}

void drawOpIcon(M5Canvas& c, bigtrak::OpCode op, int x, int y, int size) {
    c.fillRoundRect(x, y, size, size, 10, kCardBg);
    c.drawRoundRect(x, y, size, size, 10, kCardBorder);

    const int cx = x + size / 2;
    const int cy = y + size / 2;

    switch (op) {
        case bigtrak::OpCode::Forward:
            c.fillTriangle(cx, cy - 22, cx - 18, cy - 2, cx + 18, cy - 2, TFT_GREEN);
            c.fillRect(cx - 7, cy - 2, 14, 22, TFT_GREEN);
            break;

        case bigtrak::OpCode::Reverse:
            c.fillRect(cx - 7, cy - 20, 14, 22, TFT_CYAN);
            c.fillTriangle(cx, cy + 22, cx - 18, cy + 2, cx + 18, cy + 2, TFT_CYAN);
            break;

        case bigtrak::OpCode::StrafeLeft:
            c.fillTriangle(cx - 22, cy, cx - 2, cy - 18, cx - 2, cy + 18, TFT_CYAN);
            c.fillRect(cx - 2, cy - 7, 22, 14, TFT_CYAN);
            break;

        case bigtrak::OpCode::StrafeRight:
            c.fillRect(cx - 20, cy - 7, 22, 14, TFT_CYAN);
            c.fillTriangle(cx + 22, cy, cx + 2, cy - 18, cx + 2, cy + 18, TFT_CYAN);
            break;

        case bigtrak::OpCode::TurnLeft:
            drawThickArc(c, cx + 2, cy + 2, 18, -120.0f, 120.0f, kAmber);
            // Arrowhead pointing left/CCW at top
            c.fillTriangle(cx - 8, cy - 16, cx + 4, cy - 24, cx + 4, cy - 8, kAmber);
            break;

        case bigtrak::OpCode::TurnRight:
            drawThickArc(c, cx - 2, cy + 2, 18, -120.0f, 120.0f, kAmber);
            // Arrowhead pointing right/CW at top
            c.fillTriangle(cx + 8, cy - 16, cx - 4, cy - 24, cx - 4, cy - 8, kAmber);
            break;

        case bigtrak::OpCode::GripOpen:
            // Outward jaws <  >
            c.fillTriangle(cx - 22, cy, cx - 8, cy - 14, cx - 8, cy + 14, kSkyBlue);
            c.fillTriangle(cx + 22, cy, cx + 8, cy - 14, cx + 8, cy + 14, kSkyBlue);
            c.fillRect(cx - 3, cy - 12, 2, 24, kMutedGrey);
            c.fillRect(cx + 1, cy - 12, 2, 24, kMutedGrey);
            break;

        case bigtrak::OpCode::GripClose:
            // Inward jaws >|<
            c.fillTriangle(cx - 6, cy, cx - 20, cy - 14, cx - 20, cy + 14, kSkyBlue);
            c.fillTriangle(cx + 6, cy, cx + 20, cy - 14, cx + 20, cy + 14, kSkyBlue);
            c.fillRect(cx - 1, cy - 14, 2, 28, TFT_WHITE);
            break;

        case bigtrak::OpCode::Fire:
            c.drawCircle(cx, cy, 18, TFT_RED);
            c.drawCircle(cx, cy, 10, kAmber);
            c.fillCircle(cx, cy, 4, TFT_YELLOW);
            c.drawLine(cx - 22, cy, cx + 22, cy, TFT_RED);
            c.drawLine(cx, cy - 22, cx, cy + 22, TFT_RED);
            break;

        case bigtrak::OpCode::Pause:
            c.fillRoundRect(cx - 14, cy - 16, 10, 32, 3, TFT_WHITE);
            c.fillRoundRect(cx + 4, cy - 16, 10, 32, 3, TFT_WHITE);
            break;

        case bigtrak::OpCode::Repeat:
            drawThickArc(c, cx, cy, 16, 20.0f, 320.0f, TFT_MAGENTA);
            c.fillTriangle(cx + 16, cy - 6, cx + 8, cy - 16, cx + 22, cy - 14, TFT_MAGENTA);
            break;

        default:
            c.drawCircle(cx, cy, 12, kMutedGrey);
            break;
    }
}

void drawCompass(M5Canvas& c, int cx, int cy, int r, float heading_deg) {
    c.fillCircle(cx, cy, r, kCardBg);
    c.drawCircle(cx, cy, r, kCardBorder);
    c.drawCircle(cx, cy, r - 1, kCardBorder);

    // Cardinal ticks (N, E, S, W)
    c.drawLine(cx, cy - r + 2, cx, cy - r + 6, TFT_GREEN);
    c.drawLine(cx, cy + r - 6, cx, cy + r - 2, kMutedGrey);
    c.drawLine(cx - r + 2, cy, cx - r + 6, cy, kMutedGrey);
    c.drawLine(cx + r - 6, cy, cx + r - 2, cy, kMutedGrey);

    // +heading_deg = CCW (left), so screen angle = -heading_deg from 12 o'clock
    const float rad = -heading_deg * (kPi / 180.0f);
    const int nx = cx + static_cast<int>(std::lround(std::sin(rad) * (r - 6)));
    const int ny = cy - static_cast<int>(std::lround(std::cos(rad) * (r - 6)));
    const int tx = cx - static_cast<int>(std::lround(std::sin(rad) * 8.0f));
    const int ty = cy + static_cast<int>(std::lround(std::cos(rad) * 8.0f));

    c.drawLine(tx, ty, nx, ny, TFT_GREEN);
    c.fillCircle(nx, ny, 3, TFT_YELLOW);
    c.fillCircle(cx, cy, 3, TFT_WHITE);
}

void formatCommandShort(bigtrak::OpCode op, uint16_t param, char* out, std::size_t cap) {
    switch (op) {
        case bigtrak::OpCode::Forward:     std::snprintf(out, cap, "FWD %u", param); break;
        case bigtrak::OpCode::Reverse:     std::snprintf(out, cap, "REV %u", param); break;
        case bigtrak::OpCode::StrafeLeft:  std::snprintf(out, cap, "STR L %u", param); break;
        case bigtrak::OpCode::StrafeRight: std::snprintf(out, cap, "STR R %u", param); break;
        case bigtrak::OpCode::TurnLeft:  std::snprintf(out, cap, "L %u deg", param); break;
        case bigtrak::OpCode::TurnRight: std::snprintf(out, cap, "R %u deg", param); break;
        case bigtrak::OpCode::Pause:     std::snprintf(out, cap, "%.1fs", param * 0.1f); break;
        case bigtrak::OpCode::Fire:      std::snprintf(out, cap, "FIRE x%u", param); break;
        case bigtrak::OpCode::GripOpen:  std::snprintf(out, cap, "OPEN"); break;
        case bigtrak::OpCode::GripClose: std::snprintf(out, cap, "GRAB"); break;
        case bigtrak::OpCode::Repeat:    std::snprintf(out, cap, "RPT x%u", param); break;
        default:                         std::snprintf(out, cap, "DONE"); break;
    }
}

} // namespace

void Hud::begin() {
    canvas_.setPsram(true);
    canvas_.setColorDepth(16);
    ready_ = canvas_.createSprite(M5.Display.width(), M5.Display.height());
}

void Hud::drawStatus(const char* status_line,
                     const core::TelemetrySnapshot& s,
                     const char* ap_ssid,
                     bool estop,
                     bool muted,
                     bool i2c_ok) {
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
    } else if (status_line && std::strcmp(status_line, "CAL") == 0) {
        bar_col = TFT_DARKCYAN;
    }
#if defined(DISABLE_MOTORS) || defined(DRY_RUN)
    if (!estop && !s.running && (!status_line || std::strcmp(status_line, "CAL") != 0)) {
        bar_col = TFT_NAVY;
    }
#endif

    canvas_.fillSprite(TFT_BLACK);

    // 1. Header Bar (y = 0..21)
    canvas_.fillRect(0, 0, w, 22, bar_col);
    canvas_.setTextColor(TFT_WHITE, bar_col);
    canvas_.setTextSize(1);
    canvas_.setCursor(6, 7);
#if defined(DISABLE_MOTORS) || defined(DRY_RUN)
    canvas_.printf("BENCH:%s", status_line ? status_line : "RDY");
#else
    canvas_.printf("BIGTRAK:%s", status_line ? status_line : "RDY");
#endif

    // RoverC I2C link dot
    if (i2c_ok) {
        canvas_.fillCircle(88, 11, 4, TFT_GREEN);
    } else {
        canvas_.drawCircle(88, 11, 4, TFT_RED);
    }

    if (muted) {
        drawMuteIcon(canvas_, 156, 5);
    }
    drawBatteryWidget(canvas_, w - 58, 5, bar_col, s.battery);

    // 2. Main Area (y = 22..112)
    if (s.running && s.length > 0) {
        drawOpIcon(canvas_, s.op, 8, 28, 76);

        char cmd_buf[20];
        formatCommandShort(s.op, s.param, cmd_buf, sizeof(cmd_buf));
        canvas_.setTextColor(TFT_WHITE, TFT_BLACK);
        canvas_.setTextSize(2);
        canvas_.setCursor(94, 30);
        canvas_.print(cmd_buf);

        canvas_.setTextColor(TFT_GREEN, TFT_BLACK);
        canvas_.setTextSize(1);
        canvas_.setCursor(94, 52);
        if (s.is_turn) {
            canvas_.printf("REM %+5.1f deg", s.rem_deg);
        } else if (s.rem_units > 0.0f) {
            canvas_.printf("REM %.2f len", s.rem_units);
        } else {
            canvas_.printf("STEP %u OF %u",
                           static_cast<unsigned>(s.step + 1),
                           static_cast<unsigned>(s.length));
        }

        // Program progress bar
        const int bar_x = 94;
        const int bar_w = w - bar_x - 8;
        const int fill_w = static_cast<int>(
            (static_cast<float>(s.step + 1) / static_cast<float>(s.length)) * bar_w
        );
        canvas_.drawRoundRect(bar_x, 66, bar_w, 8, 2, kCardBorder);
        canvas_.fillRect(bar_x + 1, 67, std::max(0, fill_w - 2), 6, TFT_GREEN);

        // Step strip (up to 12 blocks)
        const std::size_t vis_steps = std::min<std::size_t>(s.length, 12);
        const int chip_w = std::max(4, (bar_w - static_cast<int>(vis_steps) * 2) / static_cast<int>(vis_steps));
        for (std::size_t i = 0; i < vis_steps; ++i) {
            const int cx = bar_x + static_cast<int>(i) * (chip_w + 2);
            uint16_t col = kCardBorder;
            if (i < s.step) {
                col = TFT_DARKGREEN;
            } else if (i == s.step) {
                col = TFT_GREEN;
            }
            canvas_.fillRect(cx, 79, chip_w, 6, col);
        }

        // Next command preview
        char next_buf[20];
        formatCommandShort(s.next_op, s.next_param, next_buf, sizeof(next_buf));
        canvas_.setTextColor(kMutedGrey, TFT_BLACK);
        canvas_.setCursor(94, 93);
        canvas_.printf("NEXT: %s", next_buf);
    } else {
        drawCompass(canvas_, 46, 67, 30, s.heading_deg);

        canvas_.setTextColor(estop ? TFT_RED : TFT_WHITE, TFT_BLACK);
        canvas_.setTextSize(2);
        canvas_.setCursor(88, 32);
        if (estop) {
            canvas_.print("E-STOP");
        } else if (status_line && std::strcmp(status_line, "CAL") == 0) {
            canvas_.print("CALIBRATE");
        } else {
            canvas_.print("READY");
        }

        canvas_.setTextSize(1);
        canvas_.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        canvas_.setCursor(88, 56);
        if (s.battery.mv > 0) {
            canvas_.printf("BAT %.2fV %s",
                           static_cast<float>(s.battery.mv) / 1000.0f,
                           s.battery.charging ? "CHG" : (s.battery.ext_power ? "USB" : ""));
        } else {
            canvas_.print("BAT --V");
        }

        canvas_.setTextColor(kSkyBlue, TFT_BLACK);
        canvas_.setCursor(88, 71);
        canvas_.print(ap_ssid ? ap_ssid : "");

        canvas_.setTextColor(i2c_ok ? TFT_GREEN : TFT_RED, TFT_BLACK);
        canvas_.setCursor(88, 86);
        canvas_.print(i2c_ok ? "ROVER 0x38 OK" : "ROVER 0x38 NACK");
    }

    // 3. Footer Bar (y = 113..134)
    canvas_.drawFastHLine(0, h - 22, w, kCardBorder);
    canvas_.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    canvas_.setTextSize(1);
    canvas_.setCursor(6, h - 14);
    canvas_.printf("HDG %+5.1f", s.heading_deg);

    if (s.running && s.length > 0) {
        canvas_.setCursor(94, h - 14);
        canvas_.printf("%u/%u", static_cast<unsigned>(s.step + 1), static_cast<unsigned>(s.length));
    }

    char ip_buf[20] = "BOOTING";
    if ((WiFi.getMode() & WIFI_MODE_AP) != 0) {
        const IPAddress ip = WiFi.softAPIP();
        std::snprintf(ip_buf, sizeof(ip_buf), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    }
    canvas_.setCursor(w - static_cast<int>(std::strlen(ip_buf)) * 6 - 6, h - 14);
    canvas_.print(ip_buf);

    canvas_.pushSprite(&M5.Display, 0, 0);
}

} // namespace bigtrak::ui
