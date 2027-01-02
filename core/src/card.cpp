#include "basalt/card.hpp"
#include "basalt/utf8.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <cstdio>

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
Card::Error Card::stat(const Path &path, Info &info) const noexcept {
    const std::string_view value(path.data());
    if (value == "/") { info = {true, 0}; return Error::none; }
    if (value != "/sd" && value.substr(0, 4) != "/sd/") return Error::absent;
    if (!available()) return Error::missing;
    if (value == "/sd") { info = {true, 0}; return Error::none; }
    if (provider_) return provider_->stat(path.data(), info);
    for (const auto &entry : entries) {
        if (value == entry.path) {
            info = {entry.directory(), entry.directory() ? 0u : std::strlen(entry.data)};
            return Error::none;
        }
    }
    return Error::absent;
}

Card::Error Card::locate(const Path &cwd, std::string_view path, Path &result, Info &info) const noexcept {
    if (path.empty()) return Error::invalid;
    if (path.size() > path_limit) return Error::too_long;
    for (char c : path)
        if (c < 32 || c > 126 || c == ':' || c == '\\' || c == '"') return Error::invalid;
    result = path.front() == '/' ? Path{'/'} : cwd;
    // Check components in order, even before "..": a file cannot be traversed.
    // Allow "cd .." to leave a volume that was removed while it was selected.
    while (!path.empty()) {
        const auto slash = path.find('/');
        const auto part = path.substr(0, slash);
        path.remove_prefix(slash == path.npos ? path.size() : slash + 1);
        auto length = std::strlen(result.data());
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            if (length > 1) {
                const auto back = std::string_view(result.data(), length).rfind('/');
                result[std::max(back, std::size_t{1})] = 0;
            }
            continue;
        }
        if (length > 1) {
            if (length == path_limit) return Error::too_long;
            result[length++] = '/';
        }
        // FAT can alias components ending in dots/spaces. Reject the ambiguity.
        if (part.back() == '.' || part.back() == ' ') return Error::invalid;
        if (part.size() > path_limit - length) return Error::too_long;
        part.copy(result.data() + length, part.size());
        result[length + part.size()] = 0;
        const auto error = stat(result, info);
        if (error != Error::none) return error;
        if (slash != path.npos && !info.directory) return Error::not_directory;
    }
    return stat(result, info);
}

Card::Error Card::list(const Path &path, Visit visit, void *ctx) const noexcept {
    Info info;
    const auto error = stat(path, info);
    if (error != Error::none) return error;
    if (!info.directory) return Error::not_directory;
    const std::string_view value(path.data());
    if (value == "/") {
        if (!available()) return Error::missing;
        visit(ctx, "sd", {true, 0});
        return Error::none;
    }
    if (provider_) return provider_->list(path.data(), visit, ctx);
    for (const auto &entry : entries) {
        if (&entry == &root() || parent(entry) != value) continue;
        if (!visit(ctx, entry.name(), {entry.directory(), entry.directory() ? 0u : std::strlen(entry.data)}))
            break;
    }
    return Error::none;
}

Card::Error Card::read_block(const Path &path, std::uint64_t offset, char *out, std::size_t capacity,
                             std::size_t &size) const noexcept {
    size = 0;
    Info info;
    const auto error = stat(path, info);
    if (error != Error::none) return error;
    if (info.directory) return Error::is_directory;
    if (offset >= info.bytes) return Error::none;
    if (provider_) {
        const auto status = provider_->read(path.data(), offset, out, capacity, size);
        if (status == Error::none && size <= capacity) return Error::none;
        size = 0;
        return status == Error::none ? Error::io : status;
    }
    for (const auto &entry : entries) {
        if (std::string_view(path.data()) != entry.path) continue;
        size = static_cast<std::size_t>(std::min<std::uint64_t>(capacity, info.bytes - offset));
        std::memcpy(out, entry.data + static_cast<std::size_t>(offset), size);
        return Error::none;
    }
    return Error::absent;
}

