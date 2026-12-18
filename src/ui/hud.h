#pragma once

#include <M5GFX.h>

#include "core/telemetry.h"

namespace bigtrak::ui {

class Hud {
public:
    void begin();
    void drawStatus(const char* status_line,
                    const core::TelemetrySnapshot& snap,
                    const char* ap_ssid,
                    bool estop = false,
                    bool muted = false,
                    bool i2c_ok = true);

private:
    M5Canvas canvas_{};
    bool ready_{false};
};

} // namespace bigtrak::ui
