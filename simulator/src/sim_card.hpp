#pragma once

#include "basalt/card.hpp"

namespace basalt::preview {

// Bounded, in-memory demo volume. No host paths and no persistence outside this process.
class SimCard final : public Card::Provider {
  public:
    static constexpr std::size_t slots = 24, file_limit = Card::editor_limit;
    explicit SimCard(std::uint64_t quota = 8 * 1024) noexcept;
    bool mounted() const noexcept override { return present_ && !ejected_ && !cleanup_pending_; }
    bool present() const noexcept { return present_; }
    void set_present(bool present) noexcept { present_ = present; }
    Card::StorageState storage_state() const noexcept override {
        return cleanup_pending_ ? Card::StorageState::cleanup_pending :
            ejected_ ? Card::StorageState::ejected : mounted() ? Card::StorageState::mounted : Card::StorageState::unavailable;
    }
    Card::Error eject() noexcept override {
        if (cleanup_fault_) { cleanup_pending_ = true; return Card::Error::io; }
        cleanup_pending_ = false; ejected_ = true; return Card::Error::none;
    }
    Card::Error reconnect() noexcept override {
        if (cleanup_pending_) return Card::Error::io;
        ejected_ = false; return mounted() ? Card::Error::none : Card::Error::missing;
    }
    // Opt-in lab settings; normal simulation defaults and actual files are unchanged.
    void set_capacity(std::uint64_t quota) noexcept { quota_ = quota; }
    void set_read_fault(bool fault) noexcept { read_fault_ = fault; }
    void set_metadata_fault(bool fault) noexcept { metadata_fault_ = fault; }
    void set_cleanup_fault(bool fault) noexcept { cleanup_fault_ = fault; }
    bool read_fault() const noexcept { return read_fault_; }
    bool metadata_fault() const noexcept { return metadata_fault_; }
    bool cleanup_fault() const noexcept { return cleanup_fault_; }
    void set_write_protected(bool locked) noexcept { locked_ = locked; }
    void set_write_fault(bool fault) noexcept { fault_ = fault; }

    Card::Error stat(const char *, Card::Info &) const noexcept override;
    Card::Error list(const char *, Card::Visit, void *) const noexcept override;
    Card::Error read(const char *, std::uint64_t, char *, std::size_t, std::size_t &) const noexcept override;
    Card::Error space(Card::Space &) const noexcept override;
    Card::Error mutate(Card::Write, const char *, const char *) noexcept override;
    Card::Error append_note(std::string_view) noexcept override;
    bool writable_editor() const noexcept override { return true; }
    Card::Error replace_text(const char *, std::string_view) noexcept override;

  private:
    struct Entry {
        Card::Path path{};
        std::array<char, file_limit> data{};
        std::size_t size = 0;
        bool directory = false;
    };

    std::size_t find(std::string_view) const noexcept;
    std::size_t empty_slot() const noexcept;
    std::uint64_t used() const noexcept;
    void seed(const Card &, const Card::Path &) noexcept;
    std::array<Entry, slots> entries_{};
    std::uint64_t quota_;
    bool present_ = true, ejected_ = false, locked_ = false, fault_ = false;
    bool read_fault_ = false, metadata_fault_ = false, cleanup_fault_ = false, cleanup_pending_ = false;
};

} // namespace basalt::preview