Card::Error Card::space(Space &out) const noexcept {
    if (!available()) return Error::missing;
    if (provider_) return provider_->space(out);
    out = {16 * 1024 * 1024, 12 * 1024 * 1024};
    return Error::none;
}
namespace {
bool inside_sd(const Card::Path &path) noexcept {
    return std::string_view(path.data()).substr(0, 4) == "/sd/";
}
} // namespace

Card::Error Card::mutable_file(const Path &cwd, std::string_view input, Path &result) const noexcept {
    Info info;
    const auto error = locate(cwd, input, result, info);
    if (error != Error::none) return error;
    if (!inside_sd(result)) return Error::read_only;
    return info.directory ? Error::is_directory : Error::none;
}

Card::Error Card::empty_directory(const Path &cwd, std::string_view input, Path &result) const noexcept {
    Info info;
    const auto error = locate(cwd, input, result, info);
    if (error != Error::none) return error;
    if (!inside_sd(result)) return Error::read_only;
    if (!info.directory) return Error::not_directory;
    bool nonempty = false;
    const auto status = list(result, [](void *ctx, std::string_view, Info) noexcept {
        *static_cast<bool *>(ctx) = true;
        return false;
    }, &nonempty);
    if (status != Error::none) return status;
    return nonempty ? Error::not_empty : Error::none;
}

// The editor may replace one existing file only, and the provider must opt in.
Card::Error Card::replace_text(const Path &target, std::string_view text) const noexcept {
    if (!writable_editor()) return Error::read_only;
    if (text.size() > editor_limit) return Error::too_large;
    if (!utf8::text(text, true)) return Error::binary;
    Path file;
    const auto error = mutable_file(Path{'/'}, target.data(), file);
    if (error != Error::none) return error;
    return provider_->replace_text(file.data(), text);
}

Card::Error Card::new_target(const Path &cwd, std::string_view path, Path &target) const noexcept {
    if (path.empty()) return Error::invalid;
    if (path.size() > path_limit) return Error::too_long;
    const auto slash = path.rfind('/');
    const auto name = path.substr(slash == path.npos ? 0 : slash + 1);
    if (name.empty() || name == "." || name == ".." ||
        name.back() == ' ' || name.back() == '.') return Error::invalid;
    if (name.size() > name_limit) return Error::too_long;
    for (char c : name) {
        if (c < 32 || c > 126 || c == ':' || c == '\\' || c == '"' ||
            c == '*' || c == '?' || c == '<' || c == '>' || c == '|') return Error::invalid;
    }
    Info info;
    auto error = locate(cwd, slash == path.npos ? "." : path.substr(0, slash + 1),
                        target, info);
    if (error != Error::none) return error;
    if (!info.directory) return Error::not_directory;
    auto length = std::strlen(target.data());
    if (length == 1) return Error::read_only;
    if (name.size() + length + 1 > path_limit) return Error::too_long;
    target[length++] = '/';
    name.copy(target.data() + length, name.size());
    target[length + name.size()] = 0;
    if (!inside_sd(target)) return Error::read_only;
    error = stat(target, info);
    if (error == Error::none) return Error::exists;
    if (error != Error::absent) return error;
    return Error::none;
}

Card::Error Card::prepare_new_write(Write operation,const Path &cwd,std::string_view input,Path &target) const noexcept {
    const auto scope=operation==Write::mkdir ? WriteScope::mkdir : operation==Write::touch ? WriteScope::touch : WriteScope::any;
    Error result=Error::read_only;
    if (scope!=WriteScope::any && safe_write_armed(scope)) {
        result=new_target(cwd,input,target);
    }
    if (result!=Error::none) disarm_safe_write();
    return result;
}

