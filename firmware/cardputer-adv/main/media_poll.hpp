#pragma once
#include "basalt/card.hpp"
#include "basalt/boot_diagnostics.hpp"

namespace basalt::device {
// Single caller, between keyboard batches. Unsigned subtraction tolerates wrap.
class MediaPoll {
    std::uint32_t last = 0, control_revision = 0;
    bool active = false, have_space = false, fault_handled = false;
    Card::Space cached{};
    MediaDiagnostic diagnostic_ = MediaDiagnostic::deferred;
  public:
    MediaDiagnostic diagnostic() const noexcept { return diagnostic_; }
    bool snapshot(Card::Space &out) const noexcept {
        if (!have_space) return false;
        out = cached;
        return true;
    }
    template<class Media>
    bool update(Media &sd, bool unlocked, std::uint32_t now_ms, bool fault = false,
                Card::StorageState storage = Card::StorageState::unsupported, std::uint32_t revision = 0) {
        if (revision != control_revision) {
            control_revision = revision;
            active = have_space = fault_handled = false;
        }
        const bool before = sd.mounted();
        if (!unlocked) {
            active = false;
            fault_handled = false;
            have_space = false;
            diagnostic_ = MediaDiagnostic::deferred;
            if (before) sd.unmount();
        } else if (storage == Card::StorageState::ejected || storage == Card::StorageState::cleanup_pending) {
            active = have_space = fault_handled = false;
            diagnostic_ = storage == Card::StorageState::ejected ? MediaDiagnostic::ejected : MediaDiagnostic::metadata_fault;
        } else if (!active || now_ms - last >= 5000 || (fault && before && !fault_handled)) {
            active = true;
            fault_handled = fault;
            last = now_ms;
            if (before) {
                Card::Space space{};
                have_space = !fault && sd.space(space) == Card::Error::none &&
                    space.total > 0 && space.free <= space.total;
                diagnostic_ = have_space ? MediaDiagnostic::ready : MediaDiagnostic::metadata_fault;
                if (have_space) cached = space;
                else sd.unmount();
            } else {
                have_space = false;
                sd.mount();
                diagnostic_ = sd.mounted() ? MediaDiagnostic::metadata_pending : MediaDiagnostic::mount_unavailable;
            }
        }
        return before != sd.mounted();
    }
};
} // namespace basalt::device
