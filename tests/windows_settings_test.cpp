#include "windows_settings.hpp"
#include "basalt/lock_flow.hpp"

#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace basalt;
using namespace basalt::preview;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main() {
    namespace fs = std::filesystem;
    const auto folder = fs::temp_directory_path() / (L"BasaltOS-settings-test-" +
        std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    CHECK(fs::create_directory(folder));
    const auto file = folder / L"preview-settings.bin";
    const auto stage = folder / L"preview-settings.bin.tmp-synthetic";
    const auto backup = folder / L"preview-settings-last-good.bin";
    const auto history = folder / L"preview-history.bin";
    const auto owner = folder / L"preview-credential-sentinel.bin";
    struct Cleanup {
        fs::path folder;
        ~Cleanup() { std::error_code e; fs::remove_all(folder, e); }
    } cleanup{folder};
    {
        std::ofstream a(history, std::ios::binary);
        std::ofstream b(owner, std::ios::binary);
        a << "synthetic history";
        b << "synthetic owner";
        CHECK(a.good() && b.good());
    }
    const auto unchanged = [&] {
        std::ifstream a(history, std::ios::binary);
        std::ifstream b(owner, std::ios::binary);
        std::string first, second;
        return std::getline(a, first) && std::getline(b, second) &&
               first == "synthetic history" && second == "synthetic owner";
    };
    WindowsSettingsStore store(folder);
    SettingsStore::Record raw{};
    CHECK(store.read(raw) == SettingsStore::Read::missing);
    SettingsValues old{};
    old.brightness = 60;
    const auto previous = SettingsStore::encode(old);
    CHECK(store.write(previous) && store.read(raw) == SettingsStore::Read::ready && raw == previous);
    // Model an interrupted staging write: the incomplete file is never loaded.
    {
        std::ofstream pending(stage, std::ios::binary);
        pending.write("BSET", 4);
        CHECK(pending.good());
    }
    CHECK(store.read(raw) == SettingsStore::Read::ready && raw == previous);
    SettingsValues next = old;
    next.brightness = 70;
    const auto updated = SettingsStore::encode(next);
    {
        // Deny replacement, while allowing normal reading; do not touch any real user files.
        struct Guard {
            HANDLE handle;
            ~Guard() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
        } gate{CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
        CHECK(gate.handle != INVALID_HANDLE_VALUE && !store.write(updated));
        CHECK(store.read(raw) == SettingsStore::Read::ready && raw == previous && unchanged());
    }
    unsigned count = 0;
    for (const auto &entry : fs::directory_iterator(folder)) {
        const auto path = entry.path();
        CHECK(path == file || path == stage || path == history || path == owner || path == backup);
        ++count;
    }
    CHECK(count == 5); // no extra temporary files after a controlled failure
    CHECK(store.write(updated) && store.read(raw) == SettingsStore::Read::ready && raw == updated);
    {
        std::fstream corrupt(file, std::ios::binary | std::ios::in | std::ios::out);
        corrupt.seekp(5);
        corrupt.put(static_cast<char>(71)); // legal range, wrong integrity checksum
        CHECK(corrupt.good());
    }
    SettingsValues loaded{};
    CHECK(store.read(raw) == SettingsStore::Read::recovered_invalid && raw == previous &&
          SettingsStore::decode(raw, loaded) && loaded == old);
    {
        std::ofstream truncated(file, std::ios::binary | std::ios::trunc);
        truncated.write("BSET", 4);
        CHECK(truncated.good());
    }
    CHECK(store.read(raw) == SettingsStore::Read::recovered_invalid && raw == previous);
    LockFlow preview([](const void *, std::u16string_view pin) noexcept { return pin == u"ok"; }, nullptr);
    preview.load_settings(store);
    CHECK(preview.settings_integrity() == ConfigurationIntegrity::recovered && preview.brightness() == 60 &&
          fs::file_size(file) == 4);
    CHECK(preview.type(u'x') && preview.press(LockKey::enter) && preview.screen() == LockScreen::lock);
    CHECK(preview.type(u'o') && preview.type(u'k') && preview.press(LockKey::enter) &&
          preview.screen() == LockScreen::recovery && preview.recovery_fault() == RecoveryFault::settings_recovered);
    CHECK(preview.press(LockKey::commands) && preview.press(LockKey::escape) && fs::file_size(file) == 4);
    CHECK(preview.press(LockKey::commands) && preview.press(LockKey::enter) &&
          preview.reset_settings_notice() == ResetSettingsNotice::restored);
    CHECK(store.read(raw) == SettingsStore::Read::ready && raw == previous &&
          SettingsStore::decode(raw, loaded) && loaded == old && unchanged() && fs::file_size(stage) == 4);
    return 0;
}
