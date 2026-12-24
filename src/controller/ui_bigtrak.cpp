#include "controller/ui_bigtrak.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace bigtrak::ctrl {

namespace {

// Classic 1979 MB Big Trak membrane palette
constexpr uint32_t kColCream     = 0xE8E2C8; // Outer plastic bezel
constexpr uint32_t kColForest    = 0x1A5B36; // Side & right-column band
constexpr uint32_t kColWell      = 0x0E1B11; // Dark recessed D-pad well
constexpr uint32_t kColWellBdr   = 0x243828;
constexpr uint32_t kColGreenKey  = 0x26A842; // Directional arrows
constexpr uint32_t kColGoKey     = 0x22BA3F; // Bright GO button
constexpr uint32_t kColTealKey   = 0x2D8A78; // Right column & IN/OUT
constexpr uint32_t kColStrafeKey = 0x1D5E46; // Subtle strafe corner pads
constexpr uint32_t kColHoldKey   = 0xE05224; // Center HOLD key
constexpr uint32_t kColFireText  = 0xFF5A24; // Orange-red FIRE label
constexpr uint32_t kColAmberZone = 0xE89212; // Lower-left digit surround
constexpr uint32_t kColYellowKey = 0xF5CB18; // Numeric keys 0-9
constexpr uint32_t kColBlack     = 0x0B0E0C;
constexpr uint32_t kColWhite     = 0xFFFFFF;
constexpr uint32_t kColLcdBg     = 0x0B140E; // Top LED status bar
constexpr uint32_t kColLcdText   = 0x7CFF8A;
constexpr uint32_t kColLcdDim    = 0x5B7A63;
constexpr uint32_t kColRed       = 0xD93838;
constexpr uint32_t kColCyan      = 0x33D6FF;
constexpr uint32_t kColFlash     = 0xFFFFFF;

struct Rect {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;

    bool contains(int16_t px, int16_t py) const noexcept {
        return px >= x && px < (x + w) && py >= y && py < (y + h);
    }
};

void formatChip(const Command& c, char* out, std::size_t cap) {
    switch (c.op) {
        case OpCode::Forward:     std::snprintf(out, cap, "^%u", static_cast<unsigned>(c.param)); break;
        case OpCode::Reverse:     std::snprintf(out, cap, "v%u", static_cast<unsigned>(c.param)); break;
        case OpCode::TurnLeft:    std::snprintf(out, cap, "<%u", static_cast<unsigned>(c.param)); break;
        case OpCode::TurnRight:   std::snprintf(out, cap, ">%u", static_cast<unsigned>(c.param)); break;
        case OpCode::StrafeLeft:  std::snprintf(out, cap, "<<%u", static_cast<unsigned>(c.param)); break;
        case OpCode::StrafeRight: std::snprintf(out, cap, ">>%u", static_cast<unsigned>(c.param)); break;
        case OpCode::Pause:
            std::snprintf(out, cap, "H%u.%u", static_cast<unsigned>(c.param / 10),
                          static_cast<unsigned>(c.param % 10));
            break;
        case OpCode::Fire:      std::snprintf(out, cap, "*%u", static_cast<unsigned>(c.param)); break;
        case OpCode::Repeat:    std::snprintf(out, cap, "R%ux%u", static_cast<unsigned>(c.aux), static_cast<unsigned>(c.param)); break;
        case OpCode::GripOpen:  std::snprintf(out, cap, "OUT"); break;
        case OpCode::GripClose: std::snprintf(out, cap, "IN"); break;
        default:                std::snprintf(out, cap, "?"); break;
    }
}

void formatOpShort(OpCode op, uint16_t param, char* out, std::size_t cap) {
    switch (op) {
        case OpCode::Forward:     std::snprintf(out, cap, "FWD %u", static_cast<unsigned>(param)); break;
        case OpCode::Reverse:     std::snprintf(out, cap, "REV %u", static_cast<unsigned>(param)); break;
        case OpCode::TurnLeft:    std::snprintf(out, cap, "L %u", static_cast<unsigned>(param)); break;
        case OpCode::TurnRight:   std::snprintf(out, cap, "R %u", static_cast<unsigned>(param)); break;
        case OpCode::StrafeLeft:  std::snprintf(out, cap, "SL %u", static_cast<unsigned>(param)); break;
        case OpCode::StrafeRight: std::snprintf(out, cap, "SR %u", static_cast<unsigned>(param)); break;
        case OpCode::Pause:       std::snprintf(out, cap, "HLD %u.%u", static_cast<unsigned>(param / 10), static_cast<unsigned>(param % 10)); break;
        case OpCode::Fire:        std::snprintf(out, cap, "FIRE %u", static_cast<unsigned>(param)); break;
        case OpCode::Repeat:      std::snprintf(out, cap, "RPT %u", static_cast<unsigned>(param)); break;
        case OpCode::GripOpen:    std::snprintf(out, cap, "OUT"); break;
        case OpCode::GripClose:   std::snprintf(out, cap, "IN"); break;
        default:                  std::snprintf(out, cap, "IDLE"); break;
    }
}

} // namespace

bool BigTrakUi::begin(DisplayLgfx& display,
                      EspNowClient& espnow,
                      AudioPcm5101& audio,
                      PowerBatt& power,
                      PresetStore& presets) {
    display_ = &display;
    espnow_  = &espnow;
    audio_   = &audio;
    power_   = &power;
    presets_ = &presets;

    canvas_.setPsram(true);
    canvas_.setColorDepth(16);
    sprite_ok_ = (canvas_.createSprite(240, 320) != nullptr);
    dirty_     = true;
    return sprite_ok_;
}

