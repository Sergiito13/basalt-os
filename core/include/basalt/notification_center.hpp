#pragma once
#include "basalt/event_log.hpp"

namespace basalt {

// A view over the diagnostic ring. Bit i describes newest(i); no event copy,
// timestamp or payload is retained. Revision subtraction is unsigned (wrap safe).
class NotificationCenter {
  public:
    static constexpr int rows = 3;
    void begin(const EventLog *log) noexcept {
        reset();
        log_ = log;
        revision_ = log ? log->revision() : 0;
        active_ = true;
    }
    void reset() noexcept {
        log_ = nullptr;
        visible_ = unread_ = revision_ = 0;
        selected_ = 0;
        mode_ = Mode::list;
        active_ = false;
    }
    bool active() const noexcept { return active_; }
    bool available() const noexcept { return active_ && log_; }
    bool sync() noexcept {
        if (!available()) return false;
        const auto revision = log_->revision();
        const auto delta = revision - revision_;
        if (!delta) return false;
        const auto old = visible_;
        revision_ = revision;
        const unsigned n = delta >= EventLog::capacity ? EventLog::capacity : static_cast<unsigned>(delta);
        visible_ = n == 32 ? 0 : visible_ << n;
        unread_ = n == 32 ? 0 : unread_ << n;
        const unsigned target = static_cast<unsigned>(selected_) + n;
        for (unsigned i = 0; i < n && i < log_->size(); ++i) {
            const auto event = log_->newest(i);
            if (event && is_notice(event->code)) visible_ |= bit(i), unread_ |= bit(i);
        }
        // Never allow an overwritten row to silently become another detail or confirmation.
        if (mode_ == Mode::confirm) mode_ = Mode::list;
        if (!old || target >= 32 || !(visible_ & bit(target))) {
            selected_ = offset(0);
            mode_ = Mode::list;
        } else selected_ = static_cast<std::uint8_t>(target);
        return true;
    }
    int count() const noexcept { return pop(visible_); }
    int unread() const noexcept { return pop(unread_); }
    int selection() const noexcept {
        return selected_ < 32 ? pop(visible_ & (bit(selected_) - 1)) : 0;
    }
    int first() const noexcept { return selection() >= rows ? selection() - rows + 1 : 0; }
    bool details() const noexcept { return mode_ == Mode::detail; }
    bool confirming() const noexcept { return mode_ == Mode::confirm; }
    void reopen() noexcept { sync(); selected_ = offset(0); mode_ = Mode::list; }
    std::optional<SystemEvent> at(int i) const noexcept {
        const auto slot = offset(i);
        return available() && slot < 32 ? log_->newest(slot) : std::nullopt;
    }
    bool new_at(int i) const noexcept {
        const auto slot = offset(i); return slot < 32 && (unread_ & bit(slot));
    }
    bool move(int delta) noexcept {
        if (mode_ != Mode::list) return false;
        const int next = selection() + delta;
        if (next < 0 || next >= count()) return false;
        selected_ = offset(next); return true;
    }
    bool enter() noexcept {
        if (confirming()) { visible_ = unread_ = 0; selected_ = 0; mode_ = Mode::list; return true; }
        if (!count() || details()) return false;
        unread_ &= ~bit(selected_);
        mode_ = Mode::detail; return true;
    }
    bool back() noexcept {
        if (mode_ == Mode::list) return false;
        mode_ = Mode::list; return true;
    }
    bool discard() noexcept {
        if (!count() || confirming() || selected_ >= 32) return false;
        const int previous = selection();
        visible_ &= ~bit(selected_); unread_ &= ~bit(selected_);
        selected_ = offset(previous >= count() ? count()-1 : previous);
        mode_ = Mode::list; return true;
    }
    bool request_clear() noexcept {
        if (mode_ != Mode::list || !count()) return false;
        if (count() == 1) return discard();
        mode_ = Mode::confirm; return true;
    }
  private:
    enum class Mode : std::uint8_t { list, detail, confirm };
    static constexpr std::uint32_t bit(unsigned i) noexcept { return std::uint32_t{1} << i; }
    static int pop(std::uint32_t v) noexcept {
        int n=0; while (v) { v &= v-1; ++n; } return n;
    }
    std::uint8_t offset(int i) const noexcept {
        if (i < 0) return 32;
        for (unsigned slot=0;slot<32;++slot)
            if ((visible_ & bit(slot)) && i-- == 0) return static_cast<std::uint8_t>(slot);
        return 32;
    }
    static bool is_notice(EventCode code) noexcept {
        switch (code) {
        case EventCode::sd_ready: case EventCode::sd_unavailable: case EventCode::sd_failed:
        case EventCode::degraded_sd: case EventCode::recovered_sd:
        case EventCode::degraded_ram: case EventCode::recovered_ram:
        case EventCode::degraded_wifi: case EventCode::recovered_wifi:
        case EventCode::app_finished: case EventCode::app_failed: case EventCode::app_step_overrun:
        case EventCode::saver_enabled: case EventCode::saver_disabled:
        case EventCode::settings_saved: case EventCode::sessions_busy: return true;
        default: return false;
        }
    }
    const EventLog *log_ = nullptr;
    std::uint32_t revision_=0,visible_=0,unread_=0;
    std::uint8_t selected_=0;
    Mode mode_=Mode::list;
    bool active_=false;
};
static_assert(EventLog::capacity == 32);
static_assert(sizeof(NotificationCenter) <= 24);
} // namespace basalt
