#pragma once
#include "basalt/card.hpp"

namespace basalt::device {
// Single caller, between keyboard batches. Unsigned subtraction tolerates wrap.
class MediaPoll {
    std::uint32_t last = 0;
    bool active = false;
  public:
    template<class Media>
    bool update(Media &sd, bool unlocked, std::uint32_t now_ms) {
        const bool before = sd.mounted();
        if (!unlocked) {
            active = false;
            if (before) sd.unmount();
        } else if (!active || now_ms - last >= 5000) {
            active = true;
            last = now_ms;
            if (before) {
                Card::Space space{};
                if (sd.space(space) != Card::Error::none) sd.unmount();
            } else {
                sd.mount();
            }
        }
        return before != sd.mounted();
    }
};
} // namespace basalt::device
