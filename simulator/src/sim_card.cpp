#include "sim_card.hpp"

#include <algorithm>
#include <cstring>

namespace basalt::preview {
namespace {
using Error = Card::Error;
using Write = Card::Write;
constexpr char fold(char ch) noexcept { return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch; }
bool equal(std::string_view a, std::string_view b) noexcept {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return fold(x) == fold(y); });
}

std::string_view parent(std::string_view path) noexcept {
    return path.substr(0, path.rfind('/'));
}

bool legal_path(std::string_view path) noexcept {
    if (path.size() > Card::path_limit || path.size() < 5 || path.substr(0, 4) != "/sd/") return false;
    path.remove_prefix(4);
    while (!path.empty()) {
        const auto slash = path.find('/');
        const auto name = path.substr(0, slash);
        if (name.empty() || name.size() > Card::name_limit || name.back() == '.' ||
            name.back() == ' ') return false;
        for (char c : name) {
            if (c < 32 || c > 126 || c == ':' || c == '\\' || c == '"' ||
                c == '*' || c == '?' || c == '<' || c == '>' || c == '|') return false;
        }
        if (slash == path.npos) return true;
        path.remove_prefix(slash + 1);
    }
    return false;
}
} // namespace

SimCard::SimCard(std::uint64_t quota) noexcept : quota_(quota) {
    seed(Card{}, {'/', 's', 'd'});
}

void SimCard::seed(const Card &fixture, const Card::Path &directory) noexcept {
    struct Context { SimCard &self; const Card &fixture; const Card::Path &directory; };
    Context context{*this, fixture, directory};
    fixture.list(directory, [](void *user, std::string_view name, Card::Info info) noexcept {
        auto &ctx = *static_cast<Context *>(user);
        const auto i = ctx.self.empty_slot();
        const auto n = std::strlen(ctx.directory.data());
        if (i == slots || n + 1 + name.size() > Card::path_limit || info.bytes > file_limit)
            return false;
        auto &entry = ctx.self.entries_[i];
        entry.path = ctx.directory;
        entry.path[n] = '/';
        name.copy(entry.path.data() + n + 1, name.size());
        entry.directory = info.directory;
        if (entry.directory) ctx.self.seed(ctx.fixture, entry.path);
        else ctx.fixture.read_block(entry.path, 0, entry.data.data(), entry.data.size(), entry.size);
        return true;
    }, &context);
}

std::size_t SimCard::find(std::string_view name) const noexcept {
    for (std::size_t i = 0; i < slots; ++i)
        if (entries_[i].path[0] && equal(entries_[i].path.data(), name)) return i;
    return slots;
}

std::size_t SimCard::empty_slot() const noexcept {
    for (std::size_t i = 0; i < slots; ++i)
        if (!entries_[i].path[0]) return i;
    return slots;
}

std::uint64_t SimCard::used() const noexcept {
    std::uint64_t total = 0;
    for (const auto &entry : entries_) total += entry.size;
    return total;
}

Error SimCard::stat(const char *path, Card::Info &info) const noexcept {
    if (!mounted()) return Error::missing;
    if (equal(path, "/sd")) { info = {true, 0}; return Error::none; }
    const auto i = find(path);
    if (i == slots) return Error::absent;
    info = {entries_[i].directory, entries_[i].size};
    return Error::none;
}

Error SimCard::list(const char *path, Card::Visit visit, void *ctx) const noexcept {
    Card::Info info;
    const auto error = stat(path, info);
    if (error != Error::none) return error;
    if (!info.directory) return Error::not_directory;
    for (const auto &entry : entries_) {
        if (!entry.path[0]) continue;
        const std::string_view value(entry.path.data());
        if (!equal(parent(value), path)) continue;
        const auto name = value.substr(value.rfind('/') + 1);
        if (!visit(ctx, name, {entry.directory, entry.size})) break;
    }
    return Error::none;
}

Error SimCard::read(const char *path, std::uint64_t offset, char *out, std::size_t capacity,
                    std::size_t &size) const noexcept {
    size = 0;
    if (!mounted()) return Error::missing;
    if (read_fault_) return Error::io;
    const auto i = find(path);
    if (i == slots) return Error::absent;
    const auto &entry = entries_[i];
    if (entry.directory) return Error::is_directory;
    if (offset >= entry.size) return Error::none;
    const auto start = static_cast<std::size_t>(offset);
    size = std::min(capacity, entry.size - start);
    std::memcpy(out, entry.data.data() + start, size);
    return Error::none;
}

