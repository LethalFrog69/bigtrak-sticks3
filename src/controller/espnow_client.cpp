#include "controller/espnow_client.h"

#include <Arduino.h>
#include <WiFi.h>
#include <cstring>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>

namespace bigtrak::ctrl {

namespace {

portMUX_TYPE g_rx_mux = portMUX_INITIALIZER_UNLOCKED;

bool g_has_telem = false;
uint8_t g_telem_mac[6]{};
core::TelemetrySnapshot g_telem_snap{};
bool g_telem_i2c_ok = false;

bool g_has_ack = false;
uint8_t g_ack_mac[6]{};
uint16_t g_ack_seq = 0;
bool g_ack_ok = false;
bool g_ack_running = false;

void onClientRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
    if (!info || !info->src_addr || !data || len <= 0) {
        return;
    }

    uint16_t seq = 0;
    core::TelemetrySnapshot snap{};
    bool i2c_ok = false;
    if (core::decodeTelemetryPacket(data, static_cast<std::size_t>(len), seq, snap, i2c_ok)) {
        portENTER_CRITICAL_ISR(&g_rx_mux);
        std::memcpy(g_telem_mac, info->src_addr, 6);
        g_telem_snap   = snap;
        g_telem_i2c_ok = i2c_ok;
        g_has_telem    = true;
        portEXIT_CRITICAL_ISR(&g_rx_mux);
        return;
    }

    bool ok = false;
    bool running = false;
    if (core::decodeAckPacket(data, static_cast<std::size_t>(len), seq, ok, running)) {
        portENTER_CRITICAL_ISR(&g_rx_mux);
        std::memcpy(g_ack_mac, info->src_addr, 6);
        g_ack_seq     = seq;
        g_ack_ok      = ok;
        g_ack_running = running;
        g_has_ack     = true;
        portEXIT_CRITICAL_ISR(&g_rx_mux);
    }
}

} // namespace

bool EspNowClient::begin() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, true);
    esp_wifi_set_channel(core::kEspNowChannel, WIFI_SECOND_CHAN_NONE);

    if (esp_now_init() != ESP_OK) {
        Serial.println("[ESPNOW-C] esp_now_init failed");
        return false;
    }
    if (esp_now_register_recv_cb(onClientRecv) != ESP_OK) {
        Serial.println("[ESPNOW-C] register_recv_cb failed");
        return false;
    }

    esp_now_peer_info_t bcast{};
    std::memcpy(bcast.peer_addr, core::kBroadcastMac.data(), 6);
    bcast.channel = 0;
    bcast.ifidx   = WIFI_IF_STA;
    bcast.encrypt = false;
    if (!esp_now_is_peer_exist(bcast.peer_addr)) {
        esp_now_add_peer(&bcast);
    }

    initialized_ = true;
    Serial.printf("[ESPNOW-C] Ready on ch %u (MAC %s)\n",
                  static_cast<unsigned>(core::kEspNowChannel),
                  WiFi.macAddress().c_str());
    return true;
}

void EspNowClient::stop() {
    if (!initialized_) {
        return;
    }
    esp_now_deinit();
    WiFi.mode(WIFI_OFF);
    initialized_ = false;
    tx_pending_  = false;
    Serial.println("[ESPNOW-C] Radio off (sleep mode)");
}

void EspNowClient::ensurePeer(const uint8_t* mac) {
    if (!mac) {
        return;
    }
    if (!esp_now_is_peer_exist(mac)) {
        esp_now_peer_info_t peer{};
        std::memcpy(peer.peer_addr, mac, 6);
        peer.channel = 0;
        peer.ifidx   = WIFI_IF_STA;
        peer.encrypt = false;
        esp_now_add_peer(&peer);
    }
    std::memcpy(peer_mac_.data(), mac, 6);
    has_peer_ = true;
}

void EspNowClient::transmitCurrent(uint32_t now_ms) {
    if (!initialized_ || tx_len_ == 0) {
        return;
    }
    const uint8_t* dest = has_peer_ ? peer_mac_.data() : core::kBroadcastMac.data();
    esp_now_send(dest, tx_buf_, tx_len_);
    last_tx_ms_ = now_ms;
    ++tx_attempts_;
}

bool EspNowClient::sendProgram(const ProgramBuffer& buf, std::size_t count, uint32_t now_ms) {
    if (!initialized_ || count == 0 || count > kMaxProgramLength) {
        return false;
    }
    core::EspNowRunPacket pkt{};
    tx_seq_ = next_seq_++;
    core::encodeRunPacket(pkt, tx_seq_, buf, count);
    std::memcpy(tx_buf_, &pkt, sizeof(pkt));
    tx_len_             = sizeof(pkt);
    tx_pending_         = true;
    last_ack_timed_out_ = false;
    tx_attempts_        = 0;
    transmitCurrent(now_ms);
    return true;
}

bool EspNowClient::sendAction(core::EspNowAction action, uint8_t arg, uint32_t now_ms) {
    if (!initialized_) {
        return false;
    }
    core::EspNowActionPacket pkt{};
    tx_seq_ = next_seq_++;
    core::encodeActionPacket(pkt, tx_seq_, action, arg);
    std::memcpy(tx_buf_, &pkt, sizeof(pkt));
    tx_len_             = sizeof(pkt);
    tx_pending_         = true;
    last_ack_timed_out_ = false;
    tx_attempts_        = 0;
    transmitCurrent(now_ms);
    return true;
}

void EspNowClient::update(uint32_t now_ms) {
    if (!initialized_) {
        return;
    }

    bool got_telem = false;
    uint8_t tmac[6]{};
    core::TelemetrySnapshot tsnap{};
    bool ti2c = false;

    bool got_ack = false;
    uint8_t amac[6]{};
    uint16_t aseq = 0;

    portENTER_CRITICAL(&g_rx_mux);
    if (g_has_telem) {
        got_telem = true;
        std::memcpy(tmac, g_telem_mac, 6);
        tsnap = g_telem_snap;
        ti2c  = g_telem_i2c_ok;
        g_has_telem = false;
    }
    if (g_has_ack) {
        got_ack = true;
        std::memcpy(amac, g_ack_mac, 6);
        aseq = g_ack_seq;
        g_has_ack = false;
    }
    portEXIT_CRITICAL(&g_rx_mux);

    if (got_telem) {
        const bool was_connected = isConnected(now_ms);
        ensurePeer(tmac);
        telem_         = tsnap;
        rover_i2c_ok_  = ti2c;
        has_telemetry_ = true;
        last_rx_ms_    = now_ms;
        if (!was_connected) {
            link_up_event_ = true;
        }
    }

    if (got_ack) {
        ensurePeer(amac);
        last_rx_ms_ = now_ms;
        if (tx_pending_ && aseq == tx_seq_) {
            tx_pending_         = false;
            last_ack_timed_out_ = false;
        }
    }

    if (tx_pending_ && (now_ms - last_tx_ms_) >= 120U) {
        if (tx_attempts_ < 3U) {
            transmitCurrent(now_ms);
        } else {
            tx_pending_         = false;
            last_ack_timed_out_ = true;
        }
    }
}

} // namespace bigtrak::ctrl
