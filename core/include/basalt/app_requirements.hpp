#pragma once

#include "basalt/degraded_mode.hpp"
#include "basalt/app_memory_budget.hpp"
#include "basalt/hardware_capabilities.hpp"

#include <cstdint>

namespace basalt {

// A launch prerequisite is not a permission or a new hardware probe.
// Wi-Fi diagnostics are advisory: Red is useful even without a Wi-Fi provider.
enum class AppRequirement : std::uint8_t { none, clock, documents, optional_wifi };
enum class RequirementResource : std::uint8_t { none, clock, memory, storage, wifi };

struct RequirementCheck {
    RequirementResource resource = RequirementResource::none;
    CapabilityState state = CapabilityState::unknown;
    bool allowed = true;
};

inline RequirementCheck check_app_requirement(AppRequirement required, const DegradedMode &degraded,
                                              const HardwareCapabilities &hardware,
                                              bool clock_available) noexcept {
    using R = RequirementResource;
    using S = CapabilityState;
    switch (required) {
    case AppRequirement::none:
        return {};
    case AppRequirement::clock:
        return clock_available ? RequirementCheck{} : RequirementCheck{R::clock, S::unavailable, false};
    case AppRequirement::documents:
        if (degraded.has(DegradedCause::ram)) return {R::memory, S::failed, false};
        return {R::storage, hardware.state(HardwareCapability::storage),
                degraded.documents_allowed() && !hardware.storage_blocked()};
    case AppRequirement::optional_wifi:
        return {R::wifi, hardware.state(HardwareCapability::wifi), true};
    }
    return {};
}

// Short labels fit the 240px launcher. Unknown/pending evidence is not a failure.
inline const char *requirement_note(RequirementCheck check) noexcept {
    using R = RequirementResource;
    using S = CapabilityState;
    switch (check.resource) {
    case R::none: return nullptr;
    case R::clock: return "Reloj no disponible";
    case R::memory: return check.state == S::failed ? "RAM critica" : "RAM: margen bajo";
    case R::storage:
        switch (check.state) {
        case S::unknown: return check.allowed ? "microSD sin medir" : "microSD limitada";
        case S::pending: return "microSD pendiente";
        case S::observed: return check.allowed ? nullptr : "microSD limitada";
        case S::simulated: return check.allowed ? "microSD simulada" : "microSD limitada";
        case S::unavailable: return "microSD no disponible";
        case S::failed: return "microSD: fallo";
        case S::unsupported: return "microSD sin controlador";
        }
        break;
    case R::wifi:
        switch (check.state) {
        case S::unknown: return "Wi-Fi sin medir (opcional)";
        case S::pending: return "Wi-Fi pendiente (opcional)";
        case S::observed: return "Wi-Fi observado (opcional)";
        case S::simulated: return "Wi-Fi simulado (opcional)";
        case S::unavailable: return "Wi-Fi no disponible (opcional)";
        case S::failed: return "Wi-Fi fallo (opcional)";
        case S::unsupported: return "Sin controlador Wi-Fi";
        }
        break;
    }
    return nullptr;
}

} // namespace basalt
