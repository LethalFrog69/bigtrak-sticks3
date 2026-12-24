#pragma once

#include <LovyanGFX.hpp>

#include "controller/board_pins.h"

namespace bigtrak::ctrl {

class DisplayLgfx final : public lgfx::LGFX_Device {
public:
    DisplayLgfx() {
        {
            auto cfg = bus_.config();
            cfg.spi_host    = SPI2_HOST;
            cfg.spi_mode    = 0;
            cfg.freq_write  = 40000000;
            cfg.freq_read   = 16000000;
            cfg.spi_3wire   = false;
            cfg.use_lock    = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk    = pins::kLcdSclk;
            cfg.pin_mosi    = pins::kLcdMosi;
            cfg.pin_miso    = pins::kLcdMiso;
            cfg.pin_dc      = pins::kLcdDc;
            bus_.config(cfg);
            panel_.setBus(&bus_);
        }
        {
            auto cfg = panel_.config();
            cfg.pin_cs          = pins::kLcdCs;
            cfg.pin_rst         = pins::kLcdRst;
            cfg.pin_busy        = -1;
            cfg.panel_width     = 240;
            cfg.panel_height    = 320;
            cfg.offset_x        = 0;
            cfg.offset_y        = 0;
            cfg.offset_rotation = 0;
            cfg.dummy_read_pixel = 8;
            cfg.dummy_read_bits  = 1;
            cfg.readable        = false;
            cfg.invert          = true;
            cfg.rgb_order       = false;
            cfg.dlen_16bit      = false;
            cfg.bus_shared      = false;
            panel_.config(cfg);
        }
        {
            auto cfg = light_.config();
            cfg.pin_bl      = pins::kLcdBacklight;
            cfg.invert      = false;
            cfg.freq        = 12000;
            cfg.pwm_channel = 7;
            light_.config(cfg);
            panel_.setLight(&light_);
        }
        setPanel(&panel_);
    }

private:
    lgfx::Bus_SPI bus_;
    lgfx::Panel_ST7789 panel_;
    lgfx::Light_PWM light_;
};

} // namespace bigtrak::ctrl
