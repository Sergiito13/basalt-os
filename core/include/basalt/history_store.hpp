#pragma once

#include <array>
#include <cstdint>

namespace basalt {

// A provider stores one fixed-size record. No command strings, PINs or paths.
class HistoryStore {
  public:
    static constexpr unsigned slots = 16, bytes = 5 + slots + 4;
    using Record = std::array<std::uint8_t, bytes>;
    enum class Read { missing, ready, invalid, io };

    virtual Read read(Record &) noexcept = 0;
    virtual bool write(const Record &) noexcept = 0;
    virtual bool erase() noexcept = 0;

  protected:
    ~HistoryStore() = default;
};

} // namespace basalt