void BigTrakUi::showToast(const char* msg, uint32_t now_ms, uint32_t duration_ms) {
    std::snprintf(toast_, sizeof(toast_), "%s", msg ? msg : "");
    toast_until_ms_ = now_ms + duration_ms;
    dirty_          = true;
}

void BigTrakUi::triggerFlash(int16_t btn_id, uint32_t now_ms) {
    flash_btn_id_   = btn_id;
    flash_until_ms_ = now_ms + 110U;
    dirty_          = true;
}

void BigTrakUi::appendCommand(OpCode op, uint16_t param, uint8_t aux, uint32_t now_ms, bool allow_coalesce) {
    const std::size_t max_len = (tab_ == UiTab::Kid) ? kKidMaxSteps : kMaxProgramLength;
    if (allow_coalesce && prog_len_ > 0 && prog_[prog_len_ - 1].op == op) {
        Command& last = prog_[prog_len_ - 1];
        if ((op == OpCode::Forward || op == OpCode::Reverse ||
             op == OpCode::StrafeLeft || op == OpCode::StrafeRight ||
             op == OpCode::Fire) && last.param + param <= 9) {
            last.param += param;
            digit_fresh_ = true;
            audio_->play(op == OpCode::Fire ? CtrlTone::Fire : CtrlTone::KeyClick);
            dirty_ = true;
            return;
        }
    }

    if (prog_len_ >= max_len) {
        audio_->play(CtrlTone::Error);
        showToast(tab_ == UiTab::Kid ? "KID MAX 6!" : "MAX 32!", now_ms);
        return;
    }

    prog_[prog_len_++] = Command{op, param, aux};
    digit_fresh_       = true;
    audio_->play(op == OpCode::Fire ? CtrlTone::Fire : CtrlTone::KeyClick);
    dirty_ = true;
}

void BigTrakUi::applyDigit(uint8_t digit, uint32_t now_ms) {
    if (prog_len_ == 0) {
        audio_->play(CtrlTone::Error);
        showToast("PICK OP FIRST", now_ms);
        return;
    }
    Command& last = prog_[prog_len_ - 1];
    if (last.op == OpCode::GripOpen || last.op == OpCode::GripClose) {
        audio_->play(CtrlTone::Error);
        showToast("NO NUM FOR IN/OUT", now_ms);
        return;
    }

    uint16_t max_val = 9;
    uint16_t min_val = 1;
    switch (last.op) {
        case OpCode::TurnLeft:
        case OpCode::TurnRight:
            max_val = 360;
            min_val = 1;
            break;
        case OpCode::Pause:
            max_val = 99;
            min_val = 1;
            break;
        case OpCode::Repeat:
            max_val = 9;
            min_val = 1;
            break;
        default:
            max_val = 99;
            min_val = 1;
            break;
    }

    uint16_t next = digit_fresh_ ? digit : static_cast<uint16_t>(last.param * 10U + digit);
    if (next > max_val) {
        next = digit;
    }
    if (next < min_val) {
        next = min_val;
    }
    last.param   = next;
    digit_fresh_ = false;
    audio_->play(CtrlTone::KeyClick);
    dirty_ = true;
}

void BigTrakUi::deleteLast() {
    if (prog_len_ > 0) {
        --prog_len_;
        digit_fresh_ = true;
        audio_->play(CtrlTone::KeyClick);
        dirty_ = true;
    }
}

void BigTrakUi::clearProgram(uint32_t now_ms) {
    // Classic Big Trak dual safety: if rover is currently running, CLR sends E-STOP
    if (espnow_->isConnected(now_ms) && espnow_->telemetry().running) {
        sendStop(now_ms);
        return;
    }
    prog_len_    = 0;
    digit_fresh_ = true;
    prog_.fill(Command{});
    audio_->play(CtrlTone::KeyClick);
    showToast("CLEARED", now_ms, 800);
}

void BigTrakUi::sendGo(uint32_t now_ms) {
    if (prog_len_ == 0) {
        audio_->play(CtrlTone::Error);
        showToast("EMPTY PROG", now_ms);
        return;
    }
    espnow_->sendProgram(prog_, prog_len_, now_ms);
    audio_->play(CtrlTone::Go);
    showToast(espnow_->isConnected(now_ms) ? "GO SENT!" : "TX (NO LINK)", now_ms);
}

void BigTrakUi::sendStop(uint32_t now_ms) {
    espnow_->sendAction(core::EspNowAction::Stop, 0, now_ms);
    audio_->play(CtrlTone::Stop);
    showToast("STOP SENT", now_ms);
}

void BigTrakUi::handleTouch(const TouchPoint& pt, uint32_t now_ms) {
    if (!pt.just_pressed) {
        return;
    }
    if (pt.y < 52) {
        handleTopBarTouch(pt.x, pt.y, now_ms);
        return;
    }
    switch (tab_) {
        case UiTab::Keypad:  handleKeypadTouch(pt.x, pt.y, now_ms); break;
        case UiTab::Kid:     handleKidTouch(pt.x, pt.y, now_ms); break;
        case UiTab::Presets: handlePresetsTouch(pt.x, pt.y, now_ms); break;
        case UiTab::Compass: handleCompassTouch(pt.x, pt.y, now_ms); break;
    }
}

