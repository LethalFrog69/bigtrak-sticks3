#pragma once

#include <cstddef>

#include "app_state.h"

namespace bigtrak::diag {

class SerialRepl {
public:
    void poll(AppContext& ctx);

private:
    static constexpr std::size_t kMaxLineLen = 80;
    char line_buf_[kMaxLineLen]{};
    std::size_t line_len_{0};

    void handleLine(AppContext& ctx, char* line);
};

} // namespace bigtrak::diag
