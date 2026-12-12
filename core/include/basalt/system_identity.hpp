#pragma once

#include <string_view>

namespace basalt {

struct SystemIdentity {
    std::string_view name;
    std::string_view version;
};

[[nodiscard]] SystemIdentity system_identity() noexcept;

} // namespace basalt
