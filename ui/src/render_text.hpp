#pragma once

#include "render_internal.hpp"

namespace basalt::render_detail {

struct TerminalColors {
    Color prompt, text_color, result, failure, art;
    bool original_error, original_text;
};

TerminalColors terminal_colors(const Row &, const Appearance &) noexcept;

inline auto text_keys(const Row &row, const TerminalColors &colors) noexcept {
    return [&row, prompt = colors.prompt, ink = colors.text_color](int x, const char *cap,
                                                                   const char *label) {
        key_hint(row, x, cap, label, prompt, ink);
    };
}

constexpr const char *back_key(bool physical) noexcept { return physical ? "Fn+`" : "ESC"; }

void teide_welcome(const Row &, const UiState &) noexcept;
void peren_welcome(const Row &, TerminalColors) noexcept;

} // namespace basalt::render_detail
