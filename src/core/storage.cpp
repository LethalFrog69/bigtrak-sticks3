#include "core/storage.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

#include "core/program_name.h"

namespace bigtrak::core {

bool Storage::begin() {
    if (!LittleFS.begin(true)) {
        return false;
    }
    if (!LittleFS.exists(kProgramsDir)) {
        LittleFS.mkdir(kProgramsDir);
    }
    return true;
}

std::string Storage::programPath(const char* raw_name) {
    const std::string clean = sanitizeProgramName(raw_name);
    if (clean.empty()) {
        return {};
    }
    return std::string(kProgramsDir) + "/" + clean + ".json";
}

bool Storage::loadCalibration(CalibrationData& cal) {
    File f = LittleFS.open(kCalibrationPath, "r");
    if (!f) {
        return false;
    }
    JsonDocument doc;
    const auto err = deserializeJson(doc, f);
    f.close();
    if (err) {
        return false;
    }
    cal.motion.ms_per_unit    = doc["ms_per_unit"]       | cal.motion.ms_per_unit;
    cal.motion.cruise_speed   = doc["cruise_speed"]      | cal.motion.cruise_speed;
    cal.motion.max_turn_speed = doc["max_turn_speed"]    | cal.motion.max_turn_speed;
    cal.motion.kp_turn        = doc["kp_turn"]           | cal.motion.kp_turn;
    cal.motion.kd_turn        = doc["kd_turn"]           | cal.motion.kd_turn;
    cal.deadband_pwm          = doc["deadband_pwm"]      | cal.deadband_pwm;
    cal.gripper_open_deg      = doc["gripper_open_deg"]  | cal.gripper_open_deg;
    cal.gripper_close_deg     = doc["gripper_close_deg"] | cal.gripper_close_deg;
    return true;
}

bool Storage::saveCalibration(const CalibrationData& cal) {
    File f = LittleFS.open(kCalibrationPath, "w");
    if (!f) {
        return false;
    }
    JsonDocument doc;
    doc["ms_per_unit"]       = cal.motion.ms_per_unit;
    doc["cruise_speed"]      = cal.motion.cruise_speed;
    doc["max_turn_speed"]    = cal.motion.max_turn_speed;
    doc["kp_turn"]           = cal.motion.kp_turn;
    doc["kd_turn"]           = cal.motion.kd_turn;
    doc["deadband_pwm"]      = cal.deadband_pwm;
    doc["gripper_open_deg"]  = cal.gripper_open_deg;
    doc["gripper_close_deg"] = cal.gripper_close_deg;
    const bool ok = (serializeJson(doc, f) > 0);
    f.close();
    return ok;
}

bool Storage::saveProgram(const char* name, const ProgramBuffer& buf, std::size_t length) {
    const std::string clean = sanitizeProgramName(name);
    if (clean.empty()) {
        return false;
    }
    const std::string path = std::string(kProgramsDir) + "/" + clean + ".json";

    File f = LittleFS.open(path.c_str(), "w");
    if (!f) {
        return false;
    }

    JsonDocument doc;
    doc["name"] = clean.c_str();
    JsonArray arr = doc["program"].to<JsonArray>();
    for (std::size_t i = 0; i < length && i < kMaxProgramLength; ++i) {
        JsonObject item = arr.add<JsonObject>();
        item["op"]    = opToString(buf[i].op);
        item["param"] = buf[i].param;
        item["aux"]   = buf[i].aux;
    }
    const bool ok = (serializeJson(doc, f) > 0);
    f.close();
    return ok;
}

bool Storage::loadProgram(const char* name, ProgramBuffer& buf, std::size_t& length) {
    const std::string path = programPath(name);
    if (path.empty()) {
        return false;
    }

    File f = LittleFS.open(path.c_str(), "r");
    if (!f) {
        return false;
    }

    JsonDocument doc;
    const auto err = deserializeJson(doc, f);
    f.close();
    if (err) {
        return false;
    }

    length = 0;
    for (JsonObjectConst item : doc["program"].as<JsonArrayConst>()) {
        if (length >= kMaxProgramLength) {
            break;
        }
        Command c{};
        c.op    = parseOp(item["op"] | "NOP");
        c.param = item["param"] | 0;
        c.aux   = item["aux"] | 0;
        if (c.isValid()) {
            buf[length++] = c;
        }
    }
    return true;
}

bool Storage::deleteProgram(const char* name) {
    const std::string path = programPath(name);
    if (path.empty()) {
        return false;
    }
    return LittleFS.remove(path.c_str());
}

void Storage::listPrograms(std::vector<std::string>& out_names) {
    out_names.clear();
    File dir = LittleFS.open(kProgramsDir);
    if (!dir || !dir.isDirectory()) {
        return;
    }

    File entry = dir.openNextFile();
    while (entry) {
        if (!entry.isDirectory()) {
            std::string fn(entry.name());
            const auto slash = fn.find_last_of('/');
            if (slash != std::string::npos) {
                fn = fn.substr(slash + 1);
            }
            if (fn.size() > 5 && fn.substr(fn.size() - 5) == ".json") {
                out_names.push_back(fn.substr(0, fn.size() - 5));
            }
        }
        entry = dir.openNextFile();
    }
}

} // namespace bigtrak::core