void BigTrakUi::handleTopBarTouch(int16_t x, int16_t /*y*/, uint32_t /*now_ms*/) {
    // Right side: generous hit zone for the KID / KEYS pill
    if (x >= 170) {
        if (tab_ == UiTab::Keypad) {
            tab_ = UiTab::Kid;
            if (prog_len_ > kKidMaxSteps) {
                prog_len_ = kKidMaxSteps;
            }
        } else {
            tab_ = UiTab::Keypad;
        }
        digit_fresh_ = true;
        audio_->play(CtrlTone::KeyClick);
        dirty_ = true;
        return;
    }

    // Left/center of top bar (status / heading / batteries): toggle COMPASS view
    tab_ = (tab_ == UiTab::Compass) ? UiTab::Keypad : UiTab::Compass;
    audio_->play(CtrlTone::KeyClick);
    dirty_ = true;
}

void BigTrakUi::handleKeypadTouch(int16_t x, int16_t y, uint32_t now_ms) {
    // 1. D-Pad cross + corner strafe pads
    if (Rect{68, 64, 46, 28}.contains(x, y))  { triggerFlash(1, now_ms); appendCommand(OpCode::Forward, 1, 0, now_ms, false); return; }
    if (Rect{19, 96, 45, 28}.contains(x, y))  { triggerFlash(2, now_ms); appendCommand(OpCode::TurnLeft, 90, 0, now_ms, false); return; }
    if (Rect{68, 96, 46, 28}.contains(x, y))  { triggerFlash(3, now_ms); appendCommand(OpCode::Pause, 10, 0, now_ms, false); return; }
    if (Rect{118, 96, 45, 28}.contains(x, y)) { triggerFlash(4, now_ms); appendCommand(OpCode::TurnRight, 90, 0, now_ms, false); return; }
    if (Rect{68, 128, 46, 28}.contains(x, y)) { triggerFlash(5, now_ms); appendCommand(OpCode::Reverse, 1, 0, now_ms, false); return; }
    if (Rect{21, 64, 38, 24}.contains(x, y))  { triggerFlash(6, now_ms); appendCommand(OpCode::StrafeLeft, 1, 0, now_ms, false); return; }
    if (Rect{123, 64, 38, 24}.contains(x, y)) { triggerFlash(7, now_ms); appendCommand(OpCode::StrafeRight, 1, 0, now_ms, false); return; }

    // 2. Numeric keypad 7-8-9 / 4-5-6 / 1-2-3 / 0
    constexpr uint8_t kDigits[3][3] = {
        {7, 8, 9},
        {4, 5, 6},
        {1, 2, 3}
    };
    constexpr int16_t dx[3] = {23, 69, 115};
    constexpr int16_t dy[3] = {173, 207, 241};
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            if (Rect{dx[c], dy[r], 44, 30}.contains(x, y)) {
                const uint8_t d = kDigits[r][c];
                triggerFlash(static_cast<int16_t>(10 + d), now_ms);
                applyDigit(d, now_ms);
                return;
            }
        }
    }
    if (Rect{69, 280, 44, 31}.contains(x, y)) {
        triggerFlash(10, now_ms);
        applyDigit(0, now_ms);
        return;
    }

    // 3. Bottom flanking IN / OUT (gripper close / open)
    if (Rect{20, 280, 44, 31}.contains(x, y))  { triggerFlash(21, now_ms); appendCommand(OpCode::GripClose, 0, 0, now_ms, false); return; }
    if (Rect{118, 280, 44, 31}.contains(x, y)) { triggerFlash(22, now_ms); appendCommand(OpCode::GripOpen, 0, 0, now_ms, false); return; }

    // 4. Right green command column (7 stacked keys)
    for (int i = 0; i < 7; ++i) {
        const int16_t ry = static_cast<int16_t>(60 + i * 37);
        if (!Rect{178, ry, 50, 32}.contains(x, y)) {
            continue;
        }
        triggerFlash(static_cast<int16_t>(30 + i), now_ms);
        switch (i) {
            case 0: clearProgram(now_ms); break;                                  // CLR
            case 1: appendCommand(OpCode::Fire, 1, 0, now_ms, false); break;      // FIRE
            case 2: deleteLast(); break;                                          // CLS
            case 3: appendCommand(OpCode::Repeat, 2, 2, now_ms, false); break;    // RPT
            case 4: tab_ = UiTab::Presets; audio_->play(CtrlTone::KeyClick); dirty_ = true; break; // TEST -> Presets
            case 5: tab_ = UiTab::Compass; audio_->play(CtrlTone::KeyClick); dirty_ = true; break; // CK -> Compass
            case 6: sendGo(now_ms); break;                                        // GO
            default: break;
        }
        return;
    }
}

