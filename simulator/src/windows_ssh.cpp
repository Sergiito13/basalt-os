#include "windows_ssh.hpp"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <system_error>

namespace basalt::preview {
namespace {

void append_arg(std::wstring &command, std::wstring_view arg) {
    if (!command.empty()) command += L' ';
    command += L'"';
    std::size_t slashes = 0;
    for (const wchar_t ch : arg) {
        if (ch == L'\\') { ++slashes; continue; }
        command.append(ch == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        slashes = 0;
        command += ch;
    }
    command.append(2 * slashes, L'\\');
    command += L'"';
}

std::filesystem::path profile_directory() {
    PWSTR raw = nullptr;
    const auto result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw);
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> base(raw, CoTaskMemFree);
    if (FAILED(result) || !base) return {};
    return std::filesystem::path(base.get()) / L"BasaltOS" / L"ssh";
}

bool is_reparse(const std::filesystem::path &path) {
    const auto attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

std::filesystem::path ssh_identity(const std::filesystem::path &directory) {
    if (is_reparse(directory)) return {};
    const auto pointer = directory / L"active_identity";
    if (is_reparse(pointer)) return {};
    if (!std::filesystem::exists(pointer)) {
        const auto legacy = directory / L"id_ed25519";
        return is_reparse(legacy) ? std::filesystem::path{} : legacy;
    }
    if (!std::filesystem::is_regular_file(pointer) ||
        std::filesystem::file_size(pointer) > 40) return {};
    std::ifstream input(pointer, std::ios::binary);
    std::string name;
    if (!std::getline(input, name) || input.peek() != std::char_traits<char>::eof()) return {};
    if (!name.empty() && name.back() == '\r') name.pop_back();
    if (name.size() != 36 || name.compare(0, 4, "key-") != 0 ||
        !std::all_of(name.begin() + 4, name.end(), [](char ch) {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        })) return {};
    const auto slot = directory / name;
    const auto key = slot / L"id_ed25519";
    if (is_reparse(slot) || is_reparse(key)) return {};
    return key;
}

} // namespace

std::filesystem::path system_ssh() {
    wchar_t system[MAX_PATH]{};
    const auto length = GetSystemDirectoryW(system, MAX_PATH);
    if (!length || length >= MAX_PATH) return {};
    return std::filesystem::path(system) / L"OpenSSH" / L"ssh.exe";
}

std::wstring ssh_command(const std::filesystem::path &program, const std::filesystem::path &directory,
                         const SshTarget &target, bool test_pipe) {
    if (program.empty() || !directory.is_absolute() || !target.port) return {};
    const auto base = directory.generic_wstring();
    // Reject characters interpreted by OpenSSH's option-file tokenizer and token expansion.
    if (base.find_first_of(L"%\"'\r\n") != std::wstring::npos) return {};
    std::wstring command;
    const auto arg = [&](std::wstring_view word) { append_arg(command, word); };
    arg(program.wstring());
    arg(L"-F");
    arg(L"none");
    arg(test_pipe ? L"-T" : L"-tt");
    for (const auto option : {
             L"StrictHostKeyChecking=yes", L"GlobalKnownHostsFile=none", L"UpdateHostKeys=no",
             L"IdentitiesOnly=yes", L"IdentityAgent=none", L"PreferredAuthentications=publickey",
             L"PasswordAuthentication=no", L"KbdInteractiveAuthentication=no", L"ForwardAgent=no",
             L"ForwardX11=no", L"ClearAllForwardings=yes", L"PermitLocalCommand=no",
             L"EscapeChar=none", L"ConnectTimeout=5", L"NumberOfPasswordPrompts=1"}) {
        arg(L"-o");
        arg(option);
    }
    if (test_pipe) {
        arg(L"-o");
        arg(L"BatchMode=yes");
    }
    arg(L"-o");
    arg(L"UserKnownHostsFile=\"" + base + L"/known_hosts\"");
    arg(L"-i");
    const auto key = ssh_identity(directory);
    if (key.empty() || key.generic_wstring().find_first_of(L"%\\\"'\r\n") != std::wstring::npos) return {};
    arg(key.wstring());
    arg(L"-p");
    arg(std::to_wstring(target.port));
    arg(L"-l");
    arg(std::wstring(target.user.begin(), std::find(target.user.begin(), target.user.end(), '\0')));
    std::wstring ip;
    for (const auto octet : target.address) {
        if (!ip.empty()) ip += L'.';
        ip += std::to_wstring(octet);
    }
    arg(ip);
    return command;
}

SshStart WindowsSshClient::start(const SshTarget &target) noexcept {
    if (process_) return SshStart::error;
    try {
        const auto dir = profile_directory();
        const auto program = system_ssh();
        if (dir.empty() || program.empty()) return SshStart::error;
        std::error_code ec;
        const auto key = ssh_identity(dir);
        if (key.empty() || !std::filesystem::is_regular_file(key, ec)) return SshStart::missing_key;
        if (!std::filesystem::is_regular_file(dir / L"known_hosts", ec)) return SshStart::missing_hosts;
        auto command = ssh_command(program, dir, target);
        if (command.empty()) return SshStart::error;
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        wchar_t title[] = L"Basalt Shell - SSH remoto";
        startup.lpTitle = title;
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE,
                            nullptr, dir.c_str(), &startup, &child)) return SshStart::error;
        CloseHandle(child.hThread);
        process_ = child.hProcess;
        return SshStart::started;
    } catch (...) {
        return SshStart::error;
    }
}

SshState WindowsSshClient::poll() noexcept {
    if (!process_) return SshState::error;
    if (WaitForSingleObject(process_, 0) == WAIT_TIMEOUT) return SshState::running;
    DWORD status = 1;
    const bool exited = GetExitCodeProcess(process_, &status) != FALSE;
    CloseHandle(process_);
    process_ = nullptr;
    return exited && status == 0 ? SshState::closed : SshState::error;
}

void WindowsSshClient::cancel() noexcept {
    if (!process_) return;
    if (WaitForSingleObject(process_, 0) == WAIT_TIMEOUT) TerminateProcess(process_, 1);
    CloseHandle(process_);
    process_ = nullptr;
}

} // namespace basalt::preview
