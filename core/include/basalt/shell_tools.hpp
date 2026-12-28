#pragma once

#include "basalt/card.hpp"
#include "basalt/integrity.hpp"

namespace basalt {

// A screen-independent iterator. One call reads at most two blocks, walks at
// most one directory entry, or advances a bounded sort. No heap/files for scratch.
class ShellTools {
  public:
    enum class Kind { none, tree, du, sort, uniq, diff, checksum, integrity };
    enum class Step { pending, row, end, failed };
    using Row = std::array<char, 35>;
    static constexpr unsigned depth_limit = 4, entry_limit = 128, sort_limit = 32;
    static constexpr unsigned line_limit = 128, block_size = 128;
    static constexpr std::uint32_t file_limit = 64 * 1024;
    Card::Error begin(Kind, Card, const Card::Path &, std::string_view, std::string_view,
                      IntegrityJob::Mode = IntegrityJob::Mode::unknown) noexcept;
    Step step(Card, Row &) noexcept;
    void cancel() noexcept;
    bool active() const noexcept { return kind_ != Kind::none; }
    bool integrity_active() const noexcept { return kind_ == Kind::integrity; }
    Card::Error error() const noexcept { return error_; }
    const char *limit_error() const noexcept { return limit_; }

  private:
    struct Reader {
        Card::Path path{};
        std::uint32_t size = 0, offset = 0, lines = 0;
        std::uint8_t begin = 0, end = 0, length = 0;
        bool terminated = false;
        std::array<char, block_size> block{};
        Row line{};
        enum class Item { pending, line, end, failed };
        Item next(Card, Card::Error &, const char *&) noexcept;
        bool refill(Card, Card::Error &) noexcept;
        void take() noexcept { length = 0; terminated = false; line[0] = 0; }
    };
    Step tree_step(Card, Row &) noexcept;
    Step text_step(Card, Row &) noexcept;
    Step integrity_step(Card, Row &) noexcept;
    Step fail(Card::Error error, const char *limit = nullptr) noexcept {
        error_ = error; limit_ = limit; cancel(); return Step::failed;
    }
    Step finish() noexcept { cancel(); return Step::end; }
    Kind kind_ = Kind::none;
    Card::Error error_ = Card::Error::none;
    const char *limit_ = nullptr;
    Reader first_{}, second_{};
    std::array<std::uint8_t, depth_limit + 1> dir_offset_{}, dir_length_{};
    unsigned depth_ = 0, nodes_ = 0;
    std::uint64_t total_ = 0;
    std::uint32_t checksum_ = 0;
    // Mutually exclusive utility owners share the existing sort reservation.
    using SortRows = std::array<Row, sort_limit>;
    static_assert(sizeof(IntegrityJob) <= sizeof(SortRows));
    union Scratch {
        SortRows sorted;
        IntegrityJob integrity;
        constexpr Scratch() noexcept : sorted{} {}
    } scratch_{};
    unsigned kept_ = 0, next_ = 0;
    bool started_ = false, previous_ = false, a_ready_ = false, b_ready_ = false;
    bool a_eof_ = false, b_eof_ = false, differed_ = false;
};

enum class CalcError { none, syntax, overflow, zero, too_deep };
CalcError calculate(std::string_view, std::int64_t &) noexcept;

} // namespace basalt