void BigTrakUi::handleKidTouch(int16_t x, int16_t y, uint32_t now_ms) {
    constexpr int16_t col_x[2] = {10, 124};
    for (int r = 0; r < 4; ++r) {
        const int16_t ry = static_cast<int16_t>(64 + r * 49);
        for (int c = 0; c < 2; ++c) {
            if (!Rect{col_x[c], ry, 106, 44}.contains(x, y)) {
                continue;
            }
            triggerFlash(static_cast<int16_t>(100 + r * 2 + c), now_ms);
            switch (r * 2 + c) {
                case 0: appendCommand(OpCode::Forward, 1, 0, now_ms, true); break;
                case 1: appendCommand(OpCode::Reverse, 1, 0, now_ms, true); break;
                case 2: appendCommand(OpCode::TurnLeft, 90, 0, now_ms, false); break;
                case 3: appendCommand(OpCode::TurnRight, 90, 0, now_ms, false); break;
                case 4: appendCommand(OpCode::StrafeLeft, 1, 0, now_ms, true); break;
                case 5: appendCommand(OpCode::StrafeRight, 1, 0, now_ms, true); break;
                case 6: appendCommand(OpCode::Fire, 2, 0, now_ms, true); break;
                case 7:
                    appendCommand(kid_grip_next_open_ ? OpCode::GripOpen : OpCode::GripClose, 0, 0, now_ms, false);
                    kid_grip_next_open_ = !kid_grip_next_open_;
                    break;
                default: break;
            }
            return;
        }
    }

    constexpr int16_t act_x[3] = {10, 86, 162};
    for (int i = 0; i < 3; ++i) {
        if (!Rect{act_x[i], 266, 68, 44}.contains(x, y)) {
            continue;
        }
        triggerFlash(static_cast<int16_t>(120 + i), now_ms);
        if (i == 0) clearProgram(now_ms);
        else if (i == 1) sendStop(now_ms);
        else sendGo(now_ms);
        return;
    }
}

void BigTrakUi::handlePresetsTouch(int16_t x, int16_t y, uint32_t now_ms) {
    constexpr int16_t bx[2] = {10, 124};
    constexpr int16_t by[2] = {64, 112};
    for (int i = 0; i < 4; ++i) {
        if (Rect{bx[i % 2], by[i / 2], 106, 40}.contains(x, y)) {
            triggerFlash(static_cast<int16_t>(200 + i), now_ms);
            prog_len_    = presets_->loadBuiltin(static_cast<std::size_t>(i), prog_);
            digit_fresh_ = true;
            audio_->play(CtrlTone::Preset);
            char msg[24]{};
            std::snprintf(msg, sizeof(msg), "LOADED %s", presets_->builtinInfo(i).name);
            showToast(msg, now_ms);
            return;
        }
    }

    for (std::size_t s = 0; s < PresetStore::kUserSlots; ++s) {
        const int16_t ry = static_cast<int16_t>(164 + s * 37);
        if (Rect{130, ry, 48, 31}.contains(x, y)) {
            triggerFlash(static_cast<int16_t>(210 + s * 2), now_ms);
            ProgramBuffer tmp{};
            const std::size_t len = presets_->loadUserSlot(s, tmp);
            if (len == 0) {
                audio_->play(CtrlTone::Error);
                showToast("SLOT EMPTY", now_ms);
            } else {
                prog_        = tmp;
                prog_len_    = len;
                digit_fresh_ = true;
                audio_->play(CtrlTone::Preset);
                char msg[24]{};
                std::snprintf(msg, sizeof(msg), "LOADED S%u", static_cast<unsigned>(s + 1));
                showToast(msg, now_ms);
            }
            return;
        }
        if (Rect{182, ry, 48, 31}.contains(x, y)) {
            triggerFlash(static_cast<int16_t>(210 + s * 2 + 1), now_ms);
            if (prog_len_ == 0) {
                audio_->play(CtrlTone::Error);
                showToast("EMPTY PROG", now_ms);
            } else if (presets_->saveUserSlot(s, prog_, prog_len_)) {
                audio_->play(CtrlTone::Preset);
                char msg[24]{};
                std::snprintf(msg, sizeof(msg), "SAVED S%u", static_cast<unsigned>(s + 1));
                showToast(msg, now_ms);
            } else {
                audio_->play(CtrlTone::Error);
                showToast("SAVE ERR", now_ms);
            }
            return;
        }
    }
}

void BigTrakUi::handleCompassTouch(int16_t x, int16_t y, uint32_t now_ms) {
    constexpr int16_t bx[2] = {10, 124};
    constexpr int16_t by[2] = {228, 272};
    for (int i = 0; i < 4; ++i) {
        if (!Rect{bx[i % 2], by[i / 2], 106, 36}.contains(x, y)) {
            continue;
        }
        triggerFlash(static_cast<int16_t>(300 + i), now_ms);
        switch (i) {
            case 0: {
                const bool next_muted = !espnow_->telemetry().muted;
                espnow_->sendAction(core::EspNowAction::SetMute, next_muted ? 1 : 0, now_ms);
                audio_->play(CtrlTone::KeyClick);
                showToast(next_muted ? "ROVER MUTE" : "ROVER SND", now_ms);
                break;
            }
            case 1:
                audio_->setMuted(!audio_->isMuted());
                if (!audio_->isMuted()) audio_->play(CtrlTone::KeyClick);
                showToast(audio_->isMuted() ? "CTRL MUTE" : "CTRL SND", now_ms);
                break;
            case 2:
                espnow_->sendAction(core::EspNowAction::RecalImu, 0, now_ms);
                audio_->play(CtrlTone::Preset);
                showToast("IMU ZEROED", now_ms);
                break;
            case 3:
                audio_->play(CtrlTone::Stop);
                delay(160);
                if (!power_->powerOff()) {
                    // USB is still connected -> enter low-power charge/sleep mode
                    sleep_requested_ = true;
                }
                break;
            default:
                break;
        }
        return;
    }
}

