#include "windows_history.hpp"

#include "basalt/shell.hpp"

#include <windows.h>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <string>
#include <string_view>

using namespace basalt;

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #condition); return 1; } } while (false)

int main() {
    namespace fs = std::filesystem;
    const auto folder = fs::temp_directory_path() / (L"BasaltOS-history-test-" +
        std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    CHECK(fs::create_directory(folder));
    const auto file = folder / L"preview-history.bin";
    struct Cleanup {
        fs::path file, folder;
        ~Cleanup() { std::error_code e; fs::remove(file, e); fs::remove(folder, e); }
    } cleanup{file, folder};

    preview::WindowsHistoryStore storage(file);
    Shell shell{{}, nullptr, nullptr, nullptr, &storage};
    const auto run = [](Shell &s, std::u16string_view command) {
        for (const auto ch : command) if (!s.type(ch)) return false;
        return s.submit() == Shell::Result::redraw;
    };
    CHECK(run(shell, u"pwd") && !fs::exists(file) && !shell.history_persistent());
    CHECK(run(shell, u"history save") && !fs::exists(file) && shell.history_persistent());
    CHECK(run(shell, u"pwd") && fs::file_size(file) == HistoryStore::bytes);
    CHECK(run(shell, u"estado") && fs::file_size(file) == HistoryStore::bytes);
    HistoryStore::Record data{};
    CHECK(storage.read(data) == HistoryStore::Read::ready && data[4] == 2);
    Shell next{{}, nullptr, nullptr, nullptr, &storage};
    CHECK(run(next, u"history save") && next.recall(true) && std::string_view(next.input()) == "estado");
    {
        std::ofstream extra(file, std::ios::binary | std::ios::app);
        CHECK(extra.put('!'));
    }
    Shell corrupt{{}, nullptr, nullptr, nullptr, &storage};
    CHECK(run(corrupt, u"history save") && !corrupt.history_persistent());
    CHECK(std::string_view(corrupt.lines()[0].value.data()) == "Historial guardado no valido");
    CHECK(run(corrupt, u"history clear-saved") && !fs::exists(file));
    CHECK(storage.erase() && storage.read(data) == HistoryStore::Read::missing);
}
