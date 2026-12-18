#pragma once

#include "basalt/network_diagnostics.hpp"

#include <future>

namespace basalt::preview {

class WindowsNetwork final : public NetworkDiagnostics {
  public:
    const char *label() const noexcept override { return "Red: Windows (PC)"; }
    NetSnapshot snapshot() noexcept override;
    bool ipv4(NetworkInfo &) noexcept override;
    bool interfaces(Visit, void *) noexcept override;
    PingStart start_ping(IPv4, std::uint16_t timeout_ms = 750) noexcept override;
    PingReply poll_ping() noexcept override;

  private:
    std::future<PingReply> probe_;
};

} // namespace basalt::preview
