#pragma once

#include "basalt/card.hpp"

namespace basalt::card_preview {

// Callers handle CR/LF and wrapping. Zero signals a binary control byte.
// Preview columns represent bytes, unlike the UTF-8 viewer and editor.
constexpr char cell(unsigned char byte) noexcept {
    if (byte == '\t')
        return ' ';
    if (byte < 32)
        return 0;
    return byte < 127 ? static_cast<char>(byte) : '?';
}

// Only for bounded windows already known to fit the file. A stalled read is an error.
inline Card::Error read_exact(const Card &card, const Card::Path &path, std::uint64_t offset,
                              char *out, std::size_t amount) noexcept {
    for (std::size_t read = 0; read < amount;) {
        std::size_t got = 0;
        const auto error = card.read_block(path, offset + read, out + read, amount - read, got);
        if (error != Card::Error::none)
            return error;
        if (!got || got > amount - read)
            return Card::Error::io;
        read += got;
    }
    return Card::Error::none;
}

} // namespace basalt::card_preview
