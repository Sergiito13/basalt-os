#pragma once

#include "basalt/card.hpp"
#include "basalt/sha256.hpp"

namespace basalt {

// One local read-only file and optional strict, operator-supplied reference.
// Every step does at most one Card read or metadata validation.
class IntegrityJob {
  public:
    enum class Mode : std::uint8_t { unknown, simulated, device };
    enum class Step : std::uint8_t { pending, row, end, failed };
    using Row = std::array<char, 35>;
    static constexpr std::size_t block_size = 128;
    static constexpr std::uint32_t file_limit = 1024 * 1024;
    static constexpr std::uint32_t read_limit = file_limit / block_size + 128;
    static constexpr std::size_t reference_limit = 64 + 2 + Card::name_limit + 2;

    Card::Error begin(Card, const Card::Path &, std::string_view file,
                      std::string_view reference, Mode) noexcept;
    Step step(Card, Row &) noexcept;
    void cancel() noexcept;
    Card::Error error() const noexcept { return error_; }
    const char *detail() const noexcept { return detail_; }

  private:
    enum class Phase : std::uint8_t { idle, reference, check_reference, content, check_content, output };
    Card::Error start_error(Card::Error error, const char *detail = nullptr) noexcept {
        error_ = error; detail_ = detail; return error;
    }
    Step fail(Card::Error error, const char *detail = nullptr) noexcept;
    Step read_reference(Card) noexcept;
    Step read_content(Card) noexcept;
    Step check_reference(Card) noexcept;
    Step check_content(Card) noexcept;
    Step output(Row &) noexcept;
    bool read(Card, const Card::Path &, std::uint32_t offset,
              char *, std::size_t capacity, std::size_t &got) noexcept;

    Sha256 sha_{};
    Sha256::Digest expected_{}, actual_{};
    Card::Path file_{}, reference_path_{};
    std::array<char, block_size> block_{};
    std::array<char, reference_limit> reference_{};
    std::uint32_t size_ = 0, offset_ = 0, reference_size_ = 0, reference_offset_ = 0, reads_ = 0;
    unsigned output_row_ = 0;
    Phase phase_ = Phase::idle;
    Mode mode_ = Mode::unknown;
    Card::Error error_ = Card::Error::none;
    const char *detail_ = nullptr;
    bool has_reference_ = false, matches_ = false;
};

} // namespace basalt
