#include "basalt/sha256.hpp"

#include <algorithm>
#include <cstring>

namespace basalt {
namespace {
// FIPS 180-4, SHA-256 initial constants and round functions.
constexpr std::array<std::uint32_t, 64> rounds{{
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
}};
constexpr std::uint32_t rotr(std::uint32_t x, unsigned n) noexcept { return (x >> n) | (x << (32 - n)); }
constexpr std::uint32_t sigma0(std::uint32_t x) noexcept { return rotr(x,7) ^ rotr(x,18) ^ (x >> 3); }
constexpr std::uint32_t sigma1(std::uint32_t x) noexcept { return rotr(x,17) ^ rotr(x,19) ^ (x >> 10); }
constexpr std::uint32_t sum0(std::uint32_t x) noexcept { return rotr(x,2) ^ rotr(x,13) ^ rotr(x,22); }
constexpr std::uint32_t sum1(std::uint32_t x) noexcept { return rotr(x,6) ^ rotr(x,11) ^ rotr(x,25); }
} // namespace

void Sha256::compress() noexcept {
    // Rolling 16 words instead of a 64-word stack schedule.
    std::array<std::uint32_t, 16> w{};
    for (unsigned i = 0; i < w.size(); ++i)
        for (unsigned j = 0; j < 4; ++j) w[i] = (w[i] << 8) | block_[4*i+j];
    auto a=hash_[0], b=hash_[1], c=hash_[2], d=hash_[3];
    auto e=hash_[4], f=hash_[5], g=hash_[6], h=hash_[7];
    for (unsigned i = 0; i < rounds.size(); ++i) {
        const auto j = i & 15u;
        if (i >= 16) w[j] += sigma0(w[(i+1)&15u]) + w[(i+9)&15u] + sigma1(w[(i+14)&15u]);
        const auto choice = (e & f) ^ (~e & g);
        const auto majority = (a & b) ^ (a & c) ^ (b & c);
        const auto t1 = h + sum1(e) + choice + rounds[i] + w[j];
        const auto t2 = sum0(a) + majority;
        h=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    hash_[0]+=a; hash_[1]+=b; hash_[2]+=c; hash_[3]+=d;
    hash_[4]+=e; hash_[5]+=f; hash_[6]+=g; hash_[7]+=h;
}

void Sha256::update(const char *data, std::size_t count) noexcept {
    total_ += count;
    while (count) {
        const auto take = std::min(count, block_.size()-used_);
        std::memcpy(block_.data()+used_,data,take);
        used_ += take;
        data += take;
        count -= take;
        if (used_ == block_.size()) { compress(); used_ = 0; }
    }
}

Sha256::Digest Sha256::finish() noexcept {
    const std::uint64_t bits = total_ * 8;
    block_[used_++] = 0x80;
    if (used_ > 56) {
        std::fill(block_.begin()+used_,block_.end(),0);
        compress();
        used_ = 0;
    }
    std::fill(block_.begin()+used_,block_.begin()+56,0);
    for (unsigned i = 0; i < 8; ++i) block_[63-i] = static_cast<std::uint8_t>(bits >> (i*8));
    compress();
    Digest result{};
    for (unsigned i = 0; i < hash_.size(); ++i)
        for (unsigned j = 0; j < 4; ++j)
            result[4*i+j] = static_cast<std::uint8_t>(hash_[i] >> (24-8*j));
    reset();
    return result;
}

} // namespace basalt
