#include "basalt/system_identity.hpp"

namespace basalt {

SystemIdentity system_identity() noexcept { return {"Basalt OS", BASALT_VERSION}; }

} // namespace basalt
