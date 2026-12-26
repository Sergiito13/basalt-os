#pragma once

#include "basalt/card.hpp"

namespace basalt {

// The current authenticated view owns no handle or provider resource.
// A missing/inconsistent observation always clears the old measurement.
class StorageManager {
  public:
    using State = Card::StorageState;
    explicit constexpr StorageManager(Card card = {}) noexcept : card_(card) {}
    bool supported() const noexcept { return card_.storage_state() != State::unsupported; }
    bool active() const noexcept { return active_; }
    bool simulated() const noexcept { return simulated_; }
    bool confirming() const noexcept { return confirming_; }
    bool valid() const noexcept { return valid_; }
    bool allowed() const noexcept { return allowed_; }
    State state() const noexcept { return state_; }
    Card::Error result() const noexcept { return result_; }
    Card::Space space() const noexcept { return space_; }
    bool open(bool simulated, bool allowed) noexcept {
        if (!supported()) return false;
        active_ = true;
        simulated_ = simulated;
        allowed_ = allowed;
        state_ = card_.storage_state();
        invalidate();
        result_ = Card::Error::none;
        confirming_ = false;
        return true;
    }
    void close() noexcept { active_ = confirming_ = false; invalidate(); }
    void invalidate() noexcept { valid_ = false; space_ = {}; }
    bool observe(Card::Space value, bool known) noexcept {
        if (!active_) return false;
        const auto next = card_.storage_state();
        known = known && next == State::mounted && value.total > 0 && value.free <= value.total;
        if (!known) value = {};
        const bool changed = next != state_ || known != valid_ || value.total != space_.total || value.free != space_.free;
        if (next != state_) {
            confirming_ = false;
            if (next == State::mounted) result_ = Card::Error::none;
        }
        state_ = next;
        space_ = value;
        valid_ = known;
        return changed;
    }
    // Two key presses before ejecting. Recheck current state before any operation.
    bool activate() noexcept {
        if (!active_ || !allowed_) return false;
        const auto current = card_.storage_state();
        if (state_ != current) {
            observe({}, false);
            return true;
        }
        if (current == State::unsupported) return false;
        if (current == State::mounted && !confirming_) {
            confirming_ = true;
            return true;
        }
        confirming_ = false;
        result_ = current == State::mounted || current == State::cleanup_pending ? card_.eject() : card_.reconnect();
        observe({}, false);
        return true;
    }

  private:
    Card card_;
    Card::Space space_{};
    State state_ = State::unsupported;
    Card::Error result_ = Card::Error::none;
    bool active_ = false, confirming_ = false, valid_ = false, allowed_ = false, simulated_ = false;
};

static_assert(sizeof(StorageManager) <= 64);
} // namespace basalt
