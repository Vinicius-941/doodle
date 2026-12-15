#pragma once

#include "../engine/platform_services.h"

namespace doodle::platform {

// Synchronous HTTP(S) GET adapter. Calls should run off the frame thread.
class CurlNetwork final : public Network {
public:
    bool get(const std::string& url, Bytes& body, std::string& error) override;
};

}  // namespace doodle::platform
