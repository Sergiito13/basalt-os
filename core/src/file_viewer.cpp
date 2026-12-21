#include "basalt/file_viewer.hpp"

#include <algorithm>

namespace basalt {
namespace {
constexpr std::size_t work_bytes = 768, block_bytes = 192;
constexpr bool continuation(unsigned char c) noexcept { return (c & 0xc0) == 0x80; }
constexpr bool binary(unsigned char c) noexcept { return c < 32 && c != '\t' && c != '\r' && c != '\n'; }
}

void FileViewer::open(const Card::Path &path, ReadingFont font) noexcept {
    const auto requested = path;
    close();
    font_ = font;
    Card::Info info;
    const auto error = card_.locate(requested, requested.data(), path_, info);
    if (error != Card::Error::none || info.directory) {
        fail(info.directory ? Card::Error::is_directory : error);
        return;
    }
    size_ = info.bytes;
    load(0);
}

void FileViewer::close() noexcept {
    *this = FileViewer{card_};
}

void FileViewer::fail(Card::Error error) noexcept {
    error_ = error;
    task_ = Task::idle;
    lines_ = {};
    count_ = 0;
    status_ = error == Card::Error::binary ? "Archivo binario" :
              error == Card::Error::missing ? "Sin tarjeta SD" : "No se puede leer";
}

void FileViewer::media_changed() noexcept {
    Card::Path path;
    Card::Info info;
    const auto error = card_.locate(path_, path_.data(), path, info);
    if (error != Card::Error::none) fail(error);
    else if (info.directory || info.bytes != size_) fail(Card::Error::io);
}

void FileViewer::load(std::uint64_t at) noexcept {
    top_ = cursor_ = line_start_ = at;
    count_ = used_ = 0;
    line_bytes_ = longest_ = 0;
    lines_ = {};
    offsets_ = {};
    next_page_ = size_;
    status_ = size_ ? "" : "Archivo vacio";
    task_ = at < size_ ? Task::page : Task::idle;
}

bool FileViewer::read(std::uint64_t at, char *out, std::size_t n, std::size_t &got) noexcept {
    const auto error = card_.read_block(path_, at, out, n, got);
    if (error == Card::Error::none && got && got <= n) return true;
    fail(error == Card::Error::none ? Card::Error::io : error);
    return false;
}

void FileViewer::finish_row() noexcept {
    auto &line = lines_[count_];
    // Avoid ending a visible window halfway through a UTF-8 character.
    if (line.clipped && used_) {
        auto i = used_;
        while (i > 1 && continuation(static_cast<unsigned char>(line.text[i - 1]))) --i;
        const auto lead = static_cast<unsigned char>(line.text[i - 1]);
        const unsigned needed = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc2 ? 2 : 1;
        if (static_cast<unsigned>(used_ - i + 1) < needed) line.text[i - 1] = 0;
    }
    longest_ = std::max(longest_, line_bytes_);
    offsets_[count_++] = line_start_;
    line_start_ = cursor_;
    used_ = 0;
    line_bytes_ = 0;
}

void FileViewer::previous(std::uint64_t exclusive, unsigned count) noexcept {
    cursor_ = exclusive;
    backwards_ = static_cast<std::uint8_t>(count);
    task_ = Task::previous;
    status_ = "Volviendo...";
}

bool FileViewer::move(bool forward, bool page) noexcept {
    if (finding_ || busy() || error_ != Card::Error::none) return false;
    if (forward) {
        const auto at = page ? next_page_ : count_ >= 2 ? offsets_[1] : size_;
        if (at >= size_) return false;
        load(at);
    } else {
        if (!top_) return false;
        // The delimiter immediately preceding top_ belongs to the current boundary.
        previous(top_ - 1, page ? visible_rows() : 1);
    }
    return true;
}

bool FileViewer::pan(bool right) noexcept {
    if (finding_ || busy() || error_ != Card::Error::none) return false;
    constexpr std::uint64_t step = 24;
    if (right) {
        if (longest_ <= column_ || longest_ - column_ <= columns) return false;
        column_ += step;
    } else {
        if (!column_) return false;
        column_ -= std::min(column_, step);
    }
    load(top_);
    return true;
}

bool FileViewer::home() noexcept {
    if (finding_ || error_ != Card::Error::none || (!top_ && !column_ && !busy())) return false;
    column_ = 0;
    load(0);
    return true;
}

bool FileViewer::find() noexcept {
    if (finding_ || busy() || error_ != Card::Error::none) return false;
    input_ = {};
    input_size_ = 0;
    finding_ = true;
    return true;
}

bool FileViewer::type(char16_t ch) noexcept {
    if (!finding_) return ch == u'/' ? find() : ch == u'n' ? next() : false;
    if (ch < 32 || (ch >= 0x7f && ch <= 0x9f) || (ch >= 0xd800 && ch <= 0xdfff)) return false;
    const unsigned n = ch < 0x80 ? 1 : ch < 0x800 ? 2 : 3;
    if (input_size_ + n > query_limit) return false;
    if (n == 3) input_[input_size_++] = static_cast<char>(0xe0 | (ch >> 12));
    if (n > 1) input_[input_size_++] = static_cast<char>((n == 2 ? 0xc0 : 0x80) | ((ch >> 6) & (n == 2 ? 31 : 63)));
    input_[input_size_++] = static_cast<char>(n == 1 ? ch : 0x80 | (ch & 63));
    input_[input_size_] = 0;
    return true;
}

bool FileViewer::erase() noexcept {
    if (!finding_ || !input_size_) return false;
    do { --input_size_; } while (input_size_ && continuation(static_cast<unsigned char>(input_[input_size_])));
    input_[input_size_] = 0;
    return true;
}

bool FileViewer::cancel_input() noexcept {
    if (!finding_) return false;
    finding_ = false;
    return true;
}

bool FileViewer::cancel_search() noexcept {
    if (!searching()) return false;
    task_ = Task::idle;
    status_ = "Busqueda cancelada";
    return true;
}

void FileViewer::start_search(std::uint64_t at, std::uint64_t line) noexcept {
    cursor_ = at;
    line_start_ = line;
    matched_ = 0;
    task_ = Task::search;
    status_ = "Buscando...";
}

bool FileViewer::next() noexcept {
    if (busy() || error_ != Card::Error::none) return false;
    if (finding_) {
        if (!input_size_) return false;
        finding_ = false;
        pattern_ = input_;
        pattern_size_ = input_size_;
        prefix_ = {};
        for (unsigned i = 1, match = 0; i < pattern_size_; ++i) {
            while (match && pattern_[i] != pattern_[match]) match = prefix_[match - 1];
            if (pattern_[i] == pattern_[match]) ++match;
            prefix_[i] = static_cast<std::uint8_t>(match);
        }
        has_hit_ = false;
        start_search(top_, top_);
        return true;
    }
    if (!pattern_size_) return find();
    const bool repeat = has_hit_ && hit_line_ >= top_ && hit_line_ < next_page_;
    start_search(repeat ? hit_at_ + 1 : top_, repeat ? hit_line_ : top_);
    return true;
}

bool FileViewer::poll() noexcept {
    if (!busy()) return false;
    const auto old_count = count_;
    std::array<char, block_bytes> block{};
    if (task_ == Task::previous) {
        for (std::size_t work = 0; cursor_ && work < work_bytes;) {
            const auto amount = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), cursor_));
            const auto start = cursor_ - amount;
            for (std::size_t done = 0; done < amount;) {
                std::size_t got{};
                if (!read(start + done, block.data() + done, amount - done, got)) return true;
                done += got;
            }
            work += amount;
            for (auto i = amount; i; --i) {
                if (block[i - 1] == '\n' && --backwards_ == 0) {
                    load(start + i);
                    return true;
                }
            }
            cursor_ = start;
        }
        if (cursor_) return false;
        load(0);
        return true;
    }

    const auto end = cursor_ + std::min<std::uint64_t>(work_bytes, size_ - cursor_);
    while (cursor_ < end) {
        std::size_t got{};
        const auto request = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), end - cursor_));
        if (!read(cursor_, block.data(), request, got)) return true;
        for (std::size_t i = 0; i < got; ++i) {
            const auto byte = static_cast<unsigned char>(block[i]);
            ++cursor_;
            if (binary(byte)) { fail(Card::Error::binary); return true; }
            if (task_ == Task::search) {
                if (byte == '\n') { line_start_ = cursor_; matched_ = 0; continue; }
                while (matched_ && pattern_[matched_] != block[i]) matched_ = prefix_[matched_ - 1];
                if (pattern_[matched_] == block[i]) ++matched_;
                if (matched_ == pattern_size_) {
                    hit_at_ = cursor_ - pattern_size_;
                    hit_line_ = line_start_;
                    has_hit_ = true;
                    const auto col = hit_at_ - hit_line_;
                    column_ = (col >= columns || col + pattern_size_ > columns) ? col : 0;
                    load(hit_line_);
                    return true;
                }
                continue;
            }

            if (byte == '\n') {
                finish_row();
                if (count_ == visible_rows()) {
                    next_page_ = cursor_;
                    task_ = Task::idle;
                    return true;
                }
            } else if (byte != '\r') {
                if (line_bytes_++ >= column_) {
                    auto &line = lines_[count_];
                    if (used_ == columns) line.clipped = true;
                    else if (used_ || !continuation(byte))
                        line.text[used_++] = byte == '\t' ? ' ' : static_cast<char>(byte);
                }
            }
        }
    }
    if (cursor_ == size_) {
        if (task_ == Task::search) status_ = "Sin coincidencias";
        else if (cursor_ > line_start_) finish_row();
        task_ = Task::idle;
        return true;
    }
    return count_ != old_count;
}

} // namespace basalt
