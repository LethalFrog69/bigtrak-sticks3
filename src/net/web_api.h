#pragma once

#include <WebServer.h>

#include "app_state.h"

namespace bigtrak::net {

class WebApi {
public:
    explicit WebApi(uint16_t port = 80) : server_(port) {}

    void begin(AppContext& ctx);
    void handleClient();

private:
    WebServer server_;
};

} // namespace bigtrak::net
