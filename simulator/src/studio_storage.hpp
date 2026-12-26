#pragma once

#include "preview_state.hpp"
#include "sim_card.hpp"

namespace basalt::preview {

// Fixed, opt-in host transport. All faults and capacity belong to the RAM card.
// The metadata is an observation of the real StorageManager, not a second model.
class StudioStorage {
public:
    static constexpr std::size_t trailer_bytes = 20;
    static constexpr bool is_command(int code) noexcept { return code >= 148 && code <= 158; }

    void command(int code, SimCard &card, LockFlow &flow) noexcept {
        constexpr std::uint64_t gib = 1024ull * 1024 * 1024;
        switch (code) {
        case 148: card.set_capacity(8 * gib); break;
        case 149: card.set_capacity(32 * gib); break;
        case 150: card.set_capacity(64 * gib); break;
        case 151: card.set_present(false); flow.storage_changed(false); break;
        case 152: card.set_present(true); flow.storage_changed(card.mounted()); break;
        case 153: card.set_read_fault(true); break;
        case 154: card.set_read_fault(false); break;
        case 155: card.set_metadata_fault(true); break;
        case 156: card.set_metadata_fault(false); break;
        case 157: card.set_cleanup_fault(true); break;
        case 158: card.set_cleanup_fault(false); break;
        }
    }

    void encode(unsigned char *out, const SimCard &card, const LockFlow &flow) const noexcept {
        const auto &manager = flow.storage();
        const bool active = manager.active();
        const bool valid = active && manager.valid();
        out[0] = static_cast<unsigned char>(card.storage_state());
        out[1] = static_cast<unsigned char>((card.present() ? 1 : 0) |
            (card.read_fault() ? 2 : 0) | (card.metadata_fault() ? 4 : 0) |
            (card.cleanup_fault() ? 8 : 0) | (active ? 16 : 0) |
            (active && manager.confirming() ? 32 : 0) | (active && manager.allowed() ? 64 : 0) |
            (valid ? 128 : 0));
        out[2] = active ? static_cast<unsigned char>(manager.state()) : 0;
        out[3] = active ? static_cast<unsigned char>(manager.result()) : 0;
        const auto space = valid ? manager.space() : Card::Space{};
        u64(out + 4, space.total);
        u64(out + 12, space.free);
    }

private:
    static void u64(unsigned char *out, std::uint64_t value) noexcept {
        for (unsigned i = 0; i < 8; ++i) out[i] = static_cast<unsigned char>(value >> (i * 8));
    }
};

} // namespace basalt::preview
