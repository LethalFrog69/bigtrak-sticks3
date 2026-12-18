#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "core/command.h"
#include "core/motion_controller.h"

namespace bigtrak::core {

struct CalibrationData {
    MotionParams motion{};
    int8_t deadband_pwm{18};
    uint8_t gripper_open_deg{10};
    uint8_t gripper_close_deg{90};
};

class Storage {
public:
    static constexpr const char* kCalibrationPath = "/calibration.json";
    static constexpr const char* kProgramsDir     = "/programs";

    bool begin();

    bool loadCalibration(CalibrationData& cal);
    bool saveCalibration(const CalibrationData& cal);

    bool saveProgram(const char* name, const ProgramBuffer& buf, std::size_t length);
    bool loadProgram(const char* name, ProgramBuffer& buf, std::size_t& length);
    bool deleteProgram(const char* name);
    void listPrograms(std::vector<std::string>& out_names);

    [[nodiscard]] static std::string programPath(const char* raw_name);
};

} // namespace bigtrak::core
