#include "windows_ssh_pty.hpp"

#include <windows.h>
#include <array>
#include <condition_variable>
#include <cwchar>
#include <mutex>
#include <thread>
#include <vector>

namespace basalt::preview {
namespace {
std::vector<wchar_t> terminal_environment() {
    struct EnvCleanup {
        void operator()(wchar_t *value) const noexcept { FreeEnvironmentStringsW(value); }
    };
    const std::unique_ptr<wchar_t, EnvCleanup> environment(GetEnvironmentStringsW());
    if (!environment) return {};
    std::vector<std::wstring> values;
    for (const wchar_t *item = environment.get(); *item; item += std::wcslen(item) + 1)
        if (_wcsnicmp(item, L"TERM=", 5) != 0) values.emplace_back(item);
    // Advertise the capabilities of the compact renderer to the remote PTY.
    values.emplace_back(L"TERM=xterm");
    std::sort(values.begin(), values.end(), [](const auto &a, const auto &b) {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    });
    std::vector<wchar_t> result;
    for (const auto &value : values) {
        result.insert(result.end(), value.begin(), value.end());
        result.push_back(L'\0');
    }
    result.push_back(L'\0');
    return result;
}

void close_handle(HANDLE &handle) noexcept {
    if (handle) CloseHandle(handle);
    handle = nullptr;
}
}

struct SshPty::Impl {
    HPCON console = nullptr;
    HANDLE parent_in = nullptr, parent_out = nullptr, process = nullptr;
    std::thread reader, writer;
    std::mutex mutex;
    std::condition_variable input_ready;
    RemoteTerminal terminal;
    std::array<char, 128> input{};
    std::size_t count = 0;
    bool stopping = false, dirty = true;

    void read() {
        std::array<char, 512> bytes{};
        DWORD received = 0;
        while (ReadFile(parent_out, bytes.data(), static_cast<DWORD>(bytes.size()), &received, nullptr) && received) {
            {
                std::lock_guard lock(mutex);
                terminal.feed({bytes.data(), received});
                dirty = true;
            }
            SecureZeroMemory(bytes.data(), received);
        }
        SecureZeroMemory(bytes.data(), bytes.size());
    }

    void write() {
        std::array<char, 128> bytes{};
        for (;;) {
            std::size_t amount = 0;
            {
                std::unique_lock lock(mutex);
                input_ready.wait(lock, [&]{ return stopping || count; });
                if (stopping) break;
                amount = count;
                std::copy_n(input.begin(), amount, bytes.begin());
                SecureZeroMemory(input.data(), input.size());
                count = 0;
            }
            for (std::size_t sent = 0; sent < amount;) {
                DWORD written = 0;
                if (!WriteFile(parent_in, bytes.data() + sent, static_cast<DWORD>(amount - sent), &written, nullptr) ||
                    !written) {
                    SecureZeroMemory(bytes.data(), bytes.size());
                    return;
                }
                sent += written;
            }
            SecureZeroMemory(bytes.data(), bytes.size());
        }
    }

    ~Impl() {
        if (process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT) TerminateProcess(process, 1);
        {
            std::lock_guard lock(mutex);
            stopping = true;
            SecureZeroMemory(input.data(), input.size());
        }
        input_ready.notify_all();
        if (console) {
            // With a worker in ReadFile the pseudoconsole can drain during shutdown.
            // If that worker could not start, closing the pipe first breaks the output channel.
            if (!reader.joinable()) close_handle(parent_out);
            ClosePseudoConsole(console);
        }
        if (reader.joinable()) reader.join();
        if (writer.joinable()) writer.join();
        close_handle(parent_in);
        close_handle(parent_out);
        close_handle(process);
    }
};

SshPty::SshPty() = default;
SshPty::~SshPty() = default;

bool SshPty::start(const std::filesystem::path &program, std::wstring command,
                   const std::filesystem::path &directory) {
    if (impl_ || program.empty() || command.empty()) return false;
    auto session = std::make_unique<Impl>();
    HANDLE console_in = nullptr, console_out = nullptr;
    if (!CreatePipe(&console_in, &session->parent_in, nullptr, 4096) ||
        !CreatePipe(&session->parent_out, &console_out, nullptr, 4096)) {
        close_handle(console_in); close_handle(console_out);
        return false;
    }
    const COORD size{RemoteTerminal::width, RemoteTerminal::height};
    const auto hr = CreatePseudoConsole(size, console_in, console_out, 0, &session->console);
    close_handle(console_in); close_handle(console_out);
    if (FAILED(hr)) return false;
    auto *state = session.get();
    session->reader = std::thread([state] { state->read(); });
    session->writer = std::thread([state] { state->write(); });

    auto environment = terminal_environment();
    if (environment.empty()) return false;
    SIZE_T length = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &length);
    if (!length) return false;
    std::vector<std::max_align_t> attrs((length + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
    auto *list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrs.data());
    if (!InitializeProcThreadAttributeList(list, 1, 0, &length)) return false;
    const bool ready = UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                                  session->console, sizeof(HPCON), nullptr, nullptr) != FALSE;
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    // Use the pseudoconsole handles, even if the simulator itself has redirected streams.
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.lpAttributeList = list;
    PROCESS_INFORMATION process{};
    const bool created = ready && CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE,
                            EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT, environment.data(), directory.c_str(),
                            &startup.StartupInfo, &process) != FALSE;
    DeleteProcThreadAttributeList(list);
    if (!created) return false;
    close_handle(process.hThread);
    session->process = process.hProcess;
    impl_ = std::move(session);
    return true;
}

bool SshPty::opened() const noexcept { return !!impl_; }

bool SshPty::send(std::string_view bytes) noexcept {
    if (!impl_ || bytes.empty()) return false;
    std::lock_guard lock(impl_->mutex);
    if (impl_->stopping || bytes.size() > impl_->input.size() - impl_->count) return false;
    bytes.copy(impl_->input.data() + impl_->count, bytes.size());
    impl_->count += bytes.size();
    impl_->terminal.follow();
    impl_->dirty = true;
    impl_->input_ready.notify_one();
    return true;
}

void SshPty::page(bool older) noexcept {
    if (!impl_) return;
    std::lock_guard lock(impl_->mutex);
    impl_->terminal.page(older);
    impl_->dirty = true;
}

bool SshPty::snapshot(RemoteTerminal::Grid &grid, int &x, int &y, bool &visible, bool force) {
    if (!impl_) return false;
    std::lock_guard lock(impl_->mutex);
    if (!force && !impl_->dirty) return false;
    grid = impl_->terminal.snapshot();
    x = impl_->terminal.cursor_x();
    y = impl_->terminal.cursor_y();
    visible = impl_->terminal.cursor_visible();
    impl_->dirty = false;
    return true;
}

bool SshPty::running() const noexcept {
    return impl_ && WaitForSingleObject(impl_->process, 0) == WAIT_TIMEOUT;
}

bool SshPty::success() const noexcept {
    DWORD code = 1;
    return impl_ && GetExitCodeProcess(impl_->process, &code) && code == 0;
}

void SshPty::stop() noexcept { impl_.reset(); }
} // namespace basalt::preview