void BigTrakUi::drawRetroKey(int x, int y, int w, int h, const char* label,
                             uint32_t fill, uint32_t text_col,
                             bool flashed, uint8_t text_size) {
    const uint32_t bg = flashed ? kColFlash : fill;
    // Double black membrane key outline
    canvas_.fillRoundRect(x, y, w, h, 5, kColBlack);
    canvas_.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 3, bg);
    canvas_.drawRoundRect(x + 3, y + 3, w - 6, h - 6, 2, flashed ? kColBlack : kColBlack);
    canvas_.setTextColor(flashed ? kColBlack : text_col, bg);
    canvas_.setTextSize(text_size);
    canvas_.setTextDatum(lgfx::middle_center);
    canvas_.drawString(label, x + w / 2, y + h / 2);
}

void BigTrakUi::drawArrowKey(int x, int y, int w, int h, int dir, bool flashed) {
    const uint32_t bg = flashed ? kColFlash : kColGreenKey;
    canvas_.fillRoundRect(x, y, w, h, 5, kColBlack);
    canvas_.fillRoundRect(x + 2, y + 2, w - 4, h - 4, 3, bg);

    const int cx = x + w / 2;
    const int cy = y + h / 2;
    const uint32_t arrow_col = flashed ? kColBlack : 0x104A1E;
    switch (dir) {
        case 0: // UP
            canvas_.fillTriangle(cx, cy - 8, cx - 10, cy + 6, cx + 10, cy + 6, arrow_col);
            break;
        case 1: // DOWN
            canvas_.fillTriangle(cx, cy + 8, cx - 10, cy - 6, cx + 10, cy - 6, arrow_col);
            break;
        case 2: // LEFT
            canvas_.fillTriangle(cx - 10, cy, cx + 7, cy - 8, cx + 7, cy + 8, arrow_col);
            break;
        case 3: // RIGHT
            canvas_.fillTriangle(cx + 10, cy, cx - 7, cy - 8, cx - 7, cy + 8, arrow_col);
            break;
        default:
            break;
    }
}

void BigTrakUi::drawReadoutBar(uint32_t now_ms) {
    canvas_.fillRect(0, 0, 240, 52, kColLcdBg);
    canvas_.drawRect(0, 0, 240, 52, kColWellBdr);

    const bool link = espnow_->isConnected(now_ms);
    const auto& t   = espnow_->telemetry();
    const auto cb   = power_->battery();

    // Row 1: status dot, link state, heading, dual batteries
    uint32_t dot_col = kColRed;
    const char* st   = "NO LINK";
    if (link) {
        if (t.estop)        { dot_col = kColRed;  st = "E-STOP"; }
        else if (t.running) { dot_col = kColCyan; st = "RUN"; }
        else                { dot_col = kColGoKey; st = "OK"; }
    }
    canvas_.fillCircle(9, 12, 4, dot_col);
    canvas_.setTextDatum(lgfx::middle_left);
    canvas_.setTextSize(1);
    canvas_.setTextColor(kColWhite, kColLcdBg);
    canvas_.drawString(st, 17, 12);

    char hdg_buf[18]{};
    if (link) {
        std::snprintf(hdg_buf, sizeof(hdg_buf), "HDG %+.0f", static_cast<double>(t.heading_deg));
    } else {
        std::snprintf(hdg_buf, sizeof(hdg_buf), "HDG ---");
    }
    canvas_.setTextColor(kColLcdText, kColLcdBg);
    canvas_.drawString(hdg_buf, 68, 12);

    char rb_buf[16]{};
    if (!link || t.battery.pct < 0) {
        std::snprintf(rb_buf, sizeof(rb_buf), "R:--");
    } else {
        std::snprintf(rb_buf, sizeof(rb_buf), "R:%d%%%s",
                      static_cast<int>(t.battery.pct),
                      t.battery.charging ? "+" : "");
    }
    const char* chg_sym = "";
    uint32_t cb_col = kColLcdText;
    if (cb.state == CtrlChargeState::Charging) {
        chg_sym = "+";
        cb_col  = kColYellowKey;
    } else if (cb.state == CtrlChargeState::Full) {
        chg_sym = "F";
        cb_col  = kColLcdText;
    } else if (cb.state == CtrlChargeState::Discharging) {
        chg_sym = "-";
    }
    if (cb.pct < 20) {
        cb_col = kColRed;
    }
    char cb_buf[16]{};
    std::snprintf(cb_buf, sizeof(cb_buf), "C:%d%%%s", static_cast<int>(cb.pct), chg_sym);

    canvas_.setTextDatum(lgfx::middle_right);
    canvas_.setTextColor(cb_col, kColLcdBg);
    canvas_.drawString(cb_buf, 236, 12);
    canvas_.setTextColor(!link ? kColLcdDim : (t.battery.pct < 20 ? kColRed : kColCyan), kColLcdBg);
    canvas_.drawString(rb_buf, 186, 12);

    canvas_.drawFastHLine(2, 23, 236, kColWellBdr);

    // Row 2: toast / active step / command chips + right mode pill
    if (now_ms < toast_until_ms_ && toast_[0] != '\0') {
        canvas_.setTextDatum(lgfx::middle_left);
        canvas_.setTextColor(kColYellowKey, kColLcdBg);
        canvas_.drawString(toast_, 8, 36);
    } else if (link && t.running && t.length > 0) {
        char op_buf[18]{};
        char run_buf[30]{};
        formatOpShort(t.op, t.param, op_buf, sizeof(op_buf));
        std::snprintf(run_buf, sizeof(run_buf), "STEP %u/%u %s",
                      static_cast<unsigned>(t.step + 1),
                      static_cast<unsigned>(t.length),
                      op_buf);
        canvas_.setTextDatum(lgfx::middle_left);
        canvas_.setTextColor(kColCyan, kColLcdBg);
        canvas_.drawString(run_buf, 8, 36);
    } else if (prog_len_ == 0) {
        canvas_.setTextDatum(lgfx::middle_left);
        canvas_.setTextColor(kColLcdDim, kColLcdBg);
        canvas_.drawString("READY - TAP DIR THEN 0-9", 8, 36);
    } else {
        constexpr int kMaxChips = 4;
        std::size_t start_idx = (prog_len_ > kMaxChips) ? (prog_len_ - kMaxChips) : 0;
        int cx = 6;
        for (std::size_t i = start_idx; i < prog_len_; ++i) {
            char chip[12]{};
            formatChip(prog_[i], chip, sizeof(chip));
            const int w = static_cast<int>(std::strlen(chip)) * 7 + 8;
            if (cx + w > 184) break;
            const bool is_last = (i + 1 == prog_len_);
            const uint32_t bg  = is_last ? kColForest : 0x16291C;
            canvas_.fillRoundRect(cx, 27, w, 19, 3, bg);
            canvas_.drawRoundRect(cx, 27, w, 19, 3, is_last ? kColYellowKey : kColWellBdr);
            canvas_.setTextDatum(lgfx::middle_center);
            canvas_.setTextColor(is_last ? kColYellowKey : kColLcdText, bg);
            canvas_.drawString(chip, cx + w / 2, 36);
            cx += w + 3;
        }
    }

    // Mode pill in bottom-right of LCD bar
    const char* pill_lbl = (tab_ == UiTab::Keypad) ? "KID" : "KEYS";
    const uint32_t pill_bg = (tab_ == UiTab::Keypad) ? kColForest : kColHoldKey;
    canvas_.fillRoundRect(188, 25, 48, 22, 4, pill_bg);
    canvas_.drawRoundRect(188, 25, 48, 22, 4, kColWhite);
    canvas_.setTextDatum(lgfx::middle_center);
    canvas_.setTextColor(kColWhite, pill_bg);
    canvas_.drawString(pill_lbl, 212, 36);
}

