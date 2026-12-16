#include "basalt/shell_search.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace basalt {

using Error = Card::Error;

static char fold_ascii(char byte, bool enabled) noexcept {
    return enabled && byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte + ('a' - 'A')) : byte;
}

Error ShellSearch::begin(const Card &card, const Card::Path &cwd, bool content,
                         std::string_view needle, std::string_view path, bool ignore_case) noexcept {
    *this = ShellSearch{};
    if (needle.empty() || needle.size() > pattern_limit) return Error::invalid;
    Card::Info info;
    const auto error = card.locate(cwd, path, path_, info);
    if (error != Error::none) return error;
    if (info.directory == content) return content ? Error::is_directory : Error::not_directory;
    ignore_case_ = content && ignore_case;
    for (std::size_t i = 0; i < needle.size(); ++i) pattern_[i] = fold_ascii(needle[i], ignore_case_);
    pattern_size_ = static_cast<std::uint8_t>(needle.size());
    size_ = info.bytes;
    mode_ = content ? Mode::contents : Mode::names;
    if (content) {
        for (std::size_t i = 1, match = 0; i < needle.size(); ++i) {
            while (match && pattern_[match] != pattern_[i]) match = prefix_[match - 1];
            if (pattern_[match] == pattern_[i]) ++match;
            prefix_[i] = static_cast<std::uint8_t>(match);
        }
    }
    return Error::none;
}

Error ShellSearch::begin_text(const Card &card, const Card::Path &cwd, TextTool tool,
                             std::string_view path, unsigned limit) noexcept {
    *this = ShellSearch{};
    if (limit > text_line_limit) return Error::invalid;
    Card::Info info;
    const auto located = card.locate(cwd, path, path_, info);
    if (located != Error::none) return located;
    if (info.directory) return Error::is_directory;
    size_ = info.bytes;
    remaining_lines_ = limit;
    mode_ = tool == TextTool::count_newlines ? Mode::count_lines : Mode::text_preview;
    if (tool != TextTool::tail || !limit || !size_) return Error::none;

    // Locate the last N logical lines without retaining the file or a ring buffer.
    constexpr std::uint64_t scan_limit = 4096;
    const auto floor = size_ > scan_limit ? size_ - scan_limit : 0;
    std::array<char, 96> block{};
    auto end = size_;
    unsigned found = 0;
    while (end > floor) {
        const auto amount = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), end - floor));
        const auto start = end - amount;
        for (std::size_t read = 0; read < amount;) {
            std::size_t got = 0;
            const auto error = card.read_block(path_, start + read, block.data() + read, amount - read, got);
            if (error != Error::none) return error;
            if (!got || got > amount - read) return Error::io;
            read += got;
        }
        for (auto i = amount; i > 0; --i) {
            const auto boundary = start + i;
            // A final newline terminates the last line; it doesn't introduce another one.
            if (boundary < size_ && block[i - 1] == '\n' && ++found == limit) {
                offset_ = boundary;
                return Error::none;
            }
        }
        end = start;
    }
    offset_ = floor;
    tail_limited_ = floor != 0;
    return Error::none;
}

Error ShellSearch::advance(const Card &card, Page &page) noexcept {
    page = {};
    const auto error = mode_ == Mode::names ? find(card, page) :
                       active() ? scan_text(card, page) : Error::none;
    if (error != Error::none) cancel();
    return error;
}

