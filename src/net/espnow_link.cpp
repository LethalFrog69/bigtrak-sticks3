#include "net/espnow_link.h"

#include <Arduino.h>
#include <WiFi.h>
#include <cstring>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/portmacro.h>

#include "core/espnow_protocol.h"

namespace bigtrak::net {

namespace {

portMUX_TYPE g_rx_mux = portMUX_INITIALIZER_UNLOCKED;

bool g_has_pending_run = false;
uint8_t g_pending_run_mac[6]{};
uint16_t g_pending_run_seq = 0;
ProgramBuffer g_pending_run_buf{};
std::size_t g_pending_run_len = 0;

bool g_has_pending_action = false;
uint8_t g_pending_action_mac[6]{};
uint16_t g_pending_action_seq = 0;
core::EspNowAction g_pending_action = core::EspNowAction::Ping;
uint8_t g_pending_action_arg = 0;

void onEspNowRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
    if (!info || !info->src_addr || !data || len <= 0) {
        return;
    }

    uint16_t seq = 0;
    ProgramBuffer buf{};
    std::size_t count = 0;
    if (core::decodeRunPacket(data, static_cast<std::size_t>(len), seq, buf, count)) {
        portENTER_CRITICAL_ISR(&g_rx_mux);
        std::memcpy(g_pending_run_mac, info->src_addr, 6);
        g_pending_run_seq = seq;
        g_pending_run_buf = buf;
        g_pending_run_len = count;
        g_has_pending_run = true;
        portEXIT_CRITICAL_ISR(&g_rx_mux);
        return;
    }

    core::EspNowAction action = core::EspNowAction::Ping;
    uint8_t arg = 0;
    if (core::decodeActionPacket(data, static_cast<std::size_t>(len), seq, action, arg)) {
        portENTER_CRITICAL_ISR(&g_rx_mux);
        std::memcpy(g_pending_action_mac, info->src_addr, 6);
        g_pending_action_seq = seq;
        g_pending_action     = action;
        g_pending_action_arg = arg;
        g_has_pending_action = true;
        portEXIT_CRITICAL_ISR(&g_rx_mux);
    }
}

} // namespace

bool EspNowLink::begin() {
    if (esp_now_init() != ESP_OK) {
        Serial.println("[ESPNOW] esp_now_init failed");
        return false;
    }
    if (esp_now_register_recv_cb(onEspNowRecv) != ESP_OK) {
        Serial.println("[ESPNOW] register_recv_cb failed");
        return false;
    }

    esp_now_peer_info_t bcast{};
    std::memcpy(bcast.peer_addr, core::kBroadcastMac.data(), 6);
    bcast.channel = 0; // follow current channel (ch 1)
    bcast.ifidx   = WIFI_IF_STA;
    bcast.encrypt = false;
    if (!esp_now_is_peer_exist(bcast.peer_addr)) {
        const esp_err_t err = esp_now_add_peer(&bcast);
        if (err != ESP_OK) {
            Serial.printf("[ESPNOW] add broadcast peer failed: %d\n", static_cast<int>(err));
            return false;
        }
    }

    initialized_ = true;
    Serial.printf("[ESPNOW] Ready on ch %u (STA MAC %s)\n",
                  static_cast<unsigned>(core::kEspNowChannel),
                  WiFi.macAddress().c_str());
    return true;
}

