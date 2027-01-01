#pragma once

#include "basalt/card.hpp"
#include "peripheral_recovery.hpp"

#include "driver/spi_common.h"
#include "sdmmc_cmd.h"

namespace basalt::device {

class SdCard final : public Card::Provider {
  public:
    SdCard() = default;
    SdCard(const SdCard &) = delete;
    SdCard &operator=(const SdCard &) = delete;
    ~SdCard() { unmount(); }

    // SdCard owns SPI2. The display uses SPI3.
    esp_err_t mount() noexcept;
    void unmount() noexcept;
    bool io_fault() const noexcept { return io_fault_; }
    bool quiescent() const noexcept { return !lease_.pending(); }
    bool mounted() const noexcept override { return lease_.ready(); }
    Card::Error stat(const char *, Card::Info &) const noexcept override;
    Card::Error list(const char *, Card::Visit, void *) const noexcept override;
    Card::Error read(const char *, std::uint64_t, char *, std::size_t,
                     std::size_t &) const noexcept override;
    Card::Error space(Card::Space &) const noexcept override;
    Card::StorageState storage_state() const noexcept override;
    Card::Error eject() noexcept override;
    Card::Error reconnect() noexcept override;
    std::uint32_t control_revision() const noexcept { return control_revision_; }

  private:
    Card::Error track(Card::Error result) const noexcept {
        if (result == Card::Error::io) io_fault_ = true;
        return result;
    }
    PeripheralLease lease_;
    std::uint32_t control_revision_ = 0;
    bool ejected_ = false;
    mutable bool io_fault_ = false;
    sdmmc_card_t *card_ = nullptr;
};

} // namespace basalt::device
