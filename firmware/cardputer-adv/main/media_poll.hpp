#pragma once
#include "basalt/card.hpp"

namespace basalt::device {
// Single caller, between keyboard batches. Unsigned subtraction tolerates wrap.
class MediaPoll {
    std::uint32_t last = 0;
    bool active = false, have_space = false, fault_handled = false;
    Card::Space cached{};
  public:
    bool snapshot(Card::Space &out) const noexcept {
        if (!have_space) return false;
        out = cached;
        return true;
    }
    template<class Media>
    bool update(Media &sd, bool unlocked, std::uint32_t now_ms, bool fault = false) {
        const bool before = sd.mounted();
        if (!unlocked) {
            active = false;
            fault_handled = false;
            have_space = false;
            if (before) sd.unmount();
        } else if (!active || now_ms - last >= 5000 || (fault && before && !fault_handled)) {
            active = true;
            fault_handled = fault;
            last = now_ms;
            if (before) {
                Card::Space space{};
                have_space = !fault && sd.space(space) == Card::Error::none;
                if (have_space) cached = space;
                else sd.unmount();
            } else {
                have_space = false;
                sd.mount();
            }
        }
        return before != sd.mounted();
    }
};
} // namespace basalt::device
