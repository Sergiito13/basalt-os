#pragma once

#include "basalt/card.hpp"

#include "driver/spi_common.h"
#include "sdmmc_cmd.h"

namespace basalt::device {

class SdCard final : public Card::Provider {
  public:
    SdCard() = default;
    SdCard(const SdCard &) = delete;
    SdCard &operator=(const SdCard &) = delete;
    ~SdCard() { unmount(); }

    // The smoke target owns SPI2. Do not initialize a second owner on the same host.
    esp_err_t mount() noexcept;
    void unmount() noexcept;
    bool mounted() const noexcept override { return card_ != nullptr; }
    Card::Error stat(const char *, Card::Info &) const noexcept override;
    Card::Error list(const char *, Card::Visit, void *) const noexcept override;
    Card::Error read(const char *, std::uint64_t, char *, std::size_t,
                     std::size_t &) const noexcept override;
    Card::Error space(Card::Space &) const noexcept override;

  private:
    sdmmc_card_t *card_ = nullptr;
};

} // namespace basalt::device
