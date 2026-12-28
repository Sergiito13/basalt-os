#include "basalt/shell_tools.hpp"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <new>

namespace basalt {
namespace {
constexpr auto max_i = std::numeric_limits<std::int64_t>::max();
constexpr auto min_i = std::numeric_limits<std::int64_t>::min();

struct Parser {
    std::string_view input;
    CalcError error = CalcError::none;
    void space() noexcept {
        while (!input.empty() && input.front() == ' ') input.remove_prefix(1);
    }
    bool take(char ch) noexcept {
        space();
        if (input.empty() || input.front() != ch) return false;
        input.remove_prefix(1);
        return true;
    }
    std::int64_t fail(CalcError value) noexcept {
        if (error == CalcError::none) error = value;
        return 0;
    }
    std::int64_t factor(unsigned depth) noexcept {
        if (depth > 8) return fail(CalcError::too_deep);
        const bool minus = take('-');
        if (!minus) take('+');
        if (take('(')) {
            const auto v = sum(depth + 1);
            if (!take(')')) return fail(CalcError::syntax);
            if (!minus) return v;
            return v == min_i ? fail(CalcError::overflow) : -v;
        }
        space();
        if (input.empty() || input.front() < '0' || input.front() > '9') return fail(CalcError::syntax);
        const auto limit = static_cast<std::uint64_t>(max_i) + unsigned(minus);
        std::uint64_t magnitude = 0;
        while (!input.empty() && input.front() >= '0' && input.front() <= '9') {
            const auto digit = static_cast<unsigned>(input.front() - '0');
            input.remove_prefix(1);
            if (magnitude > (limit - digit) / 10) return fail(CalcError::overflow);
            magnitude = magnitude * 10 + digit;
        }
        if (minus && magnitude == limit) return min_i;
        return minus ? -static_cast<std::int64_t>(magnitude) : static_cast<std::int64_t>(magnitude);
    }
    std::int64_t term(unsigned depth) noexcept {
        auto a = factor(depth);
        while (error == CalcError::none) {
            space();
            if (input.empty()) break;
            const auto op = input.front();
            if (op != '*' && op != '/' && op != '%') break;
            input.remove_prefix(1);
            const auto b = factor(depth);
            if (error != CalcError::none) break;
            if (op == '*') {
                if ((a > 0 && ((b > 0 && a > max_i / b) || (b < 0 && b < min_i / a))) ||
                    (a < 0 && ((b > 0 && a < min_i / b) || (b < 0 && a < max_i / b))))
                    return fail(CalcError::overflow);
                a *= b;
            } else {
                if (!b) return fail(CalcError::zero);
                if (a == min_i && b == -1) return fail(CalcError::overflow);
                a = op == '/' ? a / b : a % b;
            }
        }
        return a;
    }
    std::int64_t sum(unsigned depth) noexcept {
        auto a = term(depth);
        while (error == CalcError::none) {
            space();
            if (input.empty()) break;
            const auto op = input.front();
            if (op != '+' && op != '-') break;
            input.remove_prefix(1);
            const auto b = term(depth);
            if (error != CalcError::none) break;
            if (op == '+') {
                if ((b > 0 && a > max_i - b) || (b < 0 && a < min_i - b))
                    return fail(CalcError::overflow);
                a += b;
            } else {
                if ((b < 0 && a > max_i + b) || (b > 0 && a < min_i + b))
                    return fail(CalcError::overflow);
                a -= b;
            }
        }
        return a;
    }
};

void put(ShellTools::Row &row, std::string_view s) noexcept {
    const auto n = s.copy(row.data(), row.size() - 1);
    if (s.size() > n) row[n - 1] = '~';
    row[n] = 0;
}
} // namespace

CalcError calculate(std::string_view text, std::int64_t &result) noexcept {
    Parser parser{text};
    const auto value = parser.sum(0);
    parser.space();
    if (parser.error != CalcError::none) return parser.error;
    if (!parser.input.empty()) return CalcError::syntax;
    result = value;
    return CalcError::none;
}

Card::Error ShellTools::begin(Kind kind, Card card, const Card::Path &cwd, std::string_view a,
                              std::string_view b, IntegrityJob::Mode mode) noexcept {
    cancel();
    error_ = Card::Error::none;
    limit_ = nullptr;
    if (kind == Kind::integrity) {
        ::new (&scratch_.integrity) IntegrityJob{};
        error_ = scratch_.integrity.begin(card,cwd,a,b,mode);
        if (error_ != Card::Error::none) {
            limit_ = scratch_.integrity.detail();
            scratch_.integrity.cancel();
            return error_;
        }
        kind_ = kind;
        return error_;
    }
    ::new (&scratch_.sorted) SortRows{};
    first_ = {};
    second_ = {};
    dir_offset_.fill(0);
    dir_length_.fill(0);
    depth_ = nodes_ = kept_ = next_ = 0;
    total_ = 0;
    checksum_ = 0xffffffffu;
    started_ = previous_ = a_ready_ = b_ready_ = a_eof_ = b_eof_ = differed_ = false;
    Card::Info info;
    error_ = card.locate(cwd, a, first_.path, info);
    if (error_ != Card::Error::none) return error_;
    if (kind == Kind::tree || kind == Kind::du) {
        if (kind == Kind::tree && !info.directory) return error_ = Card::Error::not_directory;
        dir_length_[0] = static_cast<std::uint8_t>(std::char_traits<char>::length(first_.path.data()));
        if (!info.directory) { total_ = info.bytes; started_ = true; depth_ = depth_limit + 1; }
    } else {
        if (info.directory) return error_ = Card::Error::is_directory;
        if (info.bytes > file_limit) return error_ = Card::Error::too_large;
        first_.size = static_cast<std::uint32_t>(info.bytes);
        if (kind == Kind::diff) {
            error_ = card.locate(cwd, b, second_.path, info);
            if (error_ != Card::Error::none) return error_;
            if (info.directory) return error_ = Card::Error::is_directory;
            if (info.bytes > file_limit) return error_ = Card::Error::too_large;
            second_.size = static_cast<std::uint32_t>(info.bytes);
        }
    }
    kind_ = kind;
    return Card::Error::none;
}

bool ShellTools::Reader::refill(Card card, Card::Error &error) noexcept {
    const auto request = std::min<std::size_t>(block.size(), size - offset);
    std::size_t got = 0;
    error = card.read_block(path, offset, block.data(), request, got);
    if (error != Card::Error::none) return false;
    if (!got) {
        error = Card::Error::io;
        return false;
    }
    offset += static_cast<std::uint32_t>(got);
    begin = 0;
    end = static_cast<std::uint8_t>(got);
    return true;
}

ShellTools::Reader::Item ShellTools::Reader::next(Card card, Card::Error &error,
                                                const char *&limit) noexcept {
    // At most one refill per visit. If a partial buffer remains, consume it first.
    if (begin == end && offset < size && !refill(card, error)) return Item::failed;
    auto complete = [&](bool newline) noexcept {
        if (++lines > line_limit) {
            limit = "Limite: 128 lineas por texto";
            error = Card::Error::too_large;
            return Item::failed;
        }
        terminated = newline;
        line[length] = 0;
        return Item::line;
    };
    while (begin != end) {
        const auto c = static_cast<unsigned char>(block[begin++]);
        // Keep CR separately so a CRLF split across read blocks is still one line.
        if (c == '\n') return complete(true);
        if (terminated) { error = Card::Error::binary; return Item::failed; }
        if (c == '\r') { terminated = true; continue; }
        if ((c < 32 && c != '\t') || c > 126) { error = Card::Error::binary; return Item::failed; }
        if (length == line.size() - 1) {
            limit = "Limite: 34 columnas por linea";
            error = Card::Error::too_large;
            return Item::failed;
        }
        line[length++] = static_cast<char>(c);
    }
    if (offset < size) return Item::pending;
    if (terminated) { error = Card::Error::binary; return Item::failed; }
    return length ? complete(false) : Item::end;
}

ShellTools::Step ShellTools::tree_step(Card card, Row &line) noexcept {
    const bool display = kind_ == Kind::tree;
    if (!started_) {
        started_ = true;
        if (display) { put(line, first_.path.data()); return Step::row; }
    }
    if (depth_ > depth_limit) {
        if (display) return finish();
        if (previous_) return finish();
        previous_ = true;
        std::snprintf(line.data(), line.size(), "%llu B (datos)",
                      static_cast<unsigned long long>(total_));
        return Step::row;
    }

    struct Child {
        unsigned skip;
        bool found = false;
        Card::Info info{};
        std::array<char, Card::name_limit + 1> name{};
        std::size_t length = 0;
        bool invalid = false;
    } child{dir_offset_[depth_]};
    const auto visit = [](void *ctx, std::string_view name, Card::Info info) noexcept {
        auto &next = *static_cast<Child *>(ctx);
        if (next.skip) { --next.skip; return true; }
        next.info = info;
        next.found = true;
        if (name.empty() || name == "." || name == ".." || name.size() > Card::name_limit ||
            name.find('/') != name.npos || name.find('\\') != name.npos ||
            std::any_of(name.begin(), name.end(), [](unsigned char ch) { return ch < 32 || ch > 126; })) {
            next.invalid = true;
        } else {
            next.length = name.copy(next.name.data(), name.size());
        }
        return false;
    };
    const auto result = card.list(first_.path, visit, &child);
    if (result != Card::Error::none) return fail(result);
    if (!child.found) {
        if (!depth_) depth_ = depth_limit + 1;
        else first_.path[dir_length_[--depth_]] = 0;
        return Step::pending;
    }
    if (child.invalid) return fail(Card::Error::invalid);
    if (++nodes_ > entry_limit) return fail(Card::Error::too_large, "Limite: 128 entradas");
    ++dir_offset_[depth_];
    if (display) {
        std::array<char, Card::name_limit + depth_limit * 2 + 3> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%*s%s%s", static_cast<int>(depth_ * 2), "",
                      child.name.data(), child.info.directory ? "/" : "");
        put(line, buffer.data());
    }
    if (child.info.directory) {
        if (depth_ == depth_limit) return fail(Card::Error::too_large, "Limite: 4 carpetas de fondo");
        auto end = dir_length_[depth_];
        const bool slash = first_.path[end - 1] != '/';
        if (end + unsigned(slash) + child.length > Card::path_limit) return fail(Card::Error::too_long);
        if (slash) first_.path[end++] = '/';
        child.name.back() = 0;
        std::copy_n(child.name.data(), child.length + 1, first_.path.data() + end);
        dir_length_[++depth_] = static_cast<std::uint8_t>(end + child.length);
        dir_offset_[depth_] = 0;
    } else if (!display) {
        if (child.info.bytes > std::numeric_limits<std::uint64_t>::max() - total_)
            return fail(Card::Error::too_large, "Suma de bytes fuera de rango");
        total_ += child.info.bytes;
    }
    return display ? Step::row : Step::pending;
}

