#include "basalt/integrity.hpp"

#include <algorithm>
#include <cstring>

namespace basalt {
namespace {
constexpr int hex(char ch) noexcept {
    return ch >= '0' && ch <= '9' ? ch-'0' :
           ch >= 'a' && ch <= 'f' ? ch-'a'+10 :
           ch >= 'A' && ch <= 'F' ? ch-'A'+10 : -1;
}

bool parse_reference(std::string_view text, std::string_view filename, Sha256::Digest &out) noexcept {
    if (!text.empty() && text.back() == '\n') {
        text.remove_suffix(1);
        if (!text.empty() && text.back() == '\r') text.remove_suffix(1);
    }
    if (text.size() < 64) return false;
    const auto suffix = text.substr(64);
    if (!suffix.empty() && (suffix.size() < 3 || suffix[0] != ' ' ||
        (suffix[1] != ' ' && suffix[1] != '*') || suffix.substr(2) != filename)) return false;
    for (unsigned i = 0; i < out.size(); ++i) {
        const auto high = hex(text[i*2]), low = hex(text[i*2+1]);
        if (high < 0 || low < 0) return false;
        out[i] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return true;
}

Card::Error unchanged(Card card, const Card::Path &path, std::uint32_t size) noexcept {
    Card::Path checked{};
    Card::Info info{};
    const auto error = card.locate(Card::Path{'/'},path.data(),checked,info);
    if (error != Card::Error::none) return error;
    return !info.directory && info.bytes == size && checked == path ? Card::Error::none : Card::Error::invalid;
}

void put(IntegrityJob::Row &row, std::string_view text) noexcept {
    row.fill(0);
    text.copy(row.data(), row.size()-1);
}

void hex_half(IntegrityJob::Row &row, const Sha256::Digest &digest, unsigned start) noexcept {
    constexpr char alphabet[] = "0123456789abcdef";
    row.fill(0);
    for (unsigned i=0; i<16; ++i) {
        row[i*2] = alphabet[digest[start+i] >> 4];
        row[i*2+1] = alphabet[digest[start+i] & 15u];
    }
}
} // namespace

void IntegrityJob::cancel() noexcept {
    // Drop all transient reading state; no result survives a cancelled job.
    sha_.reset();
    expected_.fill(0); actual_.fill(0);
    file_.fill(0); reference_path_.fill(0);
    block_.fill(0); reference_.fill(0);
    size_ = offset_ = reference_size_ = reference_offset_ = reads_ = 0;
    output_row_ = 0;
    phase_ = Phase::idle;
    has_reference_ = matches_ = false;
}

Card::Error IntegrityJob::begin(Card card, const Card::Path &cwd, std::string_view file,
                                std::string_view reference, Mode mode) noexcept {
    cancel();
    error_ = Card::Error::none;
    detail_ = nullptr;
    mode_ = mode;
    Card::Info info{};
    const auto target = card.locate(cwd,file,file_,info);
    if (target != Card::Error::none) return start_error(target);
    if (info.directory) return start_error(Card::Error::is_directory);
    if (info.bytes > file_limit) return start_error(Card::Error::too_large,"Limite SHA-256: 1 MiB");
    size_ = static_cast<std::uint32_t>(info.bytes);
    if (!reference.empty()) {
        const auto ref = card.locate(cwd,reference,reference_path_,info);
        if (ref != Card::Error::none && ref != Card::Error::absent)
            return start_error(ref,"Referencia no disponible");
        if (ref == Card::Error::none) {
            if (info.directory || reference_path_ == file_ || info.bytes < 64 || info.bytes > reference_limit)
                return start_error(Card::Error::invalid,"Referencia SHA-256 invalida");
            reference_size_ = static_cast<std::uint32_t>(info.bytes);
            has_reference_ = true;
        }
    }
    phase_ = has_reference_ ? Phase::reference : Phase::content;
    return Card::Error::none;
}

IntegrityJob::Step IntegrityJob::fail(Card::Error error, const char *detail) noexcept {
    cancel();
    error_ = error;
    detail_ = detail;
    return Step::failed;
}

bool IntegrityJob::read(Card card, const Card::Path &path, std::uint32_t offset,
                        char *out, std::size_t capacity, std::size_t &got) noexcept {
    if (reads_ >= read_limit) {
        start_error(Card::Error::too_large,"Limite de lecturas SHA-256");
        return false;
    }
    ++reads_;
    error_ = card.read_block(path,offset,out,capacity,got);
    if (error_ == Card::Error::none && !got) error_ = Card::Error::io;
    return error_ == Card::Error::none;
}

IntegrityJob::Step IntegrityJob::read_reference(Card card) noexcept {
    std::size_t got = 0;
    if (!read(card,reference_path_,reference_offset_,reference_.data()+reference_offset_,
              reference_size_-reference_offset_,got)) return fail(error_,detail_);
    reference_offset_ += static_cast<std::uint32_t>(got);
    if (reference_offset_ != reference_size_) return Step::pending;
    const std::string_view path(file_.data());
    if (!parse_reference({reference_.data(),reference_size_},path.substr(path.rfind('/')+1),expected_))
        return fail(Card::Error::invalid,"Referencia SHA-256 invalida");
    reference_.fill(0);
    phase_ = Phase::check_reference;
    return Step::pending;
}

IntegrityJob::Step IntegrityJob::check_reference(Card card) noexcept {
    const auto error = unchanged(card,reference_path_,reference_size_);
    if (error != Card::Error::none) return fail(error,"Referencia cambio o fallo");
    phase_ = Phase::content;
    return Step::pending;
}

IntegrityJob::Step IntegrityJob::read_content(Card card) noexcept {
    if (offset_ == size_) { phase_ = Phase::check_content; return Step::pending; }
    std::size_t got = 0;
    if (!read(card,file_,offset_,block_.data(),std::min<std::size_t>(block_size,size_-offset_),got))
        return fail(error_,detail_);
    sha_.update(block_.data(),got);
    block_.fill(0);
    offset_ += static_cast<std::uint32_t>(got);
    return Step::pending;
}

IntegrityJob::Step IntegrityJob::check_content(Card card) noexcept {
    const auto error = unchanged(card,file_,size_);
    if (error != Card::Error::none) return fail(error,"Archivo cambio o fallo");
    actual_ = sha_.finish();
    matches_ = has_reference_ && actual_ == expected_;
    phase_ = Phase::output;
    return Step::pending;
}

IntegrityJob::Step IntegrityJob::output(Row &row) noexcept {
    switch (output_row_++) {
    case 0:
        put(row,mode_ == Mode::simulated ? "SHA-256 calculado | SIM" :
            mode_ == Mode::device ? "SHA-256 calculado | ADV" : "SHA-256 calculado | N/D");
        return Step::row;
    case 1: hex_half(row,actual_,0); return Step::row;
    case 2: hex_half(row,actual_,16); return Step::row;
    case 3:
        put(row,!has_reference_ ? "Referencia ausente: sin comparar" :
            matches_ ? "Coincide con referencia" : "NO coincide referencia");
        return Step::row;
    case 4: put(row,"No verifica autenticidad"); return Step::row;
    default: cancel(); return Step::end;
    }
}

IntegrityJob::Step IntegrityJob::step(Card card, Row &row) noexcept {
    row.fill(0);
    if (phase_ == Phase::idle) return Step::end;
    if (!card.mounted()) return fail(Card::Error::missing);
    switch (phase_) {
    case Phase::reference: return read_reference(card);
    case Phase::check_reference: return check_reference(card);
    case Phase::content: return read_content(card);
    case Phase::check_content: return check_content(card);
    case Phase::output: return output(row);
    case Phase::idle: return Step::end;
    }
    return Step::end;
}

} // namespace basalt
