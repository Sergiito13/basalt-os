#pragma once

#include <atomic>
#include <string_view>

#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "basalt/network_diagnostics.hpp"

namespace basalt::device {

enum class WifiState { off, connecting, online, disconnected, failed };

// The app task owns start/stop. The ESP event task only publishes link state.
// No radio or persistent Wi-Fi settings are enabled by constructing this object.
class WifiStation final {
  public:
    WifiStation() = default;
    WifiStation(const WifiStation &) = delete;
    WifiStation &operator=(const WifiStation &) = delete;

    esp_err_t start(std::string_view ssid, std::string_view passphrase) noexcept;
    void stop() noexcept;
    WifiState state() const noexcept { return state_.load(); }
    bool ipv4(NetworkInfo &) const noexcept;

  private:
    static void event(void *, esp_event_base_t, std::int32_t, void *) noexcept;
    esp_err_t fail(esp_err_t) noexcept;

    std::atomic<WifiState> state_{WifiState::off};
    esp_netif_t *netif_ = nullptr;
    esp_event_handler_instance_t link_ = nullptr, address_ = nullptr, lost_ = nullptr;
    bool initialized_ = false, started_ = false;
};

} // namespace basalt::device