Error SimCard::space(Card::Space &out) const noexcept {
    out = {};
    if (!mounted()) return Error::missing;
    if (metadata_fault_) return Error::io;
    out = {quota_, quota_ - std::min(quota_, used())};
    return Error::none;
}

Error SimCard::mutate(Write operation, const char *from, const char *to) noexcept {
    if (!mounted()) return Error::missing;
    if (locked_) return Error::read_only;
    if (fault_ || metadata_fault_) return Error::write_io;
    const bool uses_source = operation == Write::copy || operation == Write::move ||
                             operation == Write::remove || operation == Write::remove_dir;
    std::size_t source = slots;
    if (uses_source) {
        if (!legal_path(from)) return Error::invalid;
        source = find(from);
        if (source == slots) return Error::absent;
        if (operation == Write::remove_dir) {
            if (!entries_[source].directory) return Error::not_directory;
            for (const auto &entry : entries_) {
                if (entry.path[0] && equal(parent(entry.path.data()), from)) return Error::not_empty;
            }
        } else if (entries_[source].directory) return Error::is_directory;
    }
    if (operation == Write::remove || operation == Write::remove_dir) {
        entries_[source] = {};
        return Error::none;
    }

    const std::string_view target(to);
    if (!legal_path(target)) return Error::invalid;
    if (find(target) != slots) return Error::exists;
    Card::Path directory{};
    const auto container = parent(target);
    container.copy(directory.data(), container.size());
    Card::Info info;
    const auto error = stat(directory.data(), info);
    if (error != Error::none) return error;
    if (!info.directory) return Error::not_directory;
    if (operation == Write::move) {
        entries_[source].path = {};
        target.copy(entries_[source].path.data(), target.size());
        return Error::none;
    }
    const auto dest = empty_slot();
    if (dest == slots) return Error::full;
    if (operation == Write::copy) {
        Card::Space capacity;
        space(capacity);
        if (entries_[source].size > capacity.free) return Error::full;
        entries_[dest] = entries_[source];
    }
    auto &entry = entries_[dest];
    entry.path = {};
    target.copy(entry.path.data(), target.size());
    entry.directory = operation == Write::mkdir;
    return Error::none;
}

Error SimCard::replace_text(const char *path, std::string_view text) noexcept {
    if (!mounted()) return Error::missing;
    if (locked_) return Error::read_only;
    if (fault_ || metadata_fault_) return Error::write_io;
    if (!legal_path(path)) return Error::invalid;
    const auto slot = find(path);
    if (slot == slots) return Error::absent;
    auto &entry = entries_[slot];
    if (entry.directory) return Error::is_directory;
    if (text.size() > entry.data.size()) return Error::too_large;
    Card::Space info;
    space(info);
    if (text.size() > entry.size && text.size() - entry.size > info.free) return Error::full;
    entry.data = {};
    text.copy(entry.data.data(), text.size());
    entry.size = text.size();
    return Error::none;
}

Error SimCard::append_note(std::string_view text) noexcept {
    if (!mounted()) return Error::missing;
    if (locked_) return Error::read_only;
    if (fault_ || metadata_fault_) return Error::write_io;
    constexpr std::string_view target = "/sd/notes.txt";
    auto slot = find(target);
    if (slot != slots && entries_[slot].directory) return Error::is_directory;
    const bool create = slot == slots;
    if (create) slot = empty_slot();
    if (slot == slots) return Error::full;
    auto &entry = entries_[slot];
    const std::size_t separator = entry.size && entry.data[entry.size - 1] != '\n' ? 1 : 0;
    const std::size_t required = text.size() + 1 + separator;
    Card::Space info;
    space(info);
    if (required > info.free) return Error::full;
    if (required > entry.data.size() - entry.size) return Error::too_large;
    if (create) target.copy(entry.path.data(), target.size());
    if (separator) entry.data[entry.size++] = '\n';
    text.copy(entry.data.data() + entry.size, text.size());
    entry.size += text.size();
    entry.data[entry.size++] = '\n';
    return Error::none;
}

} // namespace basalt::preview
