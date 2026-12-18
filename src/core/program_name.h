#pragma once

#include <cctype>
#include <cstddef>
#include <string>

namespace bigtrak::core {

constexpr std::size_t kMaxProgramNameLen = 24;

inline std::string sanitizeProgramName(const char* raw) {
    if (!raw) {
        return {};
    }
    std::string out;
    out.reserve(kMaxProgramNameLen);
    for (const char* p = raw; *p != '\0' && out.size() < kMaxProgramNameLen; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (std::isalnum(c) || c == '_' || c == '-') {
            out.push_back(static_cast<char>(std::tolower(c)));
        }
    }
    return out;
}

} // namespace bigtrak::core
