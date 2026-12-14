#pragma once
#include "basalt/remote_terminal.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace basalt::preview {
class SshPty {
  public:
    SshPty();
    ~SshPty();
    SshPty(const SshPty &) = delete;
    SshPty &operator=(const SshPty &) = delete;

    bool start(const std::filesystem::path &program, std::wstring command,
               const std::filesystem::path &directory);
    bool send(std::string_view bytes) noexcept;
    void page(bool older) noexcept;
    bool snapshot(RemoteTerminal::Grid &, int &x, int &y, bool &visible, bool force = false);
    bool running() const noexcept;
    bool success() const noexcept;
    bool opened() const noexcept;
    void stop() noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace basalt::preview
