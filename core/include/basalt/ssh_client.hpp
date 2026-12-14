#pragma once

#include "basalt/network_diagnostics.hpp"

namespace basalt {

struct SshTarget {
    static constexpr std::size_t user_limit = 24;
    std::array<char, user_limit + 1> user{};
    IPv4 address{};
    std::uint16_t port = 22;
};

enum class SshStart { started, missing_key, missing_hosts, error };
enum class SshState { running, closed, error };

class SshClient {
  public:
    virtual ~SshClient() = default;
    virtual SshStart start(const SshTarget &) noexcept = 0;
    virtual SshState poll() noexcept = 0;
    virtual void cancel() noexcept = 0;
};

} // namespace basalt