void EspNowLink::ensurePeer(const uint8_t* mac) {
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

void EspNowLink::sendAck(const uint8_t* mac, uint16_t seq, bool ok, bool running) {
    if (!initialized_ || !mac) {
        return;
    }
    ensurePeer(mac);
    core::EspNowAckPacket ack{};
    core::encodeAckPacket(ack, seq, ok, running);
    esp_now_send(mac, reinterpret_cast<const uint8_t*>(&ack), sizeof(ack));
}

void EspNowLink::poll(AppContext& ctx) {
    if (!initialized_) {
        return;
    }

    bool have_run = false;
    uint8_t run_mac[6]{};
    uint16_t run_seq = 0;
    ProgramBuffer run_buf{};
    std::size_t run_len = 0;

    bool have_action = false;
    uint8_t act_mac[6]{};
    uint16_t act_seq = 0;
    core::EspNowAction act = core::EspNowAction::Ping;
    uint8_t act_arg = 0;

    portENTER_CRITICAL(&g_rx_mux);
    if (g_has_pending_run) {
        have_run = true;
        std::memcpy(run_mac, g_pending_run_mac, 6);
        run_seq = g_pending_run_seq;
        run_buf = g_pending_run_buf;
        run_len = g_pending_run_len;
        g_has_pending_run = false;
    }
    if (g_has_pending_action) {
        have_action = true;
        std::memcpy(act_mac, g_pending_action_mac, 6);
        act_seq = g_pending_action_seq;
        act     = g_pending_action;
        act_arg = g_pending_action_arg;
        g_has_pending_action = false;
    }
    portEXIT_CRITICAL(&g_rx_mux);

    const uint32_t now_ms = millis();

    if (have_run) {
        const bool same_peer = has_peer_ && (std::memcmp(peer_mac_.data(), run_mac, 6) == 0);
        const bool dup = same_peer && has_last_seq_ && (last_seq_ == run_seq);
        if (!dup) {
            has_last_seq_ = true;
            last_seq_     = run_seq;
            ctx.estop_active.store(false);
            xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
            ctx.sequencer.load(run_buf, run_len);
            ctx.sequencer.start(now_ms);
            ctx.log.push(now_ms, "ESP-NOW RUN");
            xSemaphoreGive(ctx.state_mtx);
            ctx.sfx.play(hw::SoundEffect::Go, now_ms);
        }
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        const bool running = ctx.sequencer.isRunning();
        xSemaphoreGive(ctx.state_mtx);
        sendAck(run_mac, run_seq, true, running);
    }

    if (have_action) {
        const bool same_peer = has_peer_ && (std::memcmp(peer_mac_.data(), act_mac, 6) == 0);
        const bool dup = same_peer && has_last_seq_ && (last_seq_ == act_seq);
        bool running = false;
        if (!dup) {
            has_last_seq_ = true;
            last_seq_     = act_seq;
            switch (act) {
                case core::EspNowAction::Stop:
                    xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
                    ctx.sequencer.stop();
                    ctx.log.push(now_ms, "ESP-NOW STOP");
                    xSemaphoreGive(ctx.state_mtx);
                    ctx.estop_active.store(true);
                    ctx.sfx.play(hw::SoundEffect::Clear, now_ms);
                    break;
                case core::EspNowAction::SetMute:
                    ctx.sfx.setMuted(act_arg != 0);
                    break;
                case core::EspNowAction::RecalImu:
                    ctx.recal_requested.store(true);
                    break;
                case core::EspNowAction::Ping:
                default:
                    break;
            }
        }
        xSemaphoreTake(ctx.state_mtx, portMAX_DELAY);
        running = ctx.sequencer.isRunning();
        xSemaphoreGive(ctx.state_mtx);
        sendAck(act_mac, act_seq, true, running);
    }
}

void EspNowLink::broadcastTelemetry(const core::TelemetrySnapshot& snap,
                                    bool i2c_ok,
                                    uint32_t now_ms) {
    if (!initialized_ || (now_ms - last_telem_ms_) < 200) {
        return;
    }
    last_telem_ms_ = now_ms;

    core::EspNowTelemetryPacket pkt{};
    core::encodeTelemetryPacket(pkt, ++tx_seq_, snap, i2c_ok);
    esp_now_send(core::kBroadcastMac.data(),
                 reinterpret_cast<const uint8_t*>(&pkt),
                 sizeof(pkt));
}

} // namespace bigtrak::net
