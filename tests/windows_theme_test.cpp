#include "windows_theme.hpp"

#include <windows.h>
#include <cstdio>
#include <fstream>
#include <string>

using namespace basalt;
using namespace basalt::preview;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

int main() {
    namespace fs = std::filesystem;
    const auto folder = fs::temp_directory_path() / (L"BasaltOS-theme-test-" +
        std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    CHECK(fs::create_directory(folder));
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code e; fs::remove_all(path, e); }
    } cleanup{folder};
    const auto history_path = folder / L"preview-history.bin";
    const auto secret_path = folder / L"preview-credential-sentinel.bin";
    const auto appearance_path = folder / L"preview-appearance.bin";
    {
        std::ofstream a(history_path, std::ios::binary);
        std::ofstream b(secret_path, std::ios::binary);
        a << "synthetic history";
        b << "synthetic credential";
        CHECK(a.good() && b.good());
    }
    const auto original_files = [&] {
        std::ifstream a(history_path, std::ios::binary);
        std::ifstream b(secret_path, std::ios::binary);
        std::string first, second;
        return std::getline(a, first) && std::getline(b, second) &&
               first == "synthetic history" && second == "synthetic credential";
    };
    WindowsThemeStore store(folder);
    ThemeStore::Record raw{};
    CHECK(store.read(raw) == ThemeStore::Read::missing && !fs::exists(appearance_path));
    Appearance a{Theme::laurisilva, WelcomeChoice::peren};
    a.roles[0]=static_cast<std::uint8_t>(Theme::aliseo);
    CHECK(store.write(ThemeStore::encode(a)) && fs::file_size(appearance_path)==ThemeStore::bytes);
    Appearance loaded{};
    CHECK(store.read(raw)==ThemeStore::Read::ready && ThemeStore::decode(raw, loaded) &&
          loaded.theme==a.theme && loaded.welcome==a.welcome && loaded.roles==a.roles);
    CHECK(original_files());
    {
        std::ofstream malformed(appearance_path, std::ios::binary | std::ios::app);
        malformed << 'x';
        CHECK(malformed.good());
    }
    CHECK(store.read(raw)==ThemeStore::Read::invalid);
    CHECK(store.erase() && !fs::exists(appearance_path) && original_files());
    CHECK(store.erase() && original_files());
}
