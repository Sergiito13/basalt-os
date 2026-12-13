#include "basalt/pixel_ui.hpp"

#include <array>
#include <fstream>
#include <iostream>

int main(int argc, char **argv) {
    using namespace basalt;
    if (argc != 2) {
        return 1;
    }
    constexpr int palette_size = 16 * 2;
    constexpr int row_size = screen_width / 2;
    std::array<unsigned char, palette_size + row_size * screen_height> asset{};
    std::ifstream input(argv[1], std::ios::binary);
    if (!input.read(reinterpret_cast<char *>(asset.data()), asset.size()) ||
        input.peek() != std::char_traits<char>::eof()) {
        std::cerr << "Unexpected packed asset size\n";
        return 1;
    }
    UiState state;
    constexpr std::uint16_t sentinel = 0x1234;
    std::array<std::uint16_t, screen_width + 2> row{};
    row.fill(sentinel);
    for (int y : {-1, screen_height}) {
        render_row(state, y, row.data() + 1);
    }
    for (auto pixel : row) {
        if (pixel != sentinel) {
            return 1;
        }
    }
    for (int y : {0, 20, 77, screen_height - 1}) {
        render_row(state, y, row.data() + 1);
        if (row.front() != sentinel || row.back() != sentinel) {
            return 1;
        }
        for (int x = 0; x < screen_width; ++x) {
            const unsigned packed = asset[palette_size + y * row_size + x / 2];
            const unsigned palette = (x % 2 ? packed & 15 : packed >> 4) * 2;
            const auto expected = asset[palette] | (asset[palette + 1] << 8);
            if (row[x + 1] != expected) {
                std::cerr << "Packed wallpaper mismatch at " << x << ", " << y << '\n';
                return 1;
            }
        }
    }
    return 0;
}
