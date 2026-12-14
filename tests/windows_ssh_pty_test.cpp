#include "windows_ssh.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

using namespace basalt;
using namespace basalt::preview;

static bool contains(SshPty &pty, std::string_view expected) {
    RemoteTerminal::Grid grid{};
    int x = 0, y = 0;
    bool cursor = false;
    const auto expires = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    while (std::chrono::steady_clock::now() < expires) {
        pty.snapshot(grid, x, y, cursor, true);
        for (const auto &row : grid) {
            std::string text;
            for (const auto &cell : row) text += cell.glyph;
            if (text.find(expected) != text.npos) return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    return false;
}

int wmain(int argc, wchar_t **argv) {
    if (argc == 2 && std::wstring_view(argv[1]) == L"--fixture") {
        const auto output = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr,
                                        OPEN_EXISTING, 0, nullptr);
        const auto input = CreateFileW(L"CONIN$", GENERIC_READ, FILE_SHARE_READ, nullptr,
                                       OPEN_EXISTING, 0, nullptr);
        if (output == INVALID_HANDLE_VALUE || input == INVALID_HANDLE_VALUE) return 2;
        DWORD size = 0;
        constexpr wchar_t ready[] = L"BASALT_PTY_READY\r\n";
        if (!WriteConsoleW(output, ready, 18, &size, nullptr)) return 3;
        wchar_t line[40]{};
        if (!ReadConsoleW(input, line, 39, &size, nullptr) ||
            std::wstring_view(line, size).substr(0, 5) != L"hello") return 4;
        constexpr wchar_t echo[] = L"BASALT_PTY_ECHO\r\n";
        const bool ok = !!WriteConsoleW(output, echo, 17, &size, nullptr);
        CloseHandle(input);
        CloseHandle(output);
        return ok ? 0 : 5;
    }

    if ((argc == 3 || argc == 4) && std::wstring_view(argv[1]) == L"--ssh-lab") {
        const auto dir = std::filesystem::path(argv[2]);
        const auto program = system_ssh();
        const SshTarget target{{'b','a','s','a','l','t'}, {127,0,0,1}, 22229};
        SshPty remote;
        const auto check = [&](bool ok, const char *what) {
            if (!ok) {
                std::cerr << "SSH ConPTY failed: " << what << '\n';
                RemoteTerminal::Grid grid{}; int x = 0, y = 0; bool cursor = false;
                remote.snapshot(grid, x, y, cursor, true);
                for (const auto &row : grid) {
                    for (const auto &cell : row) std::cerr << cell.glyph;
                    std::cerr << '\n';
                }
            }
            return ok;
        };
        if (!check(remote.start(program, ssh_command(program, dir, target), dir), "start")) return 1;
        if (argc == 4) {
            if (!check(contains(remote, "Enter passphrase"), "local OpenSSH passphrase prompt")) return 1;
            const std::wstring_view fixture(argv[3]);
            std::string response(fixture.begin(), fixture.end());
            response += '\r';
            const bool sent = remote.send(response);
            SecureZeroMemory(response.data(), response.size());
            if (!check(sent, "submit disposable passphrase")) return 1;
        }
        if (!check(contains(remote, "$ "), "login prompt")) return 1;
        if (!check(remote.send("printf 'USER_%s\\n' \"$(id -un)\"\r"), "send command") ||
            !check(contains(remote, "USER_basalt"), "command result")) return 1;
        if (!check(remote.send("sleep 30\r"), "send sleep")) return 1;
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        if (!check(remote.send("\x03"), "Ctrl+C") ||
            !check(remote.send("printf 'CTRL_%s\\n' OK\r"), "send after interrupt") ||
            !check(contains(remote, "CTRL_OK"), "continue after Ctrl+C")) return 1;
        if (!check(remote.send("printf '%s:' $TERM; stty size\r"), "read TERM and geometry") ||
            !check(contains(remote, "xterm:12 38"), "remote geometry")) return 1;
        if (!check(remote.send("top -d 1\r"), "send top") ||
            !check(contains(remote, "Tasks:"), "render top")) return 1;
        if (!check(remote.send("q"), "quit top")) return 1;
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        if (!check(remote.send("nano -I /tmp/basalt-test.txt\r"), "send nano") ||
            !check(contains(remote, "basalt-test.txt") && contains(remote, "^X Exit"), "render nano")) return 1;
        if (!check(remote.send("\x18"), "quit nano")) return 1;
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        if (!check(remote.send("exit\r"), "exit SSH")) return 1;
        for (unsigned i = 0; i < 300 && remote.running(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (!check(!remote.running() && remote.success(), "exit status")) return 1;
        std::cout << "ConPTY SSH: key login, remote command, Ctrl+C, top, nano and exit passed\n";
        return 0;
    }

    const auto program = std::filesystem::absolute(argv[0]);
    const auto launch = [&]{ return L"\"" + program.wstring() + L"\" --fixture"; };
    SshPty pty;
    if (!pty.start(program, launch(), program.parent_path()) || !contains(pty, "BASALT_PTY_READY")) {
        std::cerr << "ConPTY initial output failed\n";
        return 1;
    }
    if (!pty.send("hello\r") || !contains(pty, "BASALT_PTY_ECHO")) {
        std::cerr << "ConPTY input/output failed\n";
        return 1;
    }
    for (unsigned i = 0; i < 150 && pty.running(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (pty.running() || !pty.success()) return 1;
    pty.stop();
    if (pty.opened() || !pty.start(program, launch(), program.parent_path()) || !contains(pty, "BASALT_PTY_READY"))
        return 1;
    pty.stop(); // Cancelling a process waiting for keyboard input must not deadlock.
    return pty.opened() ? 1 : 0;
}
