#include "basalt/shell_search.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace basalt {

using Error = Card::Error;

Error ShellSearch::begin(const Card &card, const Card::Path &cwd, bool content,
                         std::string_view needle, std::string_view path) noexcept {
    *this = ShellSearch{};
    if (needle.empty() || needle.size() > pattern_limit) return Error::invalid;
    Card::Info info;
    const auto error = card.locate(cwd, path, path_, info);
    if (error != Error::none) return error;
    if (info.directory == content) return content ? Error::is_directory : Error::not_directory;
    needle.copy(pattern_.data(), needle.size());
    pattern_size_ = static_cast<std::uint8_t>(needle.size());
    size_ = info.bytes;
    mode_ = content ? Mode::contents : Mode::names;
    if (content) {
        for (std::size_t i = 1, match = 0; i < needle.size(); ++i) {
            while (match && needle[match] != needle[i]) match = prefix_[match - 1];
            if (needle[match] == needle[i]) ++match;
            prefix_[i] = static_cast<std::uint8_t>(match);
        }
    }
    return Error::none;
}

Error ShellSearch::advance(const Card &card, Page &page) noexcept {
    page = {};
    const auto error = mode_ == Mode::names ? find(card, page) :
                       mode_ == Mode::contents ? grep(card, page) : Error::none;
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

Error ShellSearch::grep(const Card &card, Page &page) noexcept {
    int row = 0;
    const auto flush = [&] {
        if (line_hit_) {
            std::snprintf(page[row++].data(), columns + 1, "%llu: %s",
                          static_cast<unsigned long long>(line_no_), current_line_.data());
            matched_ = true;
        }
        ++line_no_;
        current_line_ = {};
        prefix_match_ = preview_size_ = 0;
        line_open_ = line_hit_ = false;
    };
    constexpr std::uint64_t unit_limit = 512;
    const auto end = offset_ + std::min(unit_limit, size_ - offset_);
    std::array<char, 96> block{};
    while (offset_ < end && row < rows) {
        std::size_t size = 0;
        const auto request = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), end - offset_));
        const auto error = card.read_block(path_, offset_, block.data(), request, size);
        if (error != Error::none) return error;
        if (!size || size > request) return Error::io;
        for (std::size_t i = 0; i < size && row < rows; ++i, ++offset_) {
            const auto ch = static_cast<unsigned char>(block[i]);
            if (ch == '\n') { flush(); continue; }
            if (ch == '\r') continue;
            if (ch < 32 && ch != '\t') return Error::binary;
            line_open_ = true;
            if (static_cast<std::size_t>(preview_size_) + 1 < current_line_.size())
                current_line_[preview_size_++] = ch == '\t' ? ' ' :
                                                 ch < 127 ? static_cast<char>(ch) : '?';
            if (!line_hit_) {
                while (prefix_match_ && pattern_[prefix_match_] != static_cast<char>(ch))
                    prefix_match_ = prefix_[prefix_match_ - 1];
                if (pattern_[prefix_match_] == static_cast<char>(ch))
                    ++prefix_match_;
                if (prefix_match_ == pattern_size_) line_hit_ = true;
            }
        }
    }
    if (offset_ == size_) {
        if (line_open_) flush();
        cancel();
    }
    return Error::none;
}

} // namespace basalt