Error ShellSearch::find(const Card &card, Page &page) noexcept {
    int row = 0;
    for (unsigned work = 0; work < 24 && row < rows;) {
        struct Item {
            std::size_t skip;
            Card::Info info;
            std::array<char, Card::name_limit + 1> name{};
        } item{cursors_[depth_], {}};
        const auto error = card.list(path_, [](void *ctx, std::string_view name, Card::Info info) noexcept {
            auto &item = *static_cast<Item *>(ctx);
            if (name.empty() || name == "." || name == ".." ||
                name.size() > Card::name_limit || name.find('/') != name.npos) return true;
            if (item.skip) { --item.skip; return true; }
            name.copy(item.name.data(), name.size());
            item.info = info;
            return false;
        }, &item);
        if (error != Error::none) return error;
        ++work;
        if (!item.name[0]) {
            if (!depth_) { cancel(); break; }
            const auto back = std::string_view(path_.data()).rfind('/');
            path_[std::max(back, std::size_t{1})] = 0;
            --depth_;
            continue;
        }
        const std::string_view name(item.name.data());
        Card::Path child = path_;
        auto n = std::strlen(child.data());
        if (n > 1 && n < Card::path_limit) child[n++] = '/';
        if (n >= Card::path_limit || name.size() > Card::path_limit - n) {
            ++cursors_[depth_];
            continue;
        }
        name.copy(child.data() + n, name.size());
        n += name.size();
        child[n] = 0;
        if (name.find(std::string_view(pattern_.data(), pattern_size_)) != name.npos) {
            const int needed = n > columns ? 2 : 1;
            if (row + needed > rows) break;
            const std::string_view display(child.data(), n);
            display.substr(0, columns).copy(page[row++].data(), columns);
            if (needed == 2) display.substr(columns).copy(page[row++].data(), columns);
            matched_ = true;
        }
        ++cursors_[depth_];
        if (item.info.directory && static_cast<std::size_t>(depth_) + 1 < cursors_.size()) {
            path_ = child;
            cursors_[++depth_] = 0;
        }
    }
    return Error::none;
}

Error ShellSearch::scan_text(const Card &card, Page &page) noexcept {
    const bool count_only = counting(), preview = text_preview();
    if (preview && !remaining_lines_) { cancel(); return Error::none; }
    int row = 0;
    const auto flush = [&] {
        if (preview) {
            page[row++] = current_line_;
            if (line_clipped_) std::copy_n("...", 3, page[row - 1].begin() + columns - 3);
            --remaining_lines_;
            matched_ = true;
        } else if (line_hit_) {
            auto &line = page[row++];
            const int written = std::snprintf(line.data(), line.size(), "%llu: ",
                                              static_cast<unsigned long long>(line_no_));
            const auto prefix = std::clamp(written, 0, columns);
            const auto count = std::min<int>(preview_size_, columns - prefix);
            std::copy_n(current_line_.begin(), count, line.begin() + prefix);
            line[prefix + count] = 0;
            matched_ = true;
        }
        ++line_no_;
        current_line_ = {};
        prefix_match_ = preview_size_ = 0;
        line_open_ = line_hit_ = line_clipped_ = false;
    };
    const std::uint64_t unit_limit = count_only ? 8192 : 512;
    const auto end = offset_ + std::min(unit_limit, size_ - offset_);
    std::array<char, 96> block{};
    const auto has_rows = [&] { return row < rows && (!preview || remaining_lines_); };
    while (offset_ < end && has_rows()) {
        std::size_t size = 0;
        const auto request = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), end - offset_));
        const auto error = card.read_block(path_, offset_, block.data(), request, size);
        if (error != Error::none) return error;
        if (!size || size > request) return Error::io;
        for (std::size_t i = 0; i < size && has_rows(); ++i, ++offset_) {
            const auto ch = static_cast<unsigned char>(block[i]);
            if (count_only) { if (ch == '\n') ++line_no_; continue; }
            if (ch == '\n') { flush(); continue; }
            if (ch == '\r') continue;
            if (ch < 32 && ch != '\t') return Error::binary;
            line_open_ = true;
            const auto width = static_cast<unsigned>(preview ? columns : 24);
            if (preview_size_ < width)
                current_line_[preview_size_++] = ch == '\t' ? ' ' :
                                                 ch < 127 ? static_cast<char>(ch) : '?';
            else line_clipped_ = true;
            if (!preview && !line_hit_) {
                const auto byte = fold_ascii(static_cast<char>(ch), ignore_case_);
                while (prefix_match_ && pattern_[prefix_match_] != byte)
                    prefix_match_ = prefix_[prefix_match_ - 1];
                if (pattern_[prefix_match_] == byte)
                    ++prefix_match_;
                if (prefix_match_ == pattern_size_) line_hit_ = true;
            }
        }
    }
    if (offset_ == size_ || (preview && !remaining_lines_)) {
        if (count_only) {
            std::snprintf(page[0].data(), columns + 1, "%llu lineas",
                          static_cast<unsigned long long>(line_no_ - 1));
            matched_ = true;
        } else if (line_open_ && has_rows()) flush();
        cancel();
    }
    return Error::none;
}

} // namespace basalt
