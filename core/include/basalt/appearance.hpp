#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace basalt {

enum class Theme : std::uint8_t { basalto, teide, aliseo, laurisilva, tajinaste, ceniza };
enum class Tone : std::uint8_t { prompt, text, result, error, art };
enum class WelcomeChoice : std::uint8_t { initial, teide, peren };
inline constexpr std::string_view theme_names[] = {"basalto", "teide", "aliseo", "laurisilva", "tajinaste", "ceniza"};
inline constexpr std::string_view tone_names[] = {"prompt", "texto", "resultado", "error", "ascii"};

struct Appearance {
    static constexpr std::uint8_t inherit = 255;
    Theme theme = Theme::basalto;
    WelcomeChoice welcome = WelcomeChoice::initial;
    std::array<std::uint8_t, 5> roles{inherit, inherit, inherit, inherit, inherit};
    constexpr unsigned source(Tone role) const noexcept {
        const auto i = static_cast<unsigned>(role);
        return roles[i] == inherit ? static_cast<unsigned>(theme) : roles[i];
    }
};

inline constexpr std::uint32_t theme_colors[6][5]{
    // Prompt, input, results, errors, welcome artwork, all over basalt black.
    {0xff8500, 0xffffff, 0xffffff, 0xff8500, 0xef8b32},
    {0xff775d, 0xfff0e2, 0xffbfac, 0xffada0, 0xff7954},
    {0x70c9ff, 0xe9f9ff, 0xa2e4ff, 0xffa4aa, 0x7bcfff},
    {0x80e0a1, 0xedfff0, 0xacf3b1, 0xffa68b, 0x71d99c},
    {0xdba3ff, 0xfcf1ff, 0xeacaff, 0xffa6ca, 0xc98bff},
    {0xd4d4d4, 0xffffff, 0xe1e1e1, 0xf1f1f1, 0xc4c4c4}
};

constexpr std::uint32_t tone_rgb(const Appearance &appearance, Tone tone) noexcept {
    return theme_colors[appearance.source(tone)][static_cast<unsigned>(tone)];
}

// The device-wide accent is independent of terminal palettes and warning colors.
inline constexpr std::uint32_t system_accent_colors[] = {0xff8500, 0x9beaff, 0x39ff14, 0xffde00};
inline constexpr const char *system_accent_names[] = {"Basalto", "Hielo", "Hacker", "Voltio"};
inline constexpr int system_accent_count = sizeof(system_accent_colors) / sizeof(*system_accent_colors);
static_assert(system_accent_count == sizeof(system_accent_names) / sizeof(*system_accent_names));
constexpr std::uint32_t system_accent_rgb(int index) noexcept {
    return system_accent_colors[index >= 0 && index < system_accent_count ? index : 0];
}

class ThemeStore {
  public:
    static constexpr unsigned bytes = 25; // Compatible with the existing bounded file transport.
    using Record = std::array<std::uint8_t, bytes>;
    enum class Read { missing, ready, invalid, io };
    virtual Read read(Record &) noexcept = 0;
    virtual bool write(const Record &) noexcept = 0;
    virtual bool erase() noexcept = 0;
    static Record encode(const Appearance &) noexcept;
    static bool decode(const Record &, Appearance &) noexcept;
  protected:
    ~ThemeStore() = default;
};

} // namespace basalt
