#pragma once
#include "basalt/network_diagnostics.hpp"

namespace basalt::device {
class MockNetwork final : public NetworkDiagnostics {
    static constexpr NetworkInfo example{{192, 0, 2, 1}, {255, 255, 255, 0}};
  public:
    const char *label() const noexcept override { return "SIMULACION - sin radio"; }
    bool ipv4(NetworkInfo &info) noexcept override {
        info = example;
        return true;
    }
    bool interfaces(Visit visit, void *context) noexcept override {
        if (!visit) return false;
        visit(context, {1, true, true, example});
        return true;
    }
    PingStart start_ping(IPv4, std::uint16_t) noexcept override { return PingStart::error; }
    PingReply poll_ping() noexcept override { return {PingStatus::error}; }
};
} // namespace basalt::device