Card::Error Card::confirm_new_write(Write operation,const Path &target) const noexcept {
    const auto scope=operation==Write::mkdir ? WriteScope::mkdir : operation==Write::touch ? WriteScope::touch : WriteScope::any;
    if (scope==WriteScope::any || !safe_write_armed(scope)) {
        disarm_safe_write(); return Error::read_only;
    }
    const auto result=provider_->bind_safe_write(scope,target);
    if (result!=Error::none) { disarm_safe_write(); return result; }
    return write(operation,Path{'/'},target.data());
}

Card::Error Card::write(Write operation, const Path &cwd, std::string_view first,
                        std::string_view second) const noexcept {
    struct Revoke { const Card &card; ~Revoke() { card.disarm_safe_write(); } } revoke{*this};
    if (safe_write_supported() && operation != Write::mkdir && operation != Write::touch) return Error::read_only;
    if (safe_write_supported() && !safe_write_armed(operation == Write::mkdir ? WriteScope::mkdir : WriteScope::touch)) return Error::read_only;
    Path source{}, target{};
    const bool two_paths = operation == Write::copy || operation == Write::move;
    if (two_paths || operation == Write::remove) {
        const auto error = mutable_file(cwd, first, source);
        if (error != Error::none) return error;
    }
    if (operation == Write::remove_dir) {
        const auto error = empty_directory(cwd, first, source);
        if (error != Error::none) return error;
    }
    if (operation != Write::remove && operation != Write::remove_dir) {
        const auto path = two_paths ? second : first;
        const auto error=new_target(cwd,path,target);
        if (error!=Error::none) return error;
    }
    if (!provider_) return Error::read_only;
    return provider_->mutate(operation, source.data(), target.data());
}
Card::Path Card::copy_path(CopyKind kind, CopyNumber number, bool temporary) noexcept {
    Path result{};
    if (!number || number > copy_limit) return result;
    const char *prefix = nullptr;
    switch (kind) {
    case CopyKind::note: prefix = "NOTE"; break;
    case CopyKind::edit: prefix = "EDIT"; break;
    case CopyKind::report: prefix = "DIAG"; break;
    }
    if (prefix) std::snprintf(result.data(), result.size(), "/sd/%s%04u.%s", prefix,
                             static_cast<unsigned>(number), temporary ? "TMP" : "TXT");
    return result;
}

Card::Error Card::save_new_text(CopyKind kind, std::string_view text, CopyNumber &number) const noexcept {
    number = 0;
    struct Revoke { const Card &card; ~Revoke() { card.disarm_safe_write(); } } revoke{*this};
    if (copy_scope(kind)==WriteScope::any || !safe_write_armed(copy_scope(kind))) return Error::read_only;
    if (!copy_path(kind, 1)[0]) return Error::invalid;
    if (text.size() > editor_limit) return Error::too_large;
    if (!utf8::text(text, true)) return Error::binary;
    const auto error = provider_->save_new_text(kind, text, number);
    if (error != Error::none) { number = 0; return error; }
    if (!number || number > copy_limit) { number = 0; return Error::write_io; }
    return Error::none;
}

Card::Error Card::append_note(std::string_view text, CopyNumber *saved) const noexcept {
    if (saved) *saved = 0;
    if (text.empty() || text.size() > 48 || text.find_first_not_of(' ') == text.npos) { disarm_safe_write(); return Error::invalid; }
    for (const char ch : text) if (ch < 32 || ch > 126) { disarm_safe_write(); return Error::invalid; }
    if (!available()) return Error::missing;
    if (safe_write_supported()) {
        std::array<char, 49> line{};
        text.copy(line.data(), text.size());
        line[text.size()] = '\n';
        CopyNumber number{};
        const auto result = save_new_text(CopyKind::note, {line.data(), text.size()+1}, number);
        volatile char *wipe=line.data();
        for (std::size_t i=0;i<line.size();++i) wipe[i]=0;
        if (saved) *saved = number;
        return result;
    }
    return provider_ ? provider_->append_note(text) : Error::read_only;
}
} // namespace basalt
