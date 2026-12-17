#include "basalt/system_identity.hpp"

#ifndef BASALT_VERSION
#define BASALT_VERSION "no disponible"
#endif

namespace basalt {

SystemIdentity system_identity() noexcept { return {"Basalt OS", BASALT_VERSION}; }

} // namespace basalt
