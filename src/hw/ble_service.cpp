#include "hw/ble_service.h"

#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <string>

namespace bigtrak::hw {

namespace {
constexpr const char* kServiceUuid       = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
constexpr const char* kTelemetryCharUuid = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";

NimBLECharacteristic* g_telemetry_char = nullptr;
} // namespace

void BleService::begin(const char* device_name) {
    NimBLEDevice::init(device_name);
    NimBLEDevice::setMTU(512);

    server_ = NimBLEDevice::createServer();
    server_->advertiseOnDisconnect(true);

    NimBLEService* service = server_->createService(kServiceUuid);

    g_telemetry_char = service->createCharacteristic(
        kTelemetryCharUuid,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY
    );

    server_->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(kServiceUuid);
    adv->start();
}

bool BleService::shouldNotify(uint32_t now_ms) const noexcept {
    if (!g_telemetry_char || !server_) {
        return false;
    }
    if (server_->getConnectedCount() == 0) {
        return false;
    }
    return (now_ms - last_notify_ms_) >= 200;
}

void BleService::notifyTelemetry(const core::TelemetrySnapshot& snap, uint32_t now_ms) {
    if (!shouldNotify(now_ms)) {
        return;
    }
    last_notify_ms_ = now_ms;

    JsonDocument doc;
    core::telemetryToJson(snap, doc);

    std::string out;
    serializeJson(doc, out);
    g_telemetry_char->setValue(out);
    g_telemetry_char->notify();
}

} // namespace bigtrak::hw