void BigTrakUi::drawKeypadTab(uint32_t now_ms) {
    // Iconic cream outer bezel & forest-green vertical bands
    canvas_.fillRect(0, 52, 240, 268, kColCream);
    canvas_.fillRect(4, 56, 8, 260, kColForest);
    canvas_.fillRect(172, 56, 62, 260, kColForest);

    // Dark recessed D-pad well
    canvas_.fillRoundRect(14, 58, 154, 104, 8, kColWell);
    canvas_.drawRoundRect(14, 58, 154, 104, 8, kColBlack);

    // D-pad arrows + center orange-red HOLD
    drawArrowKey(68, 64, 46, 28, 0, (flash_btn_id_ == 1) && (now_ms < flash_until_ms_));
    drawArrowKey(19, 96, 45, 28, 2, (flash_btn_id_ == 2) && (now_ms < flash_until_ms_));
    drawRetroKey(68, 96, 46, 28, "HOLD", kColHoldKey, kColWhite,
                 (flash_btn_id_ == 3) && (now_ms < flash_until_ms_), 1);
    drawArrowKey(118, 96, 45, 28, 3, (flash_btn_id_ == 4) && (now_ms < flash_until_ms_));
    drawArrowKey(68, 128, 46, 28, 1, (flash_btn_id_ == 5) && (now_ms < flash_until_ms_));

    // Compact corner strafe pads inside the dark well
    drawRetroKey(21, 64, 38, 24, "<<", kColStrafeKey, kColLcdText,
                 (flash_btn_id_ == 6) && (now_ms < flash_until_ms_), 1);
    drawRetroKey(123, 64, 38, 24, ">>", kColStrafeKey, kColLcdText,
                 (flash_btn_id_ == 7) && (now_ms < flash_until_ms_), 1);

    // Iconic amber-orange digit surround + bottom tongue around 0
    canvas_.fillRoundRect(18, 168, 146, 110, 8, kColAmberZone);
    canvas_.fillRoundRect(66, 274, 50, 42, 4, kColAmberZone);

    // Yellow digit keys 7-8-9 / 4-5-6 / 1-2-3 / 0
    constexpr const char* kDigitLbl[3][3] = {
        {"7", "8", "9"},
        {"4", "5", "6"},
        {"1", "2", "3"}
    };
    constexpr uint8_t kDigits[3][3] = {
        {7, 8, 9},
        {4, 5, 6},
        {1, 2, 3}
    };
    constexpr int dx[3] = {23, 69, 115};
    constexpr int dy[3] = {173, 207, 241};
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            const int id = 10 + kDigits[r][c];
            drawRetroKey(dx[c], dy[r], 44, 30, kDigitLbl[r][c], kColYellowKey, kColBlack,
                         (flash_btn_id_ == id) && (now_ms < flash_until_ms_), 2);
        }
    }
    drawRetroKey(69, 280, 44, 31, "0", kColYellowKey, kColBlack,
                 (flash_btn_id_ == 10) && (now_ms < flash_until_ms_), 2);

    // Teal IN (grip close) / OUT (grip open) flanking 0
    drawRetroKey(20, 280, 44, 31, "IN", kColTealKey, kColWhite,
                 (flash_btn_id_ == 21) && (now_ms < flash_until_ms_), 1);
    drawRetroKey(118, 280, 44, 31, "OUT", kColTealKey, kColWhite,
                 (flash_btn_id_ == 22) && (now_ms < flash_until_ms_), 1);

    // Right green column: 7 stacked Big Trak keys
    struct SideKey {
        const char* label;
        uint32_t fill;
        uint32_t text_col;
    };
    static constexpr SideKey kSide[7] = {
        {"CLR",  kColTealKey, kColWhite},
        {"FIRE", kColTealKey, kColFireText},
        {"CLS",  kColTealKey, kColWhite},
        {"RPT",  kColTealKey, kColWhite},
        {"TEST", kColTealKey, kColWhite},
        {"CK",   kColTealKey, kColWhite},
        {"GO",   kColGoKey,   kColWhite},
    };
    for (int i = 0; i < 7; ++i) {
        const int ry = 60 + i * 37;
        drawRetroKey(178, ry, 50, 32, kSide[i].label, kSide[i].fill, kSide[i].text_col,
                     (flash_btn_id_ == (30 + i)) && (now_ms < flash_until_ms_), 1);
    }
}

