#pragma once

#include <cstddef>
#include <string_view>

namespace basalt::utf8 {

struct Character { char32_t value = 0; unsigned bytes = 0; };

inline Character decode(std::string_view s) noexcept {
    if (s.empty()) return {};
    const auto first = static_cast<unsigned char>(s[0]);
    if (first < 0x80) return {first, 1};
    if (first < 0xc2 || first > 0xf4) return {};
    const unsigned n = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
    if (s.size() < n) return {};
    char32_t value = first & (0x7f >> n);
    for (unsigned i = 1; i < n; ++i) {
        const auto next = static_cast<unsigned char>(s[i]);
        if ((next & 0xc0) != 0x80) return {};
        value = (value << 6) | (next & 63);
    }
    const char32_t min = n == 2 ? 0x80 : n == 3 ? 0x800 : 0x10000;
    if (value < min || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) return {};
    return {value, n};
}

inline bool printable(char32_t cp) noexcept {
    return cp >= 32 && !(cp >= 127 && cp <= 159) &&
           !(cp >= 0xd800 && cp <= 0xdfff) && cp <= 0x10ffff;
}

inline bool text(std::string_view s, bool crlf = false) noexcept {
    while (!s.empty()) {
        const auto cp = decode(s);
        if (!cp.bytes) return false;
        if (!printable(cp.value) && cp.value != '\t' && cp.value != '\n' &&
            !(cp.value == '\r' && crlf && s.size() >= 2 && s[1] == '\n')) return false;
        s.remove_prefix(cp.bytes);
    }
    return true;
}

inline unsigned encode(char32_t cp, char (&out)[4]) noexcept {
    if (!printable(cp) && cp != '\n' && cp != '\t') return 0;
    if (cp < 0x80) { out[0] = static_cast<char>(cp); return 1; }
    const unsigned n = cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
    for (unsigned i = n - 1; i != 0; --i) {
        out[i] = static_cast<char>(0x80 | (cp & 63));
        cp >>= 6;
    }
    out[0] = static_cast<char>((0xff << (8 - n)) | cp);
    return n;
}

} // namespace basalt::utf8
