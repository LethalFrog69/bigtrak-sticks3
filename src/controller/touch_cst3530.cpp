#include "controller/touch_cst3530.h"

#include <Arduino.h>
#include <Wire.h>
#include <algorithm>

#include "controller/board_pins.h"

namespace bigtrak::ctrl {

namespace {
constexpr uint32_t kCst3530DataReg    = 0xD0070000U;
constexpr uint32_t kCst3530EndReadReg = 0xD00002ABU;
constexpr uint32_t kReleaseDebounceMs = 25;
} // namespace

bool TouchCst3530::writeReg32(uint32_t reg) {
    const uint8_t addr[4] = {
        static_cast<uint8_t>(reg >> 24),
        static_cast<uint8_t>(reg >> 16),
        static_cast<uint8_t>(reg >> 8),
        static_cast<uint8_t>(reg & 0xFFU)
    };
    Wire1.beginTransmission(pins::kCst3530Addr);
    Wire1.write(addr, sizeof(addr));
    return Wire1.endTransmission(true) == 0;
}

bool TouchCst3530::readReg32(uint32_t reg, uint8_t* data, std::size_t len) {
    const uint8_t addr[4] = {
        static_cast<uint8_t>(reg >> 24),
        static_cast<uint8_t>(reg >> 16),
        static_cast<uint8_t>(reg >> 8),
        static_cast<uint8_t>(reg & 0xFFU)
    };
    Wire1.beginTransmission(pins::kCst3530Addr);
    Wire1.write(addr, sizeof(addr));
    if (Wire1.endTransmission(false) != 0) {
        return false;
    }
    const std::size_t got = Wire1.requestFrom(pins::kCst3530Addr, static_cast<uint8_t>(len));
    if (got != len) {
        while (Wire1.available()) {
            (void)Wire1.read();
        }
        return false;
    }
    for (std::size_t i = 0; i < len; ++i) {
        data[i] = static_cast<uint8_t>(Wire1.read());
    }
    return true;
}

bool TouchCst3530::begin() {
    pinMode(pins::kTouchInt, INPUT_PULLUP);
    pinMode(pins::kTouchRst, OUTPUT);
    digitalWrite(pins::kTouchRst, LOW);
    delay(10);
    digitalWrite(pins::kTouchRst, HIGH);
    delay(200);

    Wire1.begin(pins::kTouchSda, pins::kTouchScl, pins::kTouchI2cHz);

    Wire1.beginTransmission(pins::kCst3530Addr);
    detected_ = (Wire1.endTransmission() == 0);
    if (detected_) {
        writeReg32(kCst3530EndReadReg);
    }
    Serial.printf("[TOUCH] CST3530 @ 0x%02X: %s\n",
                  pins::kCst3530Addr,
                  detected_ ? "OK" : "NOT FOUND");
    return detected_;
}

bool TouchCst3530::readRawPoint(int16_t& x_out, int16_t& y_out, bool& down_out) {
    down_out = false;
    if (!detected_) {
        return false;
    }

    uint8_t buf[9]{};
    if (!readReg32(kCst3530DataReg, buf, sizeof(buf))) {
        return false;
    }

    const uint8_t count = buf[3] & 0x0FU;
    if (count == 0 || (buf[8] & 0xF0U) == 0x00U) {
        writeReg32(kCst3530EndReadReg);
        return true;
    }

    writeReg32(kCst3530EndReadReg);

    const int16_t raw_x = static_cast<int16_t>((static_cast<uint16_t>(buf[7] & 0x0FU) << 8) | buf[4]);
    const int16_t raw_y = static_cast<int16_t>((static_cast<uint16_t>(buf[7] & 0xF0U) << 4) | buf[5]);

    x_out    = std::clamp<int16_t>(raw_x, 0, 239);
    y_out    = std::clamp<int16_t>(raw_y, 0, 319);
    down_out = true;
    return true;
}

TouchPoint TouchCst3530::poll(uint32_t now_ms) {
    int16_t rx = last_x_;
    int16_t ry = last_y_;
    bool down = false;
    if (readRawPoint(rx, ry, down)) {
        raw_down_ = down;
        if (down) {
            last_x_ = rx;
            last_y_ = ry;
            last_seen_down_ms_ = now_ms;
        }
    }

    const bool next_debounced = raw_down_ || ((now_ms - last_seen_down_ms_) < kReleaseDebounceMs && debounced_down_);
    TouchPoint pt{};
    pt.x             = last_x_;
    pt.y             = last_y_;
    pt.pressed       = next_debounced;
    pt.just_pressed  = (!debounced_down_ && next_debounced);
    pt.just_released = (debounced_down_ && !next_debounced);
    debounced_down_  = next_debounced;
    return pt;
}

} // namespace bigtrak::ctrl
