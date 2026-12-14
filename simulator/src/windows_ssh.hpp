#pragma once

#include "basalt/ssh_client.hpp"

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

  private:
    void *process_ = nullptr;
};

} // namespace basalt::preview
