#pragma once

#include "basalt/boot_diagnostics.hpp"
#include <array>
#include <cstdint>

namespace basalt {

// Runtime evidence only, not a feature flag, entitlement or hardware promise.
enum class HardwareCapability : std::uint8_t { display, keyboard, storage, battery, wifi, bluetooth, audio, count };
enum class CapabilityState : std::uint8_t { unknown, pending, observed, simulated, unavailable, failed, unsupported };

class HardwareCapabilities {
  public:
    static constexpr int count = static_cast<int>(HardwareCapability::count);
    constexpr HardwareCapabilities() noexcept {
        states_[index(HardwareCapability::wifi)] = CapabilityState::unsupported;
        states_[index(HardwareCapability::bluetooth)] = CapabilityState::unsupported;
        states_[index(HardwareCapability::audio)] = CapabilityState::unsupported;
    }

    constexpr CapabilityState state(HardwareCapability capability) const noexcept {
        return index(capability) < states_.size() ? states_[index(capability)] : CapabilityState::unknown;
    }
    constexpr bool set(HardwareCapability capability, CapabilityState state) noexcept {
        if (index(capability) >= states_.size() || states_[index(capability)] == state) return false;
        states_[index(capability)] = state;
        return true;
    }

    constexpr void check(HardwareCapability capability, CheckState observation, bool simulated) noexcept {
        switch (observation) {
        case CheckState::ok: set(capability, available(simulated)); break;
        case CheckState::simulated: set(capability, CapabilityState::simulated); break;
        case CheckState::failed: set(capability, CapabilityState::failed); break;
        case CheckState::warning: case CheckState::deferred: set(capability, CapabilityState::pending); break;
        case CheckState::unknown: break; // absent measurement does not erase stronger evidence
        }
    }

    constexpr void media(MediaDiagnostic observation, bool simulated) noexcept {
        using C = HardwareCapability; using S = CapabilityState;
        switch (observation) {
        case MediaDiagnostic::ready: set(C::storage, available(simulated)); break;
        case MediaDiagnostic::simulated: set(C::storage, S::simulated); break;
        case MediaDiagnostic::metadata_fault: set(C::storage, S::failed); break;
        case MediaDiagnostic::mount_unavailable: case MediaDiagnostic::ejected: set(C::storage,S::unavailable); break;
        case MediaDiagnostic::metadata_pending: set(C::storage,S::pending); break;
        case MediaDiagnostic::deferred: break;
        }
    }

    constexpr void storage_mounted(bool mounted) noexcept {
        if (!mounted) set(HardwareCapability::storage, CapabilityState::unavailable);
        else if (storage_blocked()) set(HardwareCapability::storage, CapabilityState::pending);
    }
    constexpr bool storage_blocked() const noexcept {
        const auto value=state(HardwareCapability::storage);
        return value==CapabilityState::unavailable || value==CapabilityState::failed;
    }
    constexpr void wifi_registered() noexcept {
        set(HardwareCapability::wifi, CapabilityState::pending);
    }
    constexpr void wifi_result(bool failed, bool simulated) noexcept {
        set(HardwareCapability::wifi, failed ? CapabilityState::failed : available(simulated));
    }
    static constexpr CapabilityState available(bool simulated) noexcept {
        return simulated ? CapabilityState::simulated : CapabilityState::observed;
    }
    constexpr bool operator==(const HardwareCapabilities &other) const noexcept {
        for (std::size_t i=0;i<states_.size();++i) if (states_[i]!=other.states_[i]) return false;
        return true;
    }

  private:
    static constexpr std::size_t index(HardwareCapability value) noexcept { return static_cast<std::size_t>(value); }
    std::array<CapabilityState, count> states_{};
};
static_assert(sizeof(HardwareCapabilities)==7);

inline constexpr const char *capability_label(int row) noexcept {
    constexpr const char *labels[]{"Pantalla","Teclado","microSD","Bateria","Wi-Fi","Bluetooth","Audio"};
    return row>=0 && row<HardwareCapabilities::count ? labels[row] : "";
}
inline constexpr const char *capability_text(CapabilityState value) noexcept {
    switch (value) {
    case CapabilityState::unknown: return "Sin medicion";
    case CapabilityState::pending: return "Pendiente";
    case CapabilityState::observed: return "Observado";
    case CapabilityState::simulated: return "Simulado";
    case CapabilityState::unavailable: return "No disponible";
    case CapabilityState::failed: return "Fallo observado";
    case CapabilityState::unsupported: return "Sin controlador";
    }
    return "Sin medicion";
}
} // namespace basalt
