#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#if __has_include(<ArduinoJson.h>)
#include <ArduinoJson.h>
#define BIGTRAK_HAS_ARDUINOJSON 1
#else
#define BIGTRAK_HAS_ARDUINOJSON 0
#endif

namespace bigtrak::core {

class EventLog {
public:
    static constexpr std::size_t kCapacity = 32;
    static constexpr std::size_t kMsgSize  = 48;

    struct Entry {
        uint32_t ms{0};
        char msg[kMsgSize]{};
    };

    void push(uint32_t now_ms, const char* text) noexcept {
        Entry& e = entries_[head_];
        e.ms = now_ms;
        if (text) {
            std::strncpy(e.msg, text, kMsgSize - 1);
            e.msg[kMsgSize - 1] = '\0';
        } else {
            e.msg[0] = '\0';
        }
        head_ = (head_ + 1) % kCapacity;
        if (count_ < kCapacity) {
            ++count_;
        }
    }

    void clear() noexcept {
        head_ = 0;
        count_ = 0;
    }

    [[nodiscard]] std::size_t count() const noexcept { return count_; }

    [[nodiscard]] const Entry& at(std::size_t logical_idx) const noexcept {
        static constexpr Entry kEmpty{};
        if (logical_idx >= count_) {
            return kEmpty;
        }
        const std::size_t start = (count_ == kCapacity) ? head_ : 0;
        return entries_[(start + logical_idx) % kCapacity];
    }

#if BIGTRAK_HAS_ARDUINOJSON
    void toJson(JsonDocument& doc) const {
        JsonArray arr = doc["logs"].to<JsonArray>();
        for (std::size_t i = 0; i < count_; ++i) {
            const Entry& e = at(i);
            JsonObject obj = arr.add<JsonObject>();
            obj["ms"]  = e.ms;
            obj["msg"] = e.msg;
        }
    }
#endif

private:
    std::array<Entry, kCapacity> entries_{};
    std::size_t head_{0};
    std::size_t count_{0};
};

} // namespace bigtrak::core
