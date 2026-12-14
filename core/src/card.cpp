#include "basalt/card.hpp"

#include <array>
#include <cstring>

namespace basalt {
namespace {
constexpr auto oversized = [] {
    std::array<char, Card::text_limit + 2> data{};
    for (std::size_t i = 0; i <= Card::text_limit; ++i) data[i] = 'x';
    return data;
}();
constexpr Card::Entry entries[] = {
    {"/", nullptr},
    {"/sd", nullptr},
    {"/sd/docs", nullptr},
    {"/sd/readme.txt", "Basalt OS\nTarjeta SD simulada.\nPrueba: cat docs/nota.txt"},
    {"/sd/largo.txt", "Uno\nDos\nTres\nCuatro\nCinco\nSeis\nSiete"},
    {"/sd/grande.txt", oversized.data()},
    {"/sd/docs/nota.txt", "Hola desde Basalt."},
    {"/sd/docs/vacio", nullptr},
    {"/sd/docs/Mis notas.txt", "Notas de prueba."},
};

static_assert([] {
    for (const auto &entry : entries) {
        const std::string_view path(entry.path);
        if (path.size() > Card::path_limit ||
            path.substr(path.rfind('/') + 1).size() > Card::name_limit) return false;
    }
    return true;
}(), "Fixture exceeds card path or name limit");
std::string_view parent(const Card::Entry &entry) noexcept {
    const std::string_view path(entry.path);
    const auto slash = path.rfind('/');
    return path.substr(0, slash ? slash : 1);
}
} // namespace

const char *Card::Entry::name() const noexcept {
    return std::strrchr(path, '/') + 1;
}

const Card::Entry &Card::root() const noexcept { return entries[0]; }

const Card::Entry *Card::child(const Entry &directory, std::size_t index) const noexcept {
    if (!present_ || !directory.directory()) return nullptr;
    for (const auto &entry : entries) {
        if (&entry != &root() && parent(entry) == directory.path && index-- == 0) return &entry;
    }
    return nullptr;
}

Card::Error Card::resolve(const Entry &cwd, std::string_view path, const Entry *&result) const noexcept {
    result = nullptr;
    if (path.empty()) return Error::invalid;
    if (path.size() > path_limit) return Error::too_long;
    for (char c : path) {
        if (c < 32 || c > 126 || c == ':' || c == '\\') return Error::invalid;
    }
    // Walk only known nodes, including parent traversal. Never construct a host path.
    auto current = path.front() == '/' ? &root() : &cwd;
    while (!path.empty()) {
        if (!current->directory()) return Error::not_directory;
        const auto slash = path.find('/');
        const auto part = path.substr(0, slash);
        path.remove_prefix(slash == path.npos ? path.size() : slash + 1);
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            const auto up = parent(*current);
            for (const auto &entry : entries) {
                if (entry.path == up) current = &entry;
            }
            continue;
        }
        if (!present_ && part == "sd") return Error::missing;
        const auto prefix = current == &root() ? 1 : std::strlen(current->path) + 1;
        if (prefix + part.size() > path_limit) return Error::too_long;
        std::size_t i = 0;
        const Entry *next;
        while ((next = child(*current, i++)) && next->name() != part) {}
        if (!next) return Error::absent;
        if (slash != path.npos && !next->directory()) return Error::not_directory;
        current = next;
    }
    result = current;
    return Error::none;
}

Card::Error Card::read(const Entry &file, std::string_view &text) const noexcept {
    text = {};
    if (file.directory()) return Error::is_directory;
    if (!present_) return Error::missing;
    if (std::strlen(file.data) > text_limit) return Error::too_large;
    text = file.data;
    return Error::none;
}
} // namespace basalt
