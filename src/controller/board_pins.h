#pragma once

#include <cstdint>

namespace bigtrak::ctrl::pins {

// Power latch & battery monitor (Waveshare ESP32-S3-Touch-LCD-2.8 V1 & V2)
constexpr int kPowerHold  = 7; // Drive HIGH immediately at boot to stay powered on battery
constexpr int kPowerKey   = 6; // Active LOW power button
constexpr int kBatteryAdc = 8; // ~1/3 divider to VBAT (analogReadMilliVolts * 3)
constexpr int kBootButton = 0;

// ST7789 240x320 SPI LCD (write-only)
constexpr int kLcdMosi      = 45;
constexpr int kLcdSclk      = 40;
constexpr int kLcdCs        = 42;
constexpr int kLcdDc        = 41;
constexpr int kLcdRst       = 39;
constexpr int kLcdMiso      = -1;
constexpr int kLcdBacklight = 5;

// Capacitive Touch V2 = CST3530 on dedicated Wire1 I2C bus (address 0x58)
constexpr int kTouchSda        = 1;
constexpr int kTouchScl        = 3;
constexpr int kTouchInt        = 4;
constexpr int kTouchRst        = 2;
constexpr uint32_t kTouchI2cHz = 400000;
constexpr uint8_t kCst3530Addr = 0x58;

// PCM5101A I2S DAC + APA2068 stereo amp
constexpr int kI2sBclk = 48;
constexpr int kI2sLrc  = 38;
constexpr int kI2sDout = 47;

} // namespace bigtrak::ctrl::pins
