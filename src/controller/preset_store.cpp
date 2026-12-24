#include "controller/preset_store.h"

#include <Preferences.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "core/espnow_protocol.h"

namespace bigtrak::ctrl {

namespace {

constexpr const char* kNvsNamespace = "bt_presets";

struct BuiltinDef {
    const char* name;
    std::size_t length;
    Command cmds[8];
};

constexpr BuiltinDef kBuiltins[PresetStore::kBuiltinCount] = {
    {
        "Square",
        2,
        {
            {OpCode::Forward, 2, 0},
            {OpCode::TurnRight, 90, 0},
        }
    },
    {
        "Patrol",
        4,
        {
            {OpCode::Forward, 2, 0},
            {OpCode::Fire, 1, 0},
            {OpCode::TurnLeft, 180, 0},
            {OpCode::Forward, 2, 0},
        }
    },
    {
        "SpinFire",
        3,
        {
            {OpCode::TurnRight, 90, 0},
            {OpCode::Fire, 2, 0},
            {OpCode::Repeat, 3, 2},
        }
    },
    {
        "SlideBox",
        4,
        {
            {OpCode::Forward, 1, 0},
            {OpCode::StrafeRight, 1, 0},
            {OpCode::Reverse, 1, 0},
            {OpCode::StrafeLeft, 1, 0},
        }
    }
};

struct __attribute__((packed)) StoredSlotBlob {
    uint8_t magic;
    uint8_t count;
    core::WireCommand cmds[kMaxProgramLength];
};

void slotKey(std::size_t slot, char* out, std::size_t cap) {
    std::snprintf(out, cap, "slot%u", static_cast<unsigned>(slot));
}

} // namespace

void PresetStore::begin() {
    refreshSlotLengths();
}

void PresetStore::refreshSlotLengths() {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, true)) {
        slot_lengths_.fill(0);
        return;
    }
    for (std::size_t i = 0; i < kUserSlots; ++i) {
        char key[12]{};
        slotKey(i, key, sizeof(key));
        StoredSlotBlob blob{};
        const std::size_t got = prefs.getBytes(key, &blob, sizeof(blob));
        if (got == sizeof(blob) && blob.magic == 0xB7 && blob.count <= kMaxProgramLength) {
            slot_lengths_[i] = blob.count;
        } else {
            slot_lengths_[i] = 0;
        }
    }
    prefs.end();
}

PresetInfo PresetStore::builtinInfo(std::size_t idx) const noexcept {
    if (idx >= kBuiltinCount) {
        return {"", 0, true};
    }
    return {kBuiltins[idx].name, kBuiltins[idx].length, true};
}

std::size_t PresetStore::loadBuiltin(std::size_t idx, ProgramBuffer& out) const noexcept {
    out.fill(Command{});
    if (idx >= kBuiltinCount) {
        return 0;
    }
    const std::size_t len = kBuiltins[idx].length;
    for (std::size_t i = 0; i < len; ++i) {
        out[i] = kBuiltins[idx].cmds[i];
    }
    // Expand Square into 4 sides via Repeat so it traces a full square
    if (idx == 0) {
        out[2] = Command{OpCode::Repeat, 3, 2};
        return 3;
    }
    return len;
}

std::size_t PresetStore::userSlotLength(std::size_t slot) const noexcept {
    return (slot < kUserSlots) ? slot_lengths_[slot] : 0;
}

std::size_t PresetStore::loadUserSlot(std::size_t slot, ProgramBuffer& out) const noexcept {
    out.fill(Command{});
    if (slot >= kUserSlots) {
        return 0;
    }
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, true)) {
        return 0;
    }
    char key[12]{};
    slotKey(slot, key, sizeof(key));
    StoredSlotBlob blob{};
    const std::size_t got = prefs.getBytes(key, &blob, sizeof(blob));
    prefs.end();

    if (got != sizeof(blob) || blob.magic != 0xB7 || blob.count > kMaxProgramLength) {
        return 0;
    }
    for (std::size_t i = 0; i < blob.count; ++i) {
        out[i].op    = static_cast<OpCode>(blob.cmds[i].op);
        out[i].param = blob.cmds[i].param;
        out[i].aux   = blob.cmds[i].aux;
    }
    return blob.count;
}

bool PresetStore::saveUserSlot(std::size_t slot, const ProgramBuffer& buf, std::size_t len) {
    if (slot >= kUserSlots) {
        return false;
    }
    const std::size_t clamped = std::min(len, kMaxProgramLength);
    StoredSlotBlob blob{};
    blob.magic = 0xB7;
    blob.count = static_cast<uint8_t>(clamped);
    for (std::size_t i = 0; i < clamped; ++i) {
        blob.cmds[i].op    = static_cast<uint8_t>(buf[i].op);
        blob.cmds[i].param = buf[i].param;
        blob.cmds[i].aux   = buf[i].aux;
    }

    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, false)) {
        return false;
    }
    char key[12]{};
    slotKey(slot, key, sizeof(key));
    const std::size_t written = prefs.putBytes(key, &blob, sizeof(blob));
    prefs.end();

    if (written == sizeof(blob)) {
        slot_lengths_[slot] = clamped;
        return true;
    }
    return false;
}

} // namespace bigtrak::ctrl
