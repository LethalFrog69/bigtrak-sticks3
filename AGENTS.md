# AGENTS.md — Engineering Rules for `bigtrak-sticks3`

Follow these rules whenever modifying, extending, or building this repository.

## 1. Modern C/C++ Standards
- Target **C++17** (`-std=gnu++17`) or newer. Use `constexpr`, `enum class`, `std::array`, fixed-width integer types (`uint8_t`, `int16_t`, etc.), and `[[nodiscard]]` where appropriate.
- Compile cleanly with `-Wall -Wextra` and avoid suppressing warnings without a clear comment explaining why.
- Prefer **non-blocking state machines** (`millis()` timers and interrupt flags) over long `delay()` calls inside `loop()`.
- Avoid dynamic heap allocations (`String`, `new`, `std::vector` resizing) in hot loops and packet handlers; prefer stack/static buffers.
- Keep wire-protocol structs explicitly packed (`__attribute__((packed))`) with fixed-width fields and a `static_assert` on expected byte size when finalizing protocols.

## 2. Clean Folder & Build Separation (Fast Incremental Builds)
- **Never** dump UI, RF, IMU, and logic into a single giant `main.cpp`. Split into small, focused `.h` / `.cpp` modules with minimal `#include` graphs.
- Use `#pragma once` in headers and forward declarations where possible so touching one UI file does not recompile the radio HAL.
- Keep **`build_src_filter`** isolated per PlatformIO environment (`m5stack-sticks3`, `native`, `sticks3-bench`) so building one never compiles another source files.
- Keep `lib/sticks3_hal/` strictly hardware-focused and game-agnostic.

## 3. Staged Verification Workflow
1. Always verify compilation of the target environment after edits:
   ```bash
   pio run -e m5stack-sticks3
   pio run -e native
   pio run -e sticks3-bench
   ```
2. Preserve existing serial debug commands so automated/bench testing stays fast.
3. Do not enable ESP32 Flash Encryption or Secure Boot eFuses.
