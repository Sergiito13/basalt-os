#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "windows_ssh.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

int wmain(int argc, wchar_t **argv) {
    using namespace basalt;
    using namespace basalt::preview;

    if (argc == 2 && std::wstring_view(argv[1]) == L"--identity") {
        namespace fs = std::filesystem;
        const auto root = fs::temp_directory_path() /
            (L"basalt-ssh-identity-test-" + std::to_wstring(GetCurrentProcessId()));
        if (!fs::create_directory(root)) return 1;
        struct Cleanup {
            fs::path root;
            ~Cleanup() {
                std::error_code ec;
                fs::remove(root / L"active_identity", ec);
                fs::remove(root, ec);
            }
        } cleanup{root};
        const auto program = system_ssh();
        const SshTarget target{{'b','a','s','a','l','t'}, {127,0,0,1}, 22229};
        const auto command = [&] { return ssh_command(program, root, target, true); };
        const auto pointer = root / L"active_identity";
        if (command().find((root / L"id_ed25519").wstring()) == std::wstring::npos) return 1;
        const auto slot = "key-" + std::string(32, '1');
        { std::ofstream out(pointer, std::ios::binary); out << slot << "\r\n"; }
        if (command().find((root / slot / L"id_ed25519").wstring()) == std::wstring::npos) return 1;
        { std::ofstream out(pointer, std::ios::binary); out << "..\\other\n"; }
        if (!command().empty()) return 1;
        { std::ofstream out(pointer, std::ios::binary); out << slot << "\nother\n"; }
        if (!command().empty()) return 1;
        return 0;
    }
    if (argc != 2) return 2;
    const SshTarget target{{'b','a','s','a','l','t'}, {127,0,0,1}, 22229};
    const auto program = system_ssh();
    const auto run = [&](const wchar_t *profile, bool success) -> bool {
        auto command = ssh_command(program, std::filesystem::path(argv[1]) / profile, target, true);
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE child_in = nullptr, input = nullptr, output = nullptr, child_out = nullptr;
        bool ok = CreatePipe(&child_in, &input, &sa, 0) &&
                  CreatePipe(&output, &child_out, &sa, 0) &&
                  SetHandleInformation(input, HANDLE_FLAG_INHERIT, 0) &&
                  SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0);
        PROCESS_INFORMATION pi{};
        if (ok) {
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = child_in;
            si.hStdOutput = si.hStdError = child_out;
            ok = !!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                  nullptr, nullptr, &si, &pi);
        }
        if (child_in) CloseHandle(child_in);
        if (child_out) CloseHandle(child_out);
        if (input) {
            if (ok && success) {
                constexpr char script[] = "printf 'BASALT_SSH_%s\\n' \"$(id -un)\"\nexit\n";
                DWORD written = 0;
                WriteFile(input, script, sizeof(script) - 1, &written, nullptr);
            }
            CloseHandle(input);
        }
        std::string data;
        DWORD status = 999;
        if (ok) {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            char buffer[512];
            while (std::chrono::steady_clock::now() < deadline) {
                DWORD avail = 0, count = 0;
                if (PeekNamedPipe(output, nullptr, 0, nullptr, &avail, nullptr) && avail &&
                    ReadFile(output, buffer, (std::min)(avail, DWORD(sizeof(buffer))), &count, nullptr)) {
                    data.append(buffer, count);
                    if (data.size() > 16 * 1024) break;
                    continue;
                }
                if (WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0) {
                    GetExitCodeProcess(pi.hProcess, &status);
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            if (status == 999) TerminateProcess(pi.hProcess, 1);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        if (output) CloseHandle(output);
        if (success) ok = ok && status == 0 && data.find("BASALT_SSH_basalt") != data.npos;
        else ok = ok && status == 255 && data.find("REMOTE HOST IDENTIFICATION HAS CHANGED") != data.npos;
        if (!ok) std::cerr << "SSH verification failed (" << status << "): " << data << '\n';
        return ok;
    };
    if (!run(L"good profile", true) || !run(L"wrong profile", false)) return 1;
    std::cout << "Key authentication and remote exit passed; changed host key rejected\n";
    return 0;
}
