#include "basalt/file_browser.hpp"
#include "card_preview.hpp"

#include <algorithm>
#include <cstring>
#include <new>

namespace basalt {

void FileBrowser::close() noexcept {
    // Preserve the borrowed provider without staging a second browser on the stack.
    const Card card = card_;
    this->~FileBrowser();
    ::new (this) FileBrowser{card};
}

void FileBrowser::open() noexcept {
    close();
    load();
}

void FileBrowser::load() noexcept {
    count_ = 0;
    extra_ = false;
    lines_.fill({});
    struct Window { FileBrowser &view; std::size_t skip; } state{*this, offset_};
    error_ = card_.list(path_, [](void *ctx, std::string_view name, Card::Info info) noexcept {
        auto &state = *static_cast<Window *>(ctx);
        if (name.empty() || name.size() > Card::name_limit) return true;
        if (state.skip > 0) { --state.skip; return true; }
        auto &view = state.view;
        if (view.count_ == rows) { view.extra_ = true; return false; }
        auto &line = view.lines_[view.count_++];
        name.copy(line.name.data(), name.size());
        line.directory = info.directory;
        return true;
    }, &state);
    selected_ = count_ ? std::min(selected_, count_ - 1) : 0;
}

bool FileBrowser::move(bool down) noexcept {
    if (reading_ || !count_ || error_ != Card::Error::none) return false;
    if (down && selected_ + 1 < count_) { ++selected_; return true; }
    if (!down && selected_ > 0) { --selected_; return true; }
    if (down ? !extra_ : !offset_) return false;
    if (down) ++offset_;
    else --offset_;
    load();
    return true;
}

bool FileBrowser::enter() noexcept {
    if (reading_ || !count_ || error_ != Card::Error::none) return false;
    Card::Path next;
    Card::Info info;
    error_ = card_.locate(path_, selected_name(), next, info);
    if (error_ != Card::Error::none) return true;
    if (info.directory) {
        path_ = next;
        offset_ = 0;
        selected_ = 0;
        load();
        return true;
    }
    reading_ = true;
    preview_ = {};
    std::array<char, 96> block{};
    std::size_t bytes = 0;
    error_ = card_.read_block(next, 0, block.data(), block.size(), bytes);
    if (error_ != Card::Error::none || bytes > block.size()) {
        if (error_ == Card::Error::none) error_ = Card::Error::io;
        return true;
    }
    if (!bytes) {
        if (info.bytes) error_ = Card::Error::io;
        else preview_[0] = {"Archivo vacio"};
        return true;
    }
    std::size_t line = 0, col = 0;
    for (std::size_t i = 0; i < bytes && line < preview_.size(); ++i) {
        const auto ch = static_cast<unsigned char>(block[i]);
        if (ch == '\r') continue;
        if (ch == '\n') { ++line; col = 0; continue; }
        const char cell = card_preview::cell(ch);
        if (!cell) {
            preview_ = {};
            error_ = Card::Error::binary;
            return true;
        }
        if (col == preview_[line].size() - 1) { ++line; col = 0; }
        if (line < preview_.size()) preview_[line][col++] = cell;
    }
    return true;
}

bool FileBrowser::back() noexcept {
    if (reading_) {
        reading_ = false;
        load();
        return true;
    }
    if (std::string_view(path_.data()) == "/sd") {
        if (error_ == Card::Error::none) return false;
        load();
        return true;
    }
    const auto slash = std::string_view(path_.data()).rfind('/');
    path_[slash] = 0;
    offset_ = 0;
    selected_ = 0;
    load();
    return true;
}

} // namespace basalt