ShellTools::Step ShellTools::text_step(Card card, Row &line) noexcept {
    using Item = Reader::Item;
    if (kind_ == Kind::sort && started_) {
        if (next_ == kept_) return finish();
        line = scratch_.sorted[next_++];
        return Step::row;
    }
    if (kind_ == Kind::diff && next_) {
        const auto &r = next_ == 1 ? first_ : second_;
        put(line, (next_ == 1 ? a_eof_ : b_eof_) ? "[EOF]" : r.line.data());
        if (++next_ == 3) {
            next_ = 0;
            first_.take();
            second_.take();
            a_ready_ = b_ready_ = false;
        }
        return Step::row;
    }
    if (!a_ready_) {
        const auto item = first_.next(card, error_, limit_);
        if (item == Item::failed) return fail(error_, limit_);
        if (item == Item::pending) return Step::pending;
        a_eof_ = item == Item::end;
        a_ready_ = true;
    }
    if (kind_ == Kind::diff) {
        if (!b_ready_) {
            const auto item = second_.next(card, error_, limit_);
            if (item == Item::failed) return fail(error_, limit_);
            if (item == Item::pending) return Step::pending;
            b_eof_ = item == Item::end;
            b_ready_ = true;
        }
        if (a_eof_ && b_eof_) {
            if (started_) return finish();
            started_ = true;
            put(line, differed_ ? "Fin: archivos distintos" : "Archivos iguales");
            return Step::row;
        }
        if (a_eof_ != b_eof_ || first_.terminated != second_.terminated ||
            std::string_view(first_.line.data()) != second_.line.data()) {
            differed_ = true;
            next_ = 1;
            const auto state = [](const Reader &r, bool eof) { return eof ? "EOF" : r.terminated ? "NL" : "sin NL"; };
            std::snprintf(line.data(), line.size(), "L%u A:%s B:%s", static_cast<unsigned>(std::max(first_.lines, second_.lines)),
                          state(first_, a_eof_), state(second_, b_eof_));
            return Step::row;
        }
        second_.take();
        b_ready_ = false;
    } else if (a_eof_) {
        if (kind_ == Kind::sort) {
            std::sort(scratch_.sorted.begin(), scratch_.sorted.begin() + kept_,
                      [](const Row &a, const Row &b) { return std::string_view(a.data()) < b.data(); });
            started_ = true;
            return Step::pending;
        }
        return finish();
    } else if (kind_ == Kind::sort) {
        if (kept_ == sort_limit) return fail(Card::Error::too_large, "Limite: 32 lineas para ordenar");
        scratch_.sorted[kept_++] = first_.line;
    } else if (!previous_ || std::string_view(first_.line.data()) != scratch_.sorted[0].data()) {
        previous_ = true;
        line = scratch_.sorted[0] = first_.line;
        first_.take();
        a_ready_ = false;
        return Step::row;
    }
    first_.take();
    a_ready_ = false;
    return Step::pending;
}

