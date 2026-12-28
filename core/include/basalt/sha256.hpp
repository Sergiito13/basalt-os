#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace basalt {

// Portable SHA-256 for bounded streaming integrity checks. No allocation,
// provider access, authentication or key material. finish() consumes state.
class Sha256 {
  public:
    using Digest = std::array<std::uint8_t, 32>;
    void update(const char *data, std::size_t count) noexcept;
    Digest finish() noexcept;
    void reset() noexcept { *this = Sha256{}; }

  private:
    void compress() noexcept;
    std::array<std::uint32_t, 8> hash_{{
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    }};
    std::array<std::uint8_t, 64> block_{};
    std::uint64_t total_ = 0;
    std::size_t used_ = 0;
};

} // namespace basalt
