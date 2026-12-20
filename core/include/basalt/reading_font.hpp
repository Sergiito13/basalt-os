#pragma once

#include <cstdint>

namespace basalt {

// Keep the six-pixel character advance at both sizes so paths, commands and
// fixed-width output fit the 240-pixel display without losing columns.
enum class ReadingFont : std::uint8_t { compact, large, count };
constexpr int reading_height(ReadingFont font) noexcept {
    return font == ReadingFont::large ? 10 : 7;
}

} // namespace basalt
