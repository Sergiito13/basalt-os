#pragma once

#include "basalt/ssh_client.hpp"
#include "windows_ssh_pty.hpp"

#include <filesystem>
#include <string>

namespace basalt::preview {

std::filesystem::path system_ssh();
std::wstring ssh_command(const std::filesystem::path &program, const std::filesystem::path &directory,
                         const SshTarget &target, bool test_pipe = false);

class WindowsSshClient final : public SshClient {
  public:
    WindowsSshClient() = default;
    ~WindowsSshClient() override { cancel(); }
    WindowsSshClient(const WindowsSshClient &) = delete;
    WindowsSshClient &operator=(const WindowsSshClient &) = delete;
    SshStart start(const SshTarget &) noexcept override;
    SshState poll() noexcept override;
    void cancel() noexcept override;
    SshPty &terminal() noexcept { return terminal_; }
    const char *caption() const noexcept { return caption_.data(); }

  private:
    SshPty terminal_;
    std::array<char, 40> caption_{};
};

} // namespace basalt::preview
