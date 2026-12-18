#include "net/web_api.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <algorithm>
#include <string>
#include <vector>

#include "core/command.h"
#include "core/telemetry.h"

namespace bigtrak::net {

namespace {

std::size_t parseProgramArray(JsonArrayConst arr, ProgramBuffer& buf) {
    std::size_t len = 0;
    for (JsonObjectConst item : arr) {
        if (len >= kMaxProgramLength) {
            break;
        }
        Command c{};
        c.op    = parseOp(item["op"] | "NOP");
        c.param = item["param"] | 0;
        c.aux   = item["aux"] | 0;
        if (c.isValid()) {
            buf[len++] = c;
        }
    }
    return len;
}

} // namespace

void WebApi::begin(AppContext& ctx) {
    server_.on("/", HTTP_GET, [this]() {
        File file = LittleFS.open("/index.html", "r");
        if (!file) {
            server_.send(404, "text/plain", "index.html missing (run uploadfs)");
            return;
        }
        server_.streamFile(file, "text/html");
        file.close();
    });

    server_.on("/api/status", HTTP_GET, [this, &ctx]() {
        const uint32_t now_ms = millis();
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        const auto snap = core::captureTelemetry(
            ctx.sequencer, ctx.motion, ctx.imu, now_ms, ctx.battery,
            ctx.sfx.isMuted(), ctx.estop_active.load());
        const bool imu_cal = ctx.imu.calibration().is_calibrated;
        xSemaphoreGive(ctx.state_mtx);

        JsonDocument doc;
        core::telemetryToJson(snap, doc);
        doc["imu_cal"]      = imu_cal;
        doc["muted"]        = ctx.sfx.isMuted();
        doc["estop"]        = ctx.estop_active.load();
        doc["i2c_ok"]       = ctx.i2c_ok;
        doc["custom_stm32"] = ctx.rover.hasCustomStm32Fw();
        doc["free_heap"]    = ESP.getFreeHeap();
        if (ctx.motion_task) {
            doc["motion_stack_hwm"] = uxTaskGetStackHighWaterMark(ctx.motion_task);
        }
        if (ctx.comms_task) {
            doc["comms_stack_hwm"] = uxTaskGetStackHighWaterMark(ctx.comms_task);
        }
#if defined(DISABLE_MOTORS) || defined(DRY_RUN)
        doc["dry_run"] = true;
#else
        doc["dry_run"] = false;
#endif

        String out;
        serializeJson(doc, out);
        server_.send(200, "application/json", out);
    });

    server_.on("/api/logs", HTTP_GET, [this, &ctx]() {
        JsonDocument doc;
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        ctx.log.toJson(doc);
        xSemaphoreGive(ctx.state_mtx);

        String out;
        serializeJson(doc, out);
        server_.send(200, "application/json", out);
    });

    server_.on("/api/audio", HTTP_POST, [this, &ctx]() {
        JsonDocument doc;
        if (deserializeJson(doc, server_.arg("plain"))) {
            server_.send(400, "application/json", "{\"error\":\"bad json\"}");
            return;
        }
        const bool muted = doc["muted"] | ctx.sfx.isMuted();
        ctx.sfx.setMuted(muted);
        server_.send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/recal", HTTP_POST, [this, &ctx]() {
        ctx.recal_requested.store(true);
        server_.send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/calibration", HTTP_GET, [this, &ctx]() {
        core::CalibrationData cal{};
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        cal.motion            = ctx.motion.params();
        cal.deadband_pwm      = ctx.rover.config().deadband_pwm;
        cal.gripper_open_deg  = ctx.rover.config().gripper_open_deg;
        cal.gripper_close_deg = ctx.rover.config().gripper_close_deg;
        xSemaphoreGive(ctx.state_mtx);

        JsonDocument doc;
        doc["ms_per_unit"]       = cal.motion.ms_per_unit;
        doc["cruise_speed"]      = cal.motion.cruise_speed;
        doc["max_turn_speed"]    = cal.motion.max_turn_speed;
        doc["kp_turn"]           = cal.motion.kp_turn;
        doc["kd_turn"]           = cal.motion.kd_turn;
        doc["deadband_pwm"]      = cal.deadband_pwm;
        doc["gripper_open_deg"]  = cal.gripper_open_deg;
        doc["gripper_close_deg"] = cal.gripper_close_deg;

        String out;
        serializeJson(doc, out);
        server_.send(200, "application/json", out);
    });

    server_.on("/api/calibration", HTTP_POST, [this, &ctx]() {
        JsonDocument doc;
        if (deserializeJson(doc, server_.arg("plain"))) {
            server_.send(400, "application/json", "{\"error\":\"bad json\"}");
            return;
        }

        core::CalibrationData cal{};
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        cal.motion            = ctx.motion.params();
        cal.deadband_pwm      = ctx.rover.config().deadband_pwm;
        cal.gripper_open_deg  = ctx.rover.config().gripper_open_deg;
        cal.gripper_close_deg = ctx.rover.config().gripper_close_deg;

        cal.motion.ms_per_unit = static_cast<uint32_t>(
            std::clamp<int>(doc["ms_per_unit"] | static_cast<int>(cal.motion.ms_per_unit), 100, 5000));
        cal.motion.cruise_speed = static_cast<int8_t>(
            std::clamp<int>(doc["cruise_speed"] | static_cast<int>(cal.motion.cruise_speed), 15, 100));
        cal.motion.max_turn_speed = static_cast<int8_t>(
            std::clamp<int>(doc["max_turn_speed"] | static_cast<int>(cal.motion.max_turn_speed), 15, 100));
        cal.motion.kp_turn = std::clamp<float>(
            doc["kp_turn"] | cal.motion.kp_turn, 0.1f, 10.0f);
        cal.motion.kd_turn = std::clamp<float>(
            doc["kd_turn"] | cal.motion.kd_turn, 0.0f, 5.0f);
        cal.deadband_pwm = static_cast<int8_t>(
            std::clamp<int>(doc["deadband_pwm"] | static_cast<int>(cal.deadband_pwm), 0, 60));
        cal.gripper_open_deg = static_cast<uint8_t>(
            std::clamp<int>(doc["gripper_open_deg"] | static_cast<int>(cal.gripper_open_deg), 0, 180));
        cal.gripper_close_deg = static_cast<uint8_t>(
            std::clamp<int>(doc["gripper_close_deg"] | static_cast<int>(cal.gripper_close_deg), 0, 180));

        ctx.motion.setParams(cal.motion);
        ctx.rover.setDeadband(cal.deadband_pwm);
        ctx.rover.setGripperAngles(cal.gripper_open_deg, cal.gripper_close_deg);
        ctx.log.push(millis(), "Calibration updated");
        xSemaphoreGive(ctx.state_mtx);

        ctx.storage.saveCalibration(cal);
        server_.send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/run", HTTP_POST, [this, &ctx]() {
        JsonDocument doc;
        if (deserializeJson(doc, server_.arg("plain"))) {
            ctx.sfx.play(hw::SoundEffect::Error, millis());
            server_.send(400, "application/json", "{\"error\":\"bad json\"}");
            return;
        }

        ProgramBuffer buf{};
        const std::size_t len = parseProgramArray(doc["program"].as<JsonArrayConst>(), buf);
        if (len == 0) {
            ctx.sfx.play(hw::SoundEffect::Error, millis());
            server_.send(400, "application/json", "{\"error\":\"empty program\"}");
            return;
        }

        const uint32_t now_ms = millis();
        ctx.estop_active.store(false);
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        ctx.sequencer.load(buf, len);
        ctx.sequencer.start(now_ms);
        ctx.log.push(now_ms, "RUN started");
        xSemaphoreGive(ctx.state_mtx);

        ctx.sfx.play(hw::SoundEffect::Go, now_ms);
        server_.send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/stop", HTTP_POST, [this, &ctx]() {
        const uint32_t now_ms = millis();
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        ctx.sequencer.stop();
        ctx.log.push(now_ms, "HTTP stop");
        xSemaphoreGive(ctx.state_mtx);

        ctx.sfx.play(hw::SoundEffect::Clear, now_ms);
        server_.send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/programs", HTTP_GET, [this, &ctx]() {
        if (server_.hasArg("name")) {
            const std::string path = core::Storage::programPath(server_.arg("name").c_str());
            if (path.empty()) {
                server_.send(400, "application/json", "{\"error\":\"invalid name\"}");
                return;
            }
            File f = LittleFS.open(path.c_str(), "r");
            if (!f) {
                server_.send(404, "application/json", "{\"error\":\"not found\"}");
                return;
            }
            server_.streamFile(f, "application/json");
            f.close();
            return;
        }

        std::vector<std::string> names;
        ctx.storage.listPrograms(names);
        JsonDocument doc;
        JsonArray arr = doc["programs"].to<JsonArray>();
        for (const auto& n : names) {
            arr.add(n.c_str());
        }
        String out;
        serializeJson(doc, out);
        server_.send(200, "application/json", out);
    });

    server_.on("/api/programs", HTTP_POST, [this, &ctx]() {
        JsonDocument doc;
        if (deserializeJson(doc, server_.arg("plain"))) {
            server_.send(400, "application/json", "{\"error\":\"bad json\"}");
            return;
        }
        const char* name = doc["name"] | "";
        ProgramBuffer buf{};
        const std::size_t len = parseProgramArray(doc["program"].as<JsonArrayConst>(), buf);
        const bool ok = (len > 0) && ctx.storage.saveProgram(name, buf, len);
        server_.send(ok ? 200 : 400, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"save failed\"}");
    });

    server_.on("/api/programs", HTTP_DELETE, [this, &ctx]() {
        const bool ok = server_.hasArg("name") && ctx.storage.deleteProgram(server_.arg("name").c_str());
        server_.send(ok ? 200 : 404, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"delete failed\"}");
    });

    server_.begin();
}

void WebApi::handleClient() {
    server_.handleClient();
}

} // namespace bigtrak::net