void ShellTools::cancel() noexcept {
    if (integrity_active()) scratch_.integrity.cancel();
    kind_ = Kind::none;
}

ShellTools::Step ShellTools::integrity_step(Card card, Row &line) noexcept {
    switch (scratch_.integrity.step(card,line)) {
    case IntegrityJob::Step::pending: return Step::pending;
    case IntegrityJob::Step::row: return Step::row;
    case IntegrityJob::Step::end: return finish();
    case IntegrityJob::Step::failed:
        return fail(scratch_.integrity.error(),scratch_.integrity.detail());
    }
    return finish();
}
ShellTools::Step ShellTools::step(Card card, Row &line) noexcept {
    line[0] = 0;
    if (!active()) return Step::end;
    if (integrity_active()) return integrity_step(card,line);
    if (kind_ == Kind::tree || kind_ == Kind::du) return tree_step(card, line);
    if (kind_ != Kind::checksum) return text_step(card, line);
    if (first_.offset == first_.size) {
        if (started_) return finish();
        started_ = true;
        std::snprintf(line.data(), line.size(), "CRC32: %08lx",
                      static_cast<unsigned long>(checksum_ ^ 0xffffffffu));
        return Step::row;
    }
    if (!first_.refill(card, error_)) return fail(error_);
    for (unsigned i = 0; i < first_.end; ++i) {
        checksum_ ^= static_cast<unsigned char>(first_.block[i]);
        for (int bit = 0; bit < 8; ++bit)
            checksum_ = (checksum_ >> 1) ^ (0xedb88320u & (0u - (checksum_ & 1u)));
    }
    return Step::pending;
}

} // namespace basalt