void BigTrakUi::drawKidTab(uint32_t now_ms) {
    canvas_.fillRect(0, 52, 240, 268, kColCream);
    canvas_.fillRect(4, 56, 232, 260, kColForest);

    const char* grip_lbl = kid_grip_next_open_ ? "OUT (OPEN)" : "IN (GRAB)";
    const char* labels[8] = {
        "^ FORWARD", "v BACK",
        "< TURN L",  "TURN R >",
        "<< STR L",  "STR R >>",
        "* FIRE",    grip_lbl
    };
    const uint32_t fills[8] = {
        kColGreenKey,  kColGreenKey,
        kColYellowKey, kColYellowKey,
        kColTealKey,   kColTealKey,
        kColAmberZone, kColHoldKey
    };
    const uint32_t texts[8] = {
        kColWhite, kColWhite,
        kColBlack, kColBlack,
        kColWhite, kColWhite,
        kColBlack, kColWhite
    };
    constexpr int col_x[2] = {10, 124};
    for (int r = 0; r < 4; ++r) {
        const int ry = 64 + r * 49;
        for (int c = 0; c < 2; ++c) {
            const int idx = r * 2 + c;
            drawRetroKey(col_x[c], ry, 106, 44, labels[idx], fills[idx], texts[idx],
                         (flash_btn_id_ == (100 + idx)) && (now_ms < flash_until_ms_), 1);
        }
    }

    constexpr int act_x[3] = {10, 86, 162};
    const char* act_lbl[3] = {"CLR", "STOP", "GO!"};
    const uint32_t act_col[3] = {kColTealKey, kColHoldKey, kColGoKey};
    for (int i = 0; i < 3; ++i) {
        drawRetroKey(act_x[i], 266, 68, 44, act_lbl[i], act_col[i], kColWhite,
                     (flash_btn_id_ == (120 + i)) && (now_ms < flash_until_ms_), 1);
    }
}

void BigTrakUi::drawPresetsTab(uint32_t now_ms) {
    canvas_.fillRect(0, 52, 240, 268, kColCream);
    canvas_.fillRect(4, 56, 232, 260, kColForest);

    constexpr int bx[2] = {10, 124};
    constexpr int by[2] = {64, 112};
    for (int i = 0; i < 4; ++i) {
        const auto info = presets_->builtinInfo(static_cast<std::size_t>(i));
        drawRetroKey(bx[i % 2], by[i / 2], 106, 40, info.name, kColYellowKey, kColBlack,
                     (flash_btn_id_ == (200 + i)) && (now_ms < flash_until_ms_), 1);
    }

    for (std::size_t s = 0; s < PresetStore::kUserSlots; ++s) {
        const int ry = static_cast<int>(164 + s * 37);
        const std::size_t len = presets_->userSlotLength(s);
        char lbl[24]{};
        if (len == 0) {
            std::snprintf(lbl, sizeof(lbl), "Slot %u (empty)", static_cast<unsigned>(s + 1));
        } else {
            std::snprintf(lbl, sizeof(lbl), "Slot %u (%u)",
                          static_cast<unsigned>(s + 1), static_cast<unsigned>(len));
        }
        canvas_.fillRoundRect(10, ry, 114, 31, 4, kColWell);
        canvas_.drawRoundRect(10, ry, 114, 31, 4, kColBlack);
        canvas_.setTextDatum(lgfx::middle_left);
        canvas_.setTextColor(kColLcdText, kColWell);
        canvas_.drawString(lbl, 16, ry + 15);

        drawRetroKey(130, ry, 48, 31, "LOAD", kColTealKey, kColWhite,
                     (flash_btn_id_ == static_cast<int>(210 + s * 2)) && (now_ms < flash_until_ms_), 1);
        drawRetroKey(182, ry, 48, 31, "SAVE", kColAmberZone, kColBlack,
                     (flash_btn_id_ == static_cast<int>(210 + s * 2 + 1)) && (now_ms < flash_until_ms_), 1);
    }
}

