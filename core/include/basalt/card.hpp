#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace basalt {

// Entries and their views have static lifetime. nullptr data denotes a directory.
class Card {
  public:
    static constexpr std::size_t path_limit = 48, name_limit = 34, text_limit = 256, editor_limit = 1536;
    struct Entry {
        const char *path;
        const char *data;
        bool directory() const noexcept { return !data; }
        const char *name() const noexcept;
    };
    enum class Error {
        none, missing, absent, not_directory, is_directory, invalid, too_long, too_large, io, binary, exists, read_only, full, write_io, not_empty
    };
    enum class Write : std::uint8_t { mkdir, touch, copy, move, remove, remove_dir };
    enum class CopyKind : std::uint8_t { note, edit, report };
    enum class WriteScope : std::uint8_t { any, mkdir, touch, note, report, edit };
    static constexpr WriteScope copy_scope(CopyKind kind) noexcept {
        return kind==CopyKind::note ? WriteScope::note : kind==CopyKind::edit ? WriteScope::edit :
               kind==CopyKind::report ? WriteScope::report : WriteScope::any;
    }
    using CopyNumber = std::uint16_t;
    static constexpr CopyNumber copy_limit = 64;
    using Path = std::array<char, path_limit + 1>;
    struct Info { bool directory = false; std::uint64_t bytes = 0; };
    struct Space { std::uint64_t total = 0, free = 0; };
    enum class StorageState : std::uint8_t { unsupported, mounted, unavailable, ejected, cleanup_pending };
    using Visit = bool (*)(void *, std::string_view, Info) noexcept;
    // A provider receives normalized absolute paths rooted at /sd. It outlives Card and Shell.
    // Indexing, unrestricted writes and formatting are not part of this interface.
    class Provider {
      public:
        virtual bool mounted() const noexcept = 0;
        virtual Error stat(const char *, Info &) const noexcept = 0;
        virtual Error list(const char *, Visit, void *) const noexcept = 0;
        virtual Error read(const char *, std::uint64_t, char *, std::size_t,
                           std::size_t &) const noexcept = 0;
        virtual Error space(Space &) const noexcept = 0;
        // Optional explicit lifecycle control; absence of a provider never implies safe removal.
        virtual StorageState storage_state() const noexcept { return StorageState::unsupported; }
        virtual Error eject() noexcept { return Error::read_only; }
        virtual Error reconnect() noexcept { return Error::read_only; }
        virtual Error mutate(Write, const char *, const char *) noexcept { return Error::read_only; }
        virtual Error append_note(std::string_view) noexcept { return Error::read_only; }
        // Default deny. Only the in-memory simulator opts in to transactional editor writes.
        // On any error, an opting-in provider must leave the previous text intact.
        virtual bool writable_editor() const noexcept { return false; }
        virtual Error replace_text(const char *, std::string_view) noexcept { return Error::read_only; }
        // Controlled physical writes are an independent opt-in. Authorization is
        // volatile and one-shot; replacement, removal and formatting are not implied.
        virtual bool safe_write_supported() const noexcept { return false; }
        virtual bool safe_write_armed(WriteScope = WriteScope::any) const noexcept { return false; }
        virtual Error arm_safe_write(WriteScope) noexcept { return Error::read_only; }
        virtual void disarm_safe_write() noexcept {}
        virtual Error bind_safe_write(WriteScope, const Path &) noexcept { return Error::read_only; }
        virtual Error save_new_text(CopyKind, std::string_view, CopyNumber &n) noexcept {
            n = 0; return Error::read_only;
        }
      protected:
        ~Provider() = default;
    };

    constexpr explicit Card(Provider &provider) noexcept : provider_(&provider) {}
    Error locate(const Path &cwd, std::string_view path, Path &result, Info &info) const noexcept;
    Error list(const Path &, Visit, void *) const noexcept;
    // A successful read reports at most capacity bytes. Zero can indicate EOF.
    // On failure the count is zero and callers must discard the destination contents.
    Error read_block(const Path &, std::uint64_t, char *, std::size_t, std::size_t &) const noexcept;
    Error space(Space &) const noexcept;
    StorageState storage_state() const noexcept { return provider_ ? provider_->storage_state() : StorageState::unsupported; }
    Error eject() const noexcept { return provider_ ? provider_->eject() : Error::read_only; }
    Error reconnect() const noexcept { return provider_ ? provider_->reconnect() : Error::read_only; }
    Error append_note(std::string_view text, CopyNumber *saved = nullptr) const noexcept;
    bool safe_write_supported() const noexcept { return provider_ && provider_->safe_write_supported(); }
    bool safe_write_armed(WriteScope scope = WriteScope::any) const noexcept { return safe_write_supported() && available() && provider_->safe_write_armed(scope); }
    Error arm_safe_write(WriteScope scope) const noexcept { return safe_write_supported() && available() ? provider_->arm_safe_write(scope) : Error::read_only; }
    void disarm_safe_write() const noexcept { if (safe_write_supported()) provider_->disarm_safe_write(); }
    static Path copy_path(CopyKind, CopyNumber, bool temporary = false) noexcept;
    Error save_new_text(CopyKind, std::string_view, CopyNumber &) const noexcept;
    bool mounted() const noexcept { return available(); }
    bool writable_editor() const noexcept { return provider_ && provider_->writable_editor(); }
    Error replace_text(const Path &, std::string_view) const noexcept;
    Error empty_directory(const Path &cwd, std::string_view input, Path &result) const noexcept;
    Error mutable_file(const Path &cwd, std::string_view input, Path &result) const noexcept;
    Error prepare_new_write(Write, const Path &cwd, std::string_view input, Path &target) const noexcept;
    Error confirm_new_write(Write, const Path &target) const noexcept;
    Error write(Write, const Path &cwd, std::string_view first,
                std::string_view second = {}) const noexcept;

    constexpr Card(bool present = true) noexcept : present_(present) {}
    const Entry &root() const noexcept;
    const Entry *child(const Entry &directory, std::size_t index) const noexcept;
    Error resolve(const Entry &cwd, std::string_view path, const Entry *&result) const noexcept;
    Error read(const Entry &file, std::string_view &text) const noexcept;

  private:
    bool available() const noexcept { return provider_ ? provider_->mounted() : present_; }
    Error stat(const Path &, Info &) const noexcept;
    Error new_target(const Path &, std::string_view, Path &) const noexcept;
    Provider *provider_ = nullptr;
    bool present_ = true;
};

} // namespace basalt
