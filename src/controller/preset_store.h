#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/command.h"

namespace bigtrak::ctrl {

struct PresetInfo {
    const char* name;
    std::size_t length;
    bool is_builtin;
};

class PresetStore {
public:
    static constexpr std::size_t kBuiltinCount = 4;
    static constexpr std::size_t kUserSlots    = 4;

    void begin();

    PresetInfo builtinInfo(std::size_t idx) const noexcept;
    std::size_t loadBuiltin(std::size_t idx, ProgramBuffer& out) const noexcept;

    std::size_t userSlotLength(std::size_t slot) const noexcept;
    std::size_t loadUserSlot(std::size_t slot, ProgramBuffer& out) const noexcept;
    bool saveUserSlot(std::size_t slot, const ProgramBuffer& buf, std::size_t len);

private:
    std::array<std::size_t, kUserSlots> slot_lengths_{};
    void refreshSlotLengths();
};

} // namespace bigtrak::ctrl
