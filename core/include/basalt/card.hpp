#pragma once

#include <cstddef>
#include <string_view>

namespace basalt {

// Entries and their views have static lifetime. nullptr data denotes a directory.
class Card {
  public:
    static constexpr std::size_t path_limit = 48, name_limit = 34, text_limit = 256;
    struct Entry {
        const char *path;
        const char *data;
        bool directory() const noexcept { return !data; }
        const char *name() const noexcept;
    };
    enum class Error { none, missing, absent, not_directory, is_directory, invalid, too_long, too_large };

    constexpr Card(bool present = true) noexcept : present_(present) {}
    const Entry &root() const noexcept;
    const Entry *child(const Entry &directory, std::size_t index) const noexcept;
    Error resolve(const Entry &cwd, std::string_view path, const Entry *&result) const noexcept;
    Error read(const Entry &file, std::string_view &text) const noexcept;

  private:
    bool present_;
};

} // namespace basalt
