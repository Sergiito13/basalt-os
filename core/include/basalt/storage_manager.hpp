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
    bool write_supported() const noexcept { return card_.safe_write_supported(); }
    bool write_armed(Card::WriteScope scope = Card::WriteScope::any) const noexcept { return card_.safe_write_armed(scope); }
    Card::WriteScope scope() const noexcept { return scope_; }
    bool select_scope(bool next) noexcept {
        if (!active_ || !allowed_ || !write_supported() || state_ != State::mounted) return false;
        revoke_write(); confirming_=false; result_=Card::Error::none;
        unsigned n=static_cast<unsigned>(scope_);
        n=next ? (n==4 ? 1 : n+1) : (n==1 ? 4 : n-1);
        scope_=static_cast<Card::WriteScope>(n); return true;
    }
    bool arming() const noexcept { return arming_; }
    bool report_attempted() const noexcept { return report_attempted_; }
    Card::CopyNumber report_number() const noexcept { return report_number_; }
    void reset_report_export() noexcept { report_attempted_ = false; report_number_ = 0; }
    void revoke_write(bool retain_report_result = false) noexcept {
        card_.disarm_safe_write(); arming_ = false;
        if (!retain_report_result) reset_report_export();
    }
    void authorize_editor_copy() noexcept { result_ = card_.arm_safe_write(Card::WriteScope::edit); }
    bool toggle_write() noexcept {
        if (!active_ || !allowed_ || !write_supported() || card_.storage_state() != State::mounted) return false;
        confirming_ = false;
        result_ = Card::Error::none;
        if (write_armed()) { revoke_write(); return true; }
        if (!arming_) { arming_ = true; return true; }
        arming_ = false;
        result_ = card_.arm_safe_write(scope_);
        return true;
    }
    bool export_report(std::string_view text) noexcept {
        if (!write_supported() || !write_armed(Card::WriteScope::report)) { revoke_write(); return false; }
        report_attempted_ = true;
        result_ = card_.save_new_text(Card::CopyKind::report, text, report_number_);
        return true;
    }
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
        confirming_ = arming_ = false;
        return true;
    }
    void close() noexcept { active_ = confirming_ = arming_ = false; invalidate(); }
    void invalidate() noexcept { valid_ = false; space_ = {}; }
    bool observe(Card::Space value, bool known) noexcept {
        if (!active_) return false;
        const auto next = card_.storage_state();
        known = known && next == State::mounted && value.total > 0 && value.free <= value.total;
        if (!known) value = {};
        const bool changed = next != state_ || known != valid_ || value.total != space_.total || value.free != space_.free;
        if (next != state_) {
            confirming_ = false;
            revoke_write();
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
        if (arming_) { arming_ = false; return true; }
        const auto current = card_.storage_state();
        if (state_ != current) {
            observe({}, false);
            return true;
        }
        if (current == State::unsupported) return false;
        if (current == State::mounted && !confirming_) {
            revoke_write();
            confirming_ = true;
            return true;
        }
        confirming_ = false;
        revoke_write();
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
    bool arming_ = false, report_attempted_ = false;
    Card::WriteScope scope_ = Card::WriteScope::mkdir;
    Card::CopyNumber report_number_ = 0;
};

static_assert(sizeof(StorageManager) <= 64);
} // namespace basalt