void BigTrakUi::drawCompassTab(uint32_t now_ms) {
    canvas_.fillRect(0, 52, 240, 268, kColCream);
    canvas_.fillRect(4, 56, 232, 260, kColForest);

    const bool link = espnow_->isConnected(now_ms);
    const auto& t   = espnow_->telemetry();
    const auto cb   = power_->battery();

    constexpr int cx = 62;
    constexpr int cy = 140;
    constexpr int r  = 48;
    canvas_.fillCircle(cx, cy, r, kColWell);
    canvas_.drawCircle(cx, cy, r, kColBlack);
    canvas_.drawCircle(cx, cy, r - 8, kColWellBdr);
    canvas_.setTextDatum(lgfx::middle_center);
    canvas_.setTextColor(kColYellowKey, kColWell);
    canvas_.drawString("N", cx, cy - r + 8);
    canvas_.drawString("S", cx, cy + r - 8);
    canvas_.drawString("W", cx - r + 8, cy);
    canvas_.drawString("E", cx + r - 8, cy);

    const float rad = (t.heading_deg - 90.0f) * 0.0174532925f;
    const int nx = cx + static_cast<int>(std::lround(std::cos(rad) * (r - 12)));
    const int ny = cy + static_cast<int>(std::lround(std::sin(rad) * (r - 12)));
    canvas_.drawLine(cx, cy, nx, ny, link ? kColLcdText : kColLcdDim);
    canvas_.fillCircle(nx, ny, 3, link ? kColYellowKey : kColLcdDim);
    canvas_.fillCircle(cx, cy, 3, kColWhite);

    canvas_.fillRoundRect(118, 70, 114, 144, 5, kColWell);
    canvas_.drawRoundRect(118, 70, 114, 144, 5, kColBlack);
    canvas_.setTextDatum(lgfx::middle_left);

    char line[28]{};
    std::snprintf(line, sizeof(line), "HDG %+.1f", static_cast<double>(t.heading_deg));
    canvas_.setTextColor(kColWhite, kColWell);
    canvas_.drawString(line, 124, 88);

    if (t.is_turn) {
        std::snprintf(line, sizeof(line), "REM %.1f deg", static_cast<double>(t.rem_deg));
    } else {
        std::snprintf(line, sizeof(line), "REM %.1f u", static_cast<double>(t.rem_units));
    }
    canvas_.setTextColor(kColCyan, kColWell);
    canvas_.drawString(line, 124, 110);

    if (link && t.battery.pct >= 0) {
        std::snprintf(line, sizeof(line), "R:%d%% %.2fV",
                      static_cast<int>(t.battery.pct),
                      static_cast<double>(t.battery.mv) / 1000.0);
    } else {
        std::snprintf(line, sizeof(line), "R: --");
    }
    canvas_.setTextColor(kColLcdText, kColWell);
    canvas_.drawString(line, 124, 134);

    std::snprintf(line, sizeof(line), "C:%d%% %.2fV",
                  static_cast<int>(cb.pct),
                  static_cast<double>(cb.mv) / 1000.0);
    canvas_.setTextColor(cb.state == CtrlChargeState::Charging ? kColYellowKey : kColLcdText, kColWell);
    canvas_.drawString(line, 124, 152);

    std::snprintf(line, sizeof(line), "C:%s %+dmV",
                  PowerBatt::chargeStateStr(cb.state),
                  static_cast<int>(cb.delta_mv));
    canvas_.setTextColor(cb.state == CtrlChargeState::Charging ? kColYellowKey : kColLcdDim, kColWell);
    canvas_.drawString(line, 124, 169);

    std::snprintf(line, sizeof(line), "I2C:%s", link ? (espnow_->roverI2cOk() ? "OK" : "NACK") : "--");
    canvas_.setTextColor(espnow_->roverI2cOk() ? kColYellowKey : kColRed, kColWell);
    canvas_.drawString(line, 124, 186);

    std::snprintf(line, sizeof(line), "AGE:%lums",
                  static_cast<unsigned long>(std::min<uint32_t>(espnow_->lastRxAgeMs(now_ms), 9999U)));
    canvas_.setTextColor(link ? kColLcdDim : kColRed, kColWell);
    canvas_.drawString(line, 124, 203);

    drawRetroKey(10,  228, 106, 36, t.muted ? "ROVER: MUTE" : "ROVER: SND", kColTealKey, kColWhite,
                 (flash_btn_id_ == 300) && (now_ms < flash_until_ms_), 1);
    drawRetroKey(124, 228, 106, 36, audio_->isMuted() ? "CTRL: MUTE" : "CTRL: SND", kColTealKey, kColWhite,
                 (flash_btn_id_ == 301) && (now_ms < flash_until_ms_), 1);
    drawRetroKey(10,  272, 106, 36, "ZERO IMU", kColYellowKey, kColBlack,
                 (flash_btn_id_ == 302) && (now_ms < flash_until_ms_), 1);
    drawRetroKey(124, 272, 106, 36, "OFF / SLEEP", kColHoldKey, kColWhite,
                 (flash_btn_id_ == 303) && (now_ms < flash_until_ms_), 1);
}

void BigTrakUi::render(uint32_t now_ms, bool force) {
    if (!sprite_ok_) {
        return;
    }
    if (flash_btn_id_ >= 0 && now_ms >= flash_until_ms_) {
        flash_btn_id_ = -1;
        dirty_        = true;
    }
    if (toast_[0] != '\0' && now_ms >= toast_until_ms_) {
        toast_[0] = '\0';
        dirty_    = true;
    }

    const bool periodic = (now_ms - last_render_ms_) >= 100U;
    if (!force && !dirty_ && !periodic) {
        return;
    }
    last_render_ms_ = now_ms;
    dirty_          = false;

    drawReadoutBar(now_ms);
    switch (tab_) {
        case UiTab::Keypad:  drawKeypadTab(now_ms); break;
        case UiTab::Kid:     drawKidTab(now_ms); break;
        case UiTab::Presets: drawPresetsTab(now_ms); break;
        case UiTab::Compass: drawCompassTab(now_ms); break;
    }

    canvas_.pushSprite(display_, 0, 0);
}

} // namespace bigtrak::ctrl
