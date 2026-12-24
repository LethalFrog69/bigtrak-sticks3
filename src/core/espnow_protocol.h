#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "core/command.h"
#include "core/telemetry.h"

namespace bigtrak::core {

constexpr uint8_t kEspNowChannel = 1;
constexpr uint16_t kEspNowMagic  = 0x4254; // "BT"
constexpr uint8_t kEspNowVersion = 1;
constexpr std::array<uint8_t, 6> kBroadcastMac = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

enum class EspNowMsgType : uint8_t {
    RunProgram = 1,
    Action     = 2,
    Telemetry  = 3,
    Ack        = 4
};

enum class EspNowAction : uint8_t {
    Ping     = 0,
    Stop     = 1,
    SetMute  = 2,
    RecalImu = 3
};

constexpr uint8_t kTelFlagRunning  = (1U << 0);
constexpr uint8_t kTelFlagMuted    = (1U << 1);
constexpr uint8_t kTelFlagEstop    = (1U << 2);
constexpr uint8_t kTelFlagI2cOk    = (1U << 3);
constexpr uint8_t kTelFlagCharging = (1U << 4);
constexpr uint8_t kTelFlagExtPower = (1U << 5);
constexpr uint8_t kTelFlagIsTurn   = (1U << 6);

struct __attribute__((packed)) WireCommand {
    uint8_t op;
    uint16_t param;
    uint8_t aux;
};
static_assert(sizeof(WireCommand) == 4, "WireCommand must be 4 bytes");

struct __attribute__((packed)) EspNowRunPacket {
    uint16_t magic;
    uint8_t version;
    uint8_t type;
    uint16_t seq;
    uint8_t count;
    WireCommand cmds[kMaxProgramLength];
    uint16_t crc16;
};
static_assert(sizeof(EspNowRunPacket) == 137, "EspNowRunPacket must be 137 bytes");

struct __attribute__((packed)) EspNowActionPacket {
    uint16_t magic;
    uint8_t version;
    uint8_t type;
    uint16_t seq;
    uint8_t action;
    uint8_t arg;
    uint16_t crc16;
};
static_assert(sizeof(EspNowActionPacket) == 10, "EspNowActionPacket must be 10 bytes");

struct __attribute__((packed)) EspNowAckPacket {
    uint16_t magic;
    uint8_t version;
    uint8_t type;
    uint16_t seq;
    uint8_t ok;
    uint8_t running;
    uint16_t crc16;
};
static_assert(sizeof(EspNowAckPacket) == 10, "EspNowAckPacket must be 10 bytes");

struct __attribute__((packed)) EspNowTelemetryPacket {
    uint16_t magic;
    uint8_t version;
    uint8_t type;
    uint16_t seq;
    uint8_t flags;
    uint8_t step;
    uint8_t length;
    uint8_t op;
    uint16_t param;
    uint8_t next_op;
    uint16_t next_param;
    int16_t heading_10x;
    int16_t rem_deg_10x;
    int16_t rem_units_10x;
    int8_t batt_pct;
    int16_t batt_mv;
    uint16_t crc16;
};
static_assert(sizeof(EspNowTelemetryPacket) == 26, "EspNowTelemetryPacket must be 26 bytes");

inline uint16_t crc16Ccitt(const uint8_t* data, std::size_t len) noexcept {
    uint16_t crc = 0xFFFFU;
    for (std::size_t i = 0; i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (uint8_t b = 0; b < 8; ++b) {
            crc = (crc & 0x8000U) ? static_cast<uint16_t>((crc << 1) ^ 0x1021U)
                                  : static_cast<uint16_t>(crc << 1);
        }
    }
    return crc;
}

template <typename PacketT>
inline void finalizePacketCrc(PacketT& pkt) noexcept {
    pkt.crc16 = crc16Ccitt(reinterpret_cast<const uint8_t*>(&pkt), sizeof(PacketT) - sizeof(uint16_t));
}

template <typename PacketT>
inline bool validatePacketHeaderAndCrc(const PacketT& pkt, EspNowMsgType expected_type) noexcept {
    if (pkt.magic != kEspNowMagic || pkt.version != kEspNowVersion ||
        pkt.type != static_cast<uint8_t>(expected_type)) {
        return false;
    }
    const uint16_t expected_crc = crc16Ccitt(
        reinterpret_cast<const uint8_t*>(&pkt), sizeof(PacketT) - sizeof(uint16_t));
    return pkt.crc16 == expected_crc;
}

inline void encodeRunPacket(EspNowRunPacket& pkt,
                            uint16_t seq,
                            const ProgramBuffer& buf,
                            std::size_t count) noexcept {
    std::memset(&pkt, 0, sizeof(pkt));
    pkt.magic   = kEspNowMagic;
    pkt.version = kEspNowVersion;
    pkt.type    = static_cast<uint8_t>(EspNowMsgType::RunProgram);
    pkt.seq     = seq;
    const std::size_t clamped = std::min(count, kMaxProgramLength);
    pkt.count   = static_cast<uint8_t>(clamped);
    for (std::size_t i = 0; i < clamped; ++i) {
        pkt.cmds[i].op    = static_cast<uint8_t>(buf[i].op);
        pkt.cmds[i].param = buf[i].param;
        pkt.cmds[i].aux   = buf[i].aux;
    }
    finalizePacketCrc(pkt);
}

inline bool decodeRunPacket(const uint8_t* data,
                            std::size_t len,
                            uint16_t& seq_out,
                            ProgramBuffer& buf_out,
                            std::size_t& count_out) noexcept {
    if (!data || len != sizeof(EspNowRunPacket)) {
        return false;
    }
    EspNowRunPacket pkt{};
    std::memcpy(&pkt, data, sizeof(pkt));
    if (!validatePacketHeaderAndCrc(pkt, EspNowMsgType::RunProgram)) {
        return false;
    }
    if (pkt.count == 0 || pkt.count > kMaxProgramLength) {
        return false;
    }
    seq_out   = pkt.seq;
    count_out = pkt.count;
    buf_out.fill(Command{});
    for (std::size_t i = 0; i < pkt.count; ++i) {
        Command c{};
        c.op    = static_cast<OpCode>(pkt.cmds[i].op);
        c.param = pkt.cmds[i].param;
        c.aux   = pkt.cmds[i].aux;
        if (!c.isValid()) {
            return false;
        }
        buf_out[i] = c;
    }
    return true;
}

inline void encodeActionPacket(EspNowActionPacket& pkt,
                               uint16_t seq,
                               EspNowAction action,
                               uint8_t arg = 0) noexcept {
    pkt.magic   = kEspNowMagic;
    pkt.version = kEspNowVersion;
    pkt.type    = static_cast<uint8_t>(EspNowMsgType::Action);
    pkt.seq     = seq;
    pkt.action  = static_cast<uint8_t>(action);
    pkt.arg     = arg;
    finalizePacketCrc(pkt);
}

inline bool decodeActionPacket(const uint8_t* data,
                               std::size_t len,
                               uint16_t& seq_out,
                               EspNowAction& action_out,
                               uint8_t& arg_out) noexcept {
    if (!data || len != sizeof(EspNowActionPacket)) {
        return false;
    }
    EspNowActionPacket pkt{};
    std::memcpy(&pkt, data, sizeof(pkt));
    if (!validatePacketHeaderAndCrc(pkt, EspNowMsgType::Action)) {
        return false;
    }
    seq_out    = pkt.seq;
    action_out = static_cast<EspNowAction>(pkt.action);
    arg_out    = pkt.arg;
    return true;
}

inline void encodeAckPacket(EspNowAckPacket& pkt,
                            uint16_t seq,
                            bool ok,
                            bool running) noexcept {
    pkt.magic   = kEspNowMagic;
    pkt.version = kEspNowVersion;
    pkt.type    = static_cast<uint8_t>(EspNowMsgType::Ack);
    pkt.seq     = seq;
    pkt.ok      = ok ? 1 : 0;
    pkt.running = running ? 1 : 0;
    finalizePacketCrc(pkt);
}

inline bool decodeAckPacket(const uint8_t* data,
                            std::size_t len,
                            uint16_t& seq_out,
                            bool& ok_out,
                            bool& running_out) noexcept {
    if (!data || len != sizeof(EspNowAckPacket)) {
        return false;
    }
    EspNowAckPacket pkt{};
    std::memcpy(&pkt, data, sizeof(pkt));
    if (!validatePacketHeaderAndCrc(pkt, EspNowMsgType::Ack)) {
        return false;
    }
    seq_out     = pkt.seq;
    ok_out      = (pkt.ok != 0);
    running_out = (pkt.running != 0);
    return true;
}

inline void encodeTelemetryPacket(EspNowTelemetryPacket& pkt,
                                  uint16_t seq,
                                  const TelemetrySnapshot& snap,
                                  bool i2c_ok) noexcept {
    pkt.magic      = kEspNowMagic;
    pkt.version    = kEspNowVersion;
    pkt.type       = static_cast<uint8_t>(EspNowMsgType::Telemetry);
    pkt.seq        = seq;
    uint8_t flags  = 0;
    if (snap.running)          flags |= kTelFlagRunning;
    if (snap.muted)            flags |= kTelFlagMuted;
    if (snap.estop)            flags |= kTelFlagEstop;
    if (i2c_ok)                flags |= kTelFlagI2cOk;
    if (snap.battery.charging) flags |= kTelFlagCharging;
    if (snap.battery.ext_power) flags |= kTelFlagExtPower;
    if (snap.is_turn)          flags |= kTelFlagIsTurn;
    pkt.flags         = flags;
    pkt.step          = static_cast<uint8_t>(std::min<std::size_t>(snap.step, 255));
    pkt.length        = static_cast<uint8_t>(std::min<std::size_t>(snap.length, 255));
    pkt.op            = static_cast<uint8_t>(snap.op);
    pkt.param         = snap.param;
    pkt.next_op       = static_cast<uint8_t>(snap.next_op);
    pkt.next_param    = snap.next_param;
    pkt.heading_10x   = static_cast<int16_t>(std::lround(snap.heading_deg * 10.0f));
    pkt.rem_deg_10x   = static_cast<int16_t>(std::lround(snap.rem_deg * 10.0f));
    pkt.rem_units_10x = static_cast<int16_t>(std::lround(snap.rem_units * 10.0f));
    pkt.batt_pct      = snap.battery.pct;
    pkt.batt_mv       = snap.battery.mv;
    finalizePacketCrc(pkt);
}

inline bool decodeTelemetryPacket(const uint8_t* data,
                                  std::size_t len,
                                  uint16_t& seq_out,
                                  TelemetrySnapshot& snap_out,
                                  bool& i2c_ok_out) noexcept {
    if (!data || len != sizeof(EspNowTelemetryPacket)) {
        return false;
    }
    EspNowTelemetryPacket pkt{};
    std::memcpy(&pkt, data, sizeof(pkt));
    if (!validatePacketHeaderAndCrc(pkt, EspNowMsgType::Telemetry)) {
        return false;
    }
    seq_out                = pkt.seq;
    snap_out               = TelemetrySnapshot{};
    snap_out.running       = (pkt.flags & kTelFlagRunning) != 0;
    snap_out.muted         = (pkt.flags & kTelFlagMuted) != 0;
    snap_out.estop         = (pkt.flags & kTelFlagEstop) != 0;
    i2c_ok_out             = (pkt.flags & kTelFlagI2cOk) != 0;
    snap_out.battery.charging  = (pkt.flags & kTelFlagCharging) != 0;
    snap_out.battery.ext_power = (pkt.flags & kTelFlagExtPower) != 0;
    snap_out.is_turn       = (pkt.flags & kTelFlagIsTurn) != 0;
    snap_out.step          = pkt.step;
    snap_out.length        = pkt.length;
    snap_out.op            = static_cast<OpCode>(pkt.op);
    snap_out.param         = pkt.param;
    snap_out.next_op       = static_cast<OpCode>(pkt.next_op);
    snap_out.next_param    = pkt.next_param;
    snap_out.heading_deg   = static_cast<float>(pkt.heading_10x) / 10.0f;
    snap_out.rem_deg       = static_cast<float>(pkt.rem_deg_10x) / 10.0f;
    snap_out.rem_units     = static_cast<float>(pkt.rem_units_10x) / 10.0f;
    snap_out.battery.pct   = pkt.batt_pct;
    snap_out.battery.mv    = pkt.batt_mv;
    return true;
}

} // namespace bigtrak::core
