#include "hw/ble_service.h"

#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <algorithm>
#include <cstring>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>
#include <string>

namespace bigtrak::hw {

namespace {
constexpr const char* kServiceUuid       = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
constexpr const char* kCommandCharUuid   = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";
constexpr const char* kTelemetryCharUuid = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";

NimBLECharacteristic* g_telemetry_char = nullptr;
portMUX_TYPE g_rx_mux = portMUX_INITIALIZER_UNLOCKED;
char g_rx_buf[1024]{};
bool g_rx_pending = false;

class RxCallbacks final : public NimBLECharacteristicCallbacks {
public:
    void onWrite(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& /*connInfo*/) override {
        const std::string& val = pCharacteristic->getValue();
        if (val.empty()) {
            return;
        }
        const std::size_t copy_len = std::min(val.size(), sizeof(g_rx_buf) - 1);
        portENTER_CRITICAL(&g_rx_mux);
        std::memcpy(g_rx_buf, val.data(), copy_len);
        g_rx_buf[copy_len] = '\0';
        g_rx_pending = true;
        portEXIT_CRITICAL(&g_rx_mux);
    }
};

RxCallbacks g_rx_callbacks;
} // namespace

void BleService::begin(const char* device_name) {
    NimBLEDevice::init(device_name);
    NimBLEDevice::setMTU(512);

    server_ = NimBLEDevice::createServer();
    server_->advertiseOnDisconnect(true);

    NimBLEService* service = server_->createService(kServiceUuid);

    NimBLECharacteristic* rx_char = service->createCharacteristic(
        kCommandCharUuid,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
    );
    rx_char->setCallbacks(&g_rx_callbacks);

    g_telemetry_char = service->createCharacteristic(
        kTelemetryCharUuid,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY
    );

    server_->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(kServiceUuid);
    adv->enableScanResponse(true);
    adv->setName(device_name);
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

bool BleService::popCommand(char* out, std::size_t cap) noexcept {
    if (!out || cap == 0) {
        return false;
    }
    bool has = false;
    portENTER_CRITICAL(&g_rx_mux);
    if (g_rx_pending) {
        std::strncpy(out, g_rx_buf, cap - 1);
        out[cap - 1] = '\0';
        g_rx_pending = false;
        has = true;
    }
    portEXIT_CRITICAL(&g_rx_mux);
    return has;
}

} // namespace bigtrak::hw
