#pragma once

#include "basalt/card.hpp"
#include "basalt/sd_capability.hpp"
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
    bool safe_write_supported() const noexcept override { return true; }
    bool safe_write_armed(Card::WriteScope scope = Card::WriteScope::any) const noexcept override;
    Card::Error arm_safe_write(Card::WriteScope) noexcept override;
    void disarm_safe_write() noexcept override { permit_.revoke(); }
    Card::Error bind_safe_write(Card::WriteScope, const Card::Path &) noexcept override;
    Card::Error mutate(Card::Write, const char *, const char *) noexcept override;
    Card::Error save_new_text(Card::CopyKind, std::string_view, Card::CopyNumber &) noexcept override;
    std::uint32_t control_revision() const noexcept { return control_revision_; }
    void begin_batch() noexcept;

  private:
    Card::Error track(Card::Error result) const noexcept {
        if (result == Card::Error::io || result == Card::Error::write_io) {
            io_fault_ = true; permit_.revoke();
        }
        return result;
    }
    Card::Error consume_write(Card::WriteScope, const char *path=nullptr) noexcept;
    bool healthy() const noexcept;
    bool within_write_budget() const noexcept;
    Card::Error create_verified(const char *, std::string_view) noexcept;
    Card::Error rename_new(const char *, const char *) noexcept;
    struct WriteIo {
        SdCard &owner;
        Card::Error stat(const char *p, Card::Info &i) const noexcept { return owner.within_write_budget() ? owner.stat(p,i) : Card::Error::write_io; }
        Card::Error create_verified(const char *p, std::string_view s) noexcept { return owner.create_verified(p,s); }
        Card::Error rename_new(const char *from, const char *to) noexcept { return owner.rename_new(from,to); }
    };
    PeripheralLease lease_;
    std::uint32_t control_revision_ = 0;
    bool ejected_ = false;
    mutable SdWritePermit permit_;
    mutable SdBatchBudget batch_;
    std::uint32_t generation_ = 0, write_generation_ = 0;
    std::uint64_t write_started_ = 0;
    mutable bool io_fault_ = false;
    sdmmc_card_t *card_ = nullptr;
};

} // namespace basalt::device
