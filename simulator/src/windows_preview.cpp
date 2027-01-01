#include "preview_state.hpp"
#include "sim_card.hpp"
#include "windows_credential.hpp"
#include "windows_history.hpp"
#include "windows_theme.hpp"
#include "windows_settings.hpp"
#include "windows_power.hpp"
#include "preview_power.hpp"
#include "windows_network.hpp"
#include "demo_wifi.hpp"
#include "demo_ble.hpp"
#include "demo_motion.hpp"
#include "windows_ssh.hpp"
#include "windows_input.hpp"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cwchar>
#include <optional>
#include <string>
#include <ctime>

namespace {
using namespace basalt;
using namespace basalt::preview;

constexpr int scale = 3;
constexpr int client_width = screen_width * scale;
constexpr int client_height = screen_height * scale;
constexpr UINT_PTR clock_timer = 1, utility_timer = 2, repeat_timer = 3, power_timer = 4;
constexpr wchar_t window_class[] = L"BasaltOSPreview";

enum class Setup { none, choose, confirm };

class Preview {
  public:
    explicit Preview(WelcomeArt art) : art_(art) {
        journal_.record(EventCode::simulated_boot, GetTickCount64());
        flow_.set_event_log(&journal_);
        flow_.set_theme_store(&theme_);
        flow_.load_settings(settings_);
        power_.load(GetTickCount64());
        BootDiagnostics observed{};
        observed.configuration = flow_.settings_integrity();
        journal_.observe_boot(observed, GetTickCount64());
        flow_.set_change_key(change_current, &path_);
        flow_.set_wifi_inspector(inspector_, demo_wifi_);
        flow_.set_auxiliary(auxiliary_);
        flow_.set_clocks([]() noexcept -> std::uint64_t { return GetTickCount64(); },
                         []() noexcept -> std::int64_t { return std::time(nullptr); });
        flow_.set_system_clock(system_clock_);
        flow_.set_monitor_probe(ResourceMonitor::Source::windows,
            [](void *context, ResourceSample &out) noexcept {
                const auto &card = *static_cast<const SimCard *>(context);
                MEMORYSTATUSEX host{};
                host.dwLength = static_cast<DWORD>(sizeof(host));
                if (GlobalMemoryStatusEx(&host)) {
                    out.memory_total = host.ullTotalPhys;
                    out.memory_free = host.ullAvailPhys;
                }
                using State = ResourceSample::State;
                out.sd_mounted = card.mounted() ? State::yes : State::no;
                Card::Space space{};
                if (out.sd_mounted == State::yes && card.space(space) == Card::Error::none) {
                    out.sd_free = space.free;
                    out.sd_total = space.total;
                }
            }, &card_);
        switch (load_credential(path_, credential_)) {
        case CredentialStatus::missing:
            setup_ = Setup::choose;
            break;
        case CredentialStatus::invalid:
        case CredentialStatus::ready:
            break;
        }
        dib_.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        dib_.bmiHeader.biWidth = screen_width;
        dib_.bmiHeader.biHeight = -1;
        dib_.bmiHeader.biPlanes = 1;
        dib_.bmiHeader.biBitCount = 32;
        dib_.bmiHeader.biCompression = BI_RGB;
    }

    bool consume_idle_key(const MSG &message) {
        const auto msg = message.message;
        const bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
        const bool up = msg == WM_KEYUP || msg == WM_SYSKEYUP;
        if (!focused_ || (!down && !up)) return false;
        const auto now = GetTickCount64();
        // An explicitly simulated sample, never the laptop's battery or ADV telemetry.
        if (down && message.wParam == VK_F11 && modifiers() == 2 &&
            !(message.lParam & (1L << 30)) && setup_ == Setup::none) {
            simulate_battery(message.hwnd, now);
            wake_key_ = message.wParam;
            return true;
        }
        if (wake_key_) {
            if (up && message.wParam == wake_key_) wake_key_ = 0;
            return true;
        }
        if (!down || setup_ != Setup::none) return false;
        auto &energy = power_.manager();
        const auto was = energy.state();
        const bool locked = flow_.poll_auto_lock();
        if (locked) { overlay_ = LockOverlay::none; stop_arrow(message.hwnd); }
        update_power(now);
        if (energy.off() && message.wParam == VK_F9 &&
            !(message.lParam & (1L << 30)) && modifiers() == 0 &&
            flow_.screen() != LockScreen::keyboard_test && flow_.press(LockKey::quick_lock)) {
            wake_key_ = message.wParam;
            control_pending_ = false;
            stop_arrow(message.hwnd);
            refresh(message.hwnd);
            return true;
        }
        const bool wake = energy.activity(now);
        // F10 models the device's power button, without closing Windows or the preview.
        if (!wake && message.wParam == VK_F10 && modifiers() == 0 && !(message.lParam & (1L << 30))) {
            if (energy.request_shutdown(ShutdownReason::requested, now)) power_.checkpoint(resume_hint(), now);
            wake_key_ = message.wParam;
            control_pending_ = false;
            refresh(message.hwnd);
            return true;
        }
        if (wake) {
            wake_key_ = message.wParam;
            control_pending_ = false;
        }
        if (wake || was != energy.state() || locked) refresh(message.hwnd);
        else sync_power_timers(message.hwnd);
        return wake;
    }

    void observe_dispatched_key(const MSG &message) {
        if (message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) return;
        // GetMessage timestamps and GetTickCount share the wrapping 32-bit host clock.
        const auto latency = static_cast<std::uint32_t>(GetTickCount() - message.time);
        if (power_.manager().first_key_dispatched(latency)) update_power_caption(message.hwnd);
    }

    LRESULT dispatch(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
        switch (message) {
        case WM_CREATE:
            update_power(GetTickCount64());
            update_clock();
            refresh(window);
            if (!credential_.valid && setup_ == Setup::none) {
                MessageBoxW(
                    window,
                    L"The simulator credential could not be read. The preview will stay locked.",
                    L"BasaltOS Preview", MB_OK | MB_ICONERROR);
            }
            return 0;
        case WM_TIMER:
            if (wparam == power_timer) {
                KillTimer(window, power_timer);
                armed_deadline_.reset();
                const bool locked = flow_.poll_auto_lock();
                if (locked) { overlay_ = LockOverlay::none; stop_arrow(window); }
                const bool changed = update_power(GetTickCount64());
                if (changed || locked) refresh(window);
                else sync_power_timers(window);
            } else if (wparam == clock_timer) {
                const bool locked = flow_.poll_auto_lock();
                if (locked) { overlay_ = LockOverlay::none; stop_arrow(window); }
                const bool changed = update_power(GetTickCount64());
                if (!power_.manager().transfers_allowed() && setup_ == Setup::none) {
                    if (changed || locked) refresh(window);
                    else sync_power_timers(window);
                    return 0;
                }
                const bool network_changed = flow_.poll_network();
                const bool notifications_changed = flow_.poll_notifications();
                if (changed || locked || network_changed || notifications_changed) refresh(window);
                if (flow_.poll_app()) invalidate(window, 0, app_clock_layout::top, screen_width,
                                               app_clock_layout::top + app_clock_layout::height);
                if (flow_.screen() == LockScreen::monitor) {
                    const auto changed = flow_.poll_monitor(GetTickCount());
                    for (int i = 0; i < ResourceMonitor::rows; ++i) {
                        if (!(changed & (1u << i))) continue;
                        const int y = monitor_layout::row_top(i);
                        invalidate(window, 4, y, screen_width, y + monitor_layout::height);
                    }
                }
                refresh_clock(window);
            } else if (wparam == utility_timer) {
                if (!power_.manager().transfers_allowed()) return 0;
                flow_.expire_header_notice();
                if (flow_.poll_notifications() || flow_.poll_network() || flow_.poll_viewer() || flow_.poll_wifi() || flow_.poll_ble() || flow_.poll_sensors() ||
                    (painted_state_ && painted_state_->header_notice != flow_.header_notice()))
                    refresh(window);
            } else if (wparam == repeat_timer) {
                if (!focused_ || power_.manager().off() || flow_.screen() != repeat_screen_ ||
                    modifiers() != repeat_modifiers_ || !(GetKeyState(static_cast<int>(held_arrow_)) & 0x8000)) {
                    stop_arrow(window);
                } else if (arrow_repeat_.tick(GetTickCount(), flow_.key_repeat_mode())) {
                    power_.manager().activity(GetTickCount64());
                    key_down(window, held_arrow_);
                }
            }
            return 0;
        case WM_TIMECHANGE:
            refresh_clock(window);
            return 0;
        case WM_SIZE:
            if (wparam != SIZE_MINIMIZED) refresh_clock(window);
            return DefWindowProcW(window, message, wparam, lparam);
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            focused_ = message == WM_SETFOCUS;
            control_pending_ = false;
            if (focused_) refresh_clock(window);
            else { wake_key_ = 0; stop_arrow(window); }
            if (setup_ == Setup::none && flow_.screen() == LockScreen::lock) {
                refresh(window);
            } else if (setup_ == Setup::none && flow_.screen() == LockScreen::terminal) {
                refresh(window, true);
            }
            return 0;
        case WM_SYSKEYDOWN:
            control_pending_ = false;
            return DefWindowProcW(window, message, wparam, lparam);
        case WM_KEYUP:
            if (held_arrow_ && wparam == held_arrow_) stop_arrow(window);
            // Toggle on a standalone release so AltGr and Ctrl chords still work.
            if (wparam == VK_CONTROL && control_pending_ && focused_) {
                control_pending_ = false;
                key_down(window, VK_CONTROL);
            }
            return 0;
        case WM_KEYDOWN:
            if (!focused_) return 0;
            if (wparam == VK_CONTROL) {
                if (!(lparam & (1L << 30))) {
                    control_pending_ = setup_ == Setup::none && flow_.screen() == LockScreen::lock;
                }
                return 0;
            }
            control_pending_ = false;
            if (wparam == VK_LEFT || wparam == VK_RIGHT || wparam == VK_UP || wparam == VK_DOWN) {
                // Use the BasaltOS delay, not the host OS's repeat rate.
                if (lparam & (1L << 30)) return 0;
                stop_arrow(window);
                const auto before = flow_.screen();
                key_down(window, wparam);
                if (setup_ == Setup::none && overlay_ == LockOverlay::none &&
                    before == flow_.screen() && before != LockScreen::keyboard_test &&
                    flow_.key_repeat_mode() != KeyRepeatMode::disabled) {
                    held_arrow_ = wparam;
                    repeat_screen_ = before;
                    repeat_modifiers_ = modifiers();
                    arrow_repeat_.start(GetTickCount(), flow_.key_repeat_mode());
                    if (!SetTimer(window, repeat_timer, 20, nullptr)) stop_arrow(window);
                }
                return 0;
            }
            stop_arrow(window);
            if ((wparam == VK_ESCAPE || wparam == VK_RETURN || wparam == VK_F2 || wparam == VK_F8 || wparam == VK_F9) &&
                (lparam & (1L << 30))) {
                return 0;
            }
            key_down(window, wparam);
            return 0;
        case WM_CHAR:
            if (!focused_ || overlay_ != LockOverlay::none) return 0;
            if (setup_ != Setup::none) {
                if (setup_input().append(static_cast<char16_t>(wparam))) {
                    invalidate_setup(window);
                }
            } else if (wparam != '\t' && flow_.type(static_cast<char16_t>(wparam))) {
                refresh(window, true);
            }
            return 0;
        case WM_PAINT:
            paint(window);
            return 0;
        case WM_DESTROY:
            KillTimer(window, clock_timer);
            KillTimer(window, power_timer);
            KillTimer(window, utility_timer);
            stop_arrow(window);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(window, message, wparam, lparam);
        }
    }

  private:
    static bool verify_current(const void *context, std::u16string_view password) noexcept {
        Credential current;
        const auto &path = *static_cast<const std::filesystem::path *>(context);
        return load_credential(path, current) == CredentialStatus::ready &&
               verify_credential(&current, password);
    }
    static CredentialChange change_current(void *context, std::u16string_view password,
                                           std::u16string_view next) noexcept {
        if (!strong_local_key(next) || !verify_current(context, password)) return CredentialChange::denied;
        Credential replacement{};
        const auto &path = *static_cast<const std::filesystem::path *>(context);
        try {
            return create_credential(next, replacement) && save_credential(path, replacement, true) ?
                CredentialChange::saved : CredentialChange::io;
        } catch (...) {
            return CredentialChange::io;
        }
    }

    bool update_clock() {
        const auto *shown = flow_.clock_display();
        const std::string_view time = shown ? shown->time.data() : "";
        const std::string_view date = shown ? shown->label.data() : "";
        if (time == clock_.data() && date == date_.data()) return false;
        clock_.fill(0); date_.fill(0);
        time.copy(clock_.data(),time.size());
        date.copy(date_.data(),date.size());
        return true;
    }

    UiState current_state() const {
        auto state = ui_state(flow_, art_);
        state.clock = clock_[0] ? clock_.data() : nullptr;
        state.date = date_.data();
        state.cursor = focused_;
        state.overlay = overlay_;
        state.power_settings_available = true;
        state.power_profile = power_.draft();
        state.power_selection = power_.selection();
        state.power_status = power_.status();
        const auto &energy = power_.manager();
        if (energy.checkpoint_failed()) state.header_notice = HeaderNotice::power_save_failed;
        else if (energy.low_battery()) state.header_notice = HeaderNotice::power_low;
        if (energy.off()) state.screen = Screen::powered_off;
        else state.brightness = energy.brightness(state.brightness);
        return state;
    }

    static void invalidate(HWND window, int left, int top, int right, int bottom) {
        const RECT region{left * scale, top * scale, right * scale, bottom * scale};
        InvalidateRect(window, &region, FALSE);
    }

    static void invalidate(HWND window, lock_layout::Bounds b) {
        invalidate(window, b.left, b.top, b.right, b.bottom);
    }

    ResumeHint resume_hint() const noexcept {
        switch (flow_.screen()) {
        case LockScreen::lock: return ResumeHint::lock;
        case LockScreen::menu: return ResumeHint::menu;
        case LockScreen::terminal: return ResumeHint::terminal;
        case LockScreen::files: case LockScreen::editor: case LockScreen::viewer: return ResumeHint::files;
        case LockScreen::apps: case LockScreen::app_tool: case LockScreen::monitor: return ResumeHint::apps;
        default: return ResumeHint::other;
        }
    }

    bool update_power(std::uint64_t now) noexcept {
        if (setup_ != Setup::none) return false;
        auto &energy = power_.manager();
        const auto before = energy.state();
        auto profile = power_.profile();
        // Keep the earlier explicit legacy display timeout (and battery-saver cap).
        const auto legacy = display_timeout_ms(flow_.effective_display_timeout()) / 1000;
        if (legacy && legacy < profile.sleep_seconds) {
            profile.sleep_seconds = static_cast<std::uint16_t>(legacy);
            profile.idle_seconds = std::min<std::uint16_t>(profile.idle_seconds, profile.sleep_seconds - 5);
            if (!flow_.dim_before_off()) profile.idle_brightness = 100;
        }
        if (energy.profile() != profile) energy.configure(profile, now);
        energy.update(now);
        if (energy.pending_shutdown() != ShutdownReason::none) power_.checkpoint(resume_hint(), now);
        return before != energy.state();
    }

    void update_power_caption(HWND window) {
        auto &energy = power_.manager();
        const wchar_t *label = energy.state() == PowerState::active ? L"Activo" :
            energy.state() == PowerState::idle_short ? L"Idle corto" :
            energy.state() == PowerState::idle_long ? L"Light sleep" : L"Deep sleep";
        const wchar_t *notice = energy.checkpoint_failed() ? L" | Error guardado" :
            energy.low_battery() ? L" | Bateria baja" : L"";
        wchar_t title[96]{};
        std::swprintf(title, 96, L"BasaltOS Preview [SIM: %ls%ls]", label, notice);
        std::wstring next(title);
        const auto measurement = energy.measurement(GetTickCount64());
        if (measurement.last_wake_to_paint_ms) next += L" wake " + std::to_wstring(*measurement.last_wake_to_paint_ms) + L" ms";
        if (measurement.first_key_dispatch_ms) next += L" tecla " + std::to_wstring(*measurement.first_key_dispatch_ms) + L" ms";
        if (shown_power_caption_ != next) {
            shown_power_caption_ = next;
            SetWindowTextW(window, shown_power_caption_.c_str());
        }
    }

    void sync_power_timers(HWND window) {
        auto &energy = power_.manager();
        const bool clock_needed = setup_ != Setup::none || energy.transfers_allowed();
        if (clock_needed && !clock_timer_active_) clock_timer_active_ = SetTimer(window, clock_timer, 1000, nullptr) != 0;
        else if (!clock_needed && clock_timer_active_) {
            KillTimer(window, clock_timer);
            clock_timer_active_ = false;
        }
        const auto deadline = setup_ == Setup::none ? energy.deadline() : std::nullopt;
        if (deadline != armed_deadline_) {
            KillTimer(window, power_timer);
            armed_deadline_.reset();
            if (deadline) {
                const auto now = GetTickCount64();
                const auto delay = static_cast<UINT>(std::min<std::uint64_t>(0x7fffffffu, *deadline > now ? *deadline - now : 1));
                if (SetTimer(window, power_timer, delay, nullptr)) armed_deadline_ = deadline;
            }
        }
        update_power_caption(window);
    }

    void simulate_battery(HWND window, std::uint64_t now) {
        constexpr int samples[] = {-1, 80, 15, 5, 30};
        simulated_battery_index_ = (simulated_battery_index_ + 1) % 5;
        const int percent = samples[simulated_battery_index_];
        flow_.update_battery_percent(percent);
        power_.manager().sample_battery(percent, now);
        update_power(now);
        refresh(window);
    }

    void refresh_clock(HWND window) {
        if (!power_.manager().transfers_allowed() || !update_clock() || setup_ != Setup::none) return;
        if (flow_.screen() == LockScreen::lock) {
            invalidate(window, lock_layout::clock_date);
        } else if (flow_.screen() == LockScreen::terminal) {
            invalidate(window, 132, 3, 163, 11);
        } else if (flow_.screen() == LockScreen::unavailable) {
            invalidate(window, 151, 8, 180, 15);
        }
    }

    void refresh(HWND window, bool editing = false) {
        sync_power_timers(window);
        const bool running = setup_ == Setup::none && power_.manager().transfers_allowed() &&
            ((flow_.screen() == LockScreen::terminal && flow_.shell().utility_running()) ||
             (flow_.screen() == LockScreen::viewer && flow_.viewer().busy()) ||
             flow_.screen() == LockScreen::wifi_inspector || flow_.screen() == LockScreen::ble_inspector || flow_.header_notice() != HeaderNotice::none);
        if (running && !utility_timer_active_)
            utility_timer_active_ = SetTimer(window, utility_timer, 16, nullptr) != 0;
        else if (!running && utility_timer_active_) {
            KillTimer(window, utility_timer);
            utility_timer_active_ = false;
        }
        if (setup_ != Setup::none) {
            painted_state_.reset();
            InvalidateRect(window, nullptr, FALSE);
            return;
        }
        const auto state = current_state();
        if (painted_state_ && painted_state_->header_notice != state.header_notice)
            invalidate(window, status_layout::notice);
        if (!painted_state_ || painted_state_->screen != state.screen ||
            painted_state_->brightness != state.brightness ||
            painted_state_->accent_index != state.accent_index ||
            ((state.screen == Screen::system_info || state.screen == Screen::recovery) &&
             painted_state_->reset_settings_notice != state.reset_settings_notice) ||
            painted_state_->battery_saver_active != state.battery_saver_active ||
            painted_state_->battery_percent != state.battery_percent ||
            (state.screen == Screen::battery_settings &&
             (painted_state_->battery_saver_pending != state.battery_saver_pending ||
              painted_state_->settings_status != state.settings_status ||
              painted_state_->power_profile != state.power_profile ||
              painted_state_->power_selection != state.power_selection ||
              painted_state_->power_status != state.power_status)) ||
            ((state.screen == Screen::settings || state.screen == Screen::quick_settings) && (painted_state_->settings_selection != state.settings_selection ||
                painted_state_->settings_status != state.settings_status ||
                painted_state_->settings_brightness != state.settings_brightness ||
                painted_state_->audio_volume != state.audio_volume || painted_state_->audio_status != state.audio_status ||
                painted_state_->battery_saver_pending != state.battery_saver_pending ||
                painted_state_->display_timeout != state.display_timeout ||
                painted_state_->dim_before_off != state.dim_before_off ||
                painted_state_->key_repeat != state.key_repeat))) {
            InvalidateRect(window, nullptr, FALSE);
        } else if (state.screen == Screen::apps || state.screen == Screen::app_tool ||
                   state.screen == Screen::keyboard_test) {
            invalidate(window, 4, 15, 236, screen_height);
        } else if (state.screen == Screen::net_diag || state.screen == Screen::wifi_inspector || state.screen == Screen::ble_inspector || state.screen == Screen::sensor_manager) {
            invalidate(window, 0, 0, screen_width, screen_height);
        } else if (state.screen == Screen::viewer) {
            invalidate(window, 4, 17, 236, screen_height);
        } else if (state.screen == Screen::files || state.screen == Screen::editor) {
            invalidate(window, 4, 15, 236, 119);
        } else if (state.screen == Screen::monitor) {
            InvalidateRect(window, nullptr, FALSE);
        } else if (state.screen == Screen::terminal) {
            const auto view = terminal_view(*state.terminal);
            if (painted_terminal_view_ != view) {
                InvalidateRect(window, nullptr, FALSE);
            } else {
                const int top = terminal_layout::prompt_top(*state.terminal, state.reading_font);
                const bool prompt_only = terminal_prompt_only(editing, painted_terminal_view_, view);
                invalidate(window, 4, prompt_only ? top : 14, 236, prompt_only ? top + terminal_layout::prompt_height(*state.terminal, state.reading_font) : screen_height);
            }
        } else if (state.screen == Screen::lock) {
            const auto &prior = *painted_state_;
            if (prior.overlay != state.overlay) {
                invalidate(window, lock_layout::overlay);
            } else if (state.overlay == LockOverlay::none &&
                       (prior.password_length != state.password_length || prior.invalid != state.invalid ||
                        prior.cursor != state.cursor)) {
                invalidate(window, lock_layout::field);
            }
            if (prior.invalid != state.invalid) {
                invalidate(window, lock_layout::guidance);
            }
        } else if (state.screen == Screen::menu && painted_state_->selection != state.selection) {
            const int prior = painted_state_->selection;
            const int first = menu_layout::first_visible(state.selection);
            if (menu_layout::first_visible(prior) != first) {
                invalidate(window, menu_layout::list);
            } else {
                invalidate(window, menu_layout::card(prior - first));
                invalidate(window, menu_layout::card(state.selection - first));
            }
        }
        if (state.terminal) painted_terminal_view_ = terminal_view(*state.terminal);
        painted_state_ = state;
    }

    LockInput &setup_input() { return setup_ == Setup::choose ? chosen_ : confirmation_; }

    void invalidate_setup(HWND window) {
        const RECT field{32, 99, client_width - 32, 149};
        InvalidateRect(window, &field, FALSE);
    }

    static unsigned modifiers() {
        return ((GetKeyState(VK_CONTROL) & 0x8000) ? 1u : 0u) |
               ((GetKeyState(VK_SHIFT) & 0x8000) ? 2u : 0u) |
               ((GetKeyState(VK_MENU) & 0x8000) ? 4u : 0u);
    }

    void stop_arrow(HWND window) {
        if (held_arrow_) KillTimer(window, repeat_timer);
        held_arrow_ = 0;
        arrow_repeat_.stop();
    }

    void key_down(HWND window, WPARAM key) {
        if (setup_ != Setup::none) {
            if (key == VK_BACK && setup_input().backspace()) {
                invalidate_setup(window);
            } else if (key == VK_ESCAPE) {
                chosen_.clear();
                confirmation_.clear();
                if (credential_.valid) {
                    setup_ = Setup::none;
                    refresh(window);
                } else {
                    DestroyWindow(window);
                }
            } else if (key == VK_RETURN && !setup_input().value().empty()) {
                submit_setup(window);
            }
            return;
        }
        if (flow_.screen() == LockScreen::lock) {
            const auto button = key == VK_CONTROL ? PanelKey::control
                              : key == VK_ESCAPE  ? PanelKey::escape
                              : key == VK_RETURN  ? PanelKey::enter : PanelKey::other;
            switch (handle_panel(overlay_, button)) {
            case PanelAction::close_preview:
                flow_.power_off();
                DestroyWindow(window);
                return;
            case PanelAction::consume:
                refresh(window);
                return;
            case PanelAction::pass:
                break;
            }
        }
        if (flow_.screen() == LockScreen::battery_settings) {
            if (key == VK_UP || key == VK_DOWN) {
                power_.select(key == VK_DOWN ? 1 : -1);
                refresh(window);
                return;
            }
            if (power_.selection() != 0) {
                if (key == VK_LEFT || key == VK_RIGHT || key == VK_RETURN) {
                    power_.adjust(key == VK_LEFT ? -1 : 1);
                    refresh(window);
                    return;
                }
                if (key == VK_F2) {
                    power_.save(GetTickCount64());
                    update_power(GetTickCount64());
                    refresh(window);
                    return;
                }
            }
            if (key == VK_ESCAPE) power_.begin_settings();
        }
        // Preview-only hotplug: in-memory demo media, no host files or real SD.
        if (key == VK_F8 && modifiers() == 1 && flow_.screen() != LockScreen::lock &&
            flow_.screen() != LockScreen::powered_off) {
            card_.set_present(!card_.present());
            flow_.storage_changed(card_.mounted());
            InvalidateRect(window, nullptr, FALSE);
            return;
        }
        if (key == VK_F2 && flow_.open_security_settings()) {
            refresh(window);
            return;
        }
        const auto screen = flow_.screen();
        const bool control = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        auto action = screen == LockScreen::editor ? editor_key(key, control && !(GetKeyState(VK_MENU) & 0x8000), shift)
                                                   : std::nullopt;
        if (const auto session_action = session_key(key, modifiers())) action = session_action;
        if (key == VK_F9 && modifiers() == 0) action = LockKey::quick_lock;
        if (!action) action = lock_key(key, screen == LockScreen::terminal && control);
        if (action && flow_.press(*action)) {
            if (screen != LockScreen::battery_settings && flow_.screen() == LockScreen::battery_settings)
                power_.begin_settings();
            if (screen != LockScreen::monitor && flow_.screen() == LockScreen::monitor)
                flow_.poll_monitor(GetTickCount());
            if (flow_.screen() == LockScreen::powered_off) {
                DestroyWindow(window);
                return;
            }
            const bool editing = flow_.screen() == LockScreen::terminal &&
                                 (key == VK_BACK || key == VK_LEFT || key == VK_RIGHT ||
                                  key == VK_UP || key == VK_DOWN || key == VK_TAB);
            refresh(window, key == VK_BACK || editing);
        }
    }

    void submit_setup(HWND window) {
        if (setup_ == Setup::choose) {
            setup_ = Setup::confirm;
            setup_status_ = L"";
        } else {
            if (chosen_.value() != confirmation_.value()) {
                setup_status_ = L"Passwords differ. Choose a password again.";
            } else {
                Credential next;
                if (create_credential(chosen_.value(), next) &&
                    save_credential(path_, next, credential_.valid)) {
                    credential_ = next;
                    flow_.press(LockKey::escape);
                    setup_ = Setup::none;
                    power_.manager().activity(GetTickCount64());
                } else {
                    setup_status_ = L"The credential could not be saved. Try again.";
                }
            }
            chosen_.clear();
            confirmation_.clear();
            if (setup_ != Setup::none) {
                setup_ = Setup::choose;
            }
        }
        refresh(window);
    }

    void paint(HWND window) {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        if (setup_ == Setup::none) {
            SetStretchBltMode(dc, COLORONCOLOR);
            const auto state = current_state();
            const int first =
                std::clamp(static_cast<int>(paint.rcPaint.top) / scale, 0, screen_height);
            const int last = std::clamp(
                (static_cast<int>(paint.rcPaint.bottom) + scale - 1) / scale, first, screen_height);
            const int left =
                std::clamp(static_cast<int>(paint.rcPaint.left) / scale, 0, screen_width);
            const int right = std::clamp(
                (static_cast<int>(paint.rcPaint.right) + scale - 1) / scale, left, screen_width);
            std::array<std::uint16_t, screen_width> row{};
            std::array<std::uint32_t, screen_width> rgb_row{};
            for (int y = first; y < last && left < right; ++y) {
                render_row(state, y, row.data());
                for (int x = left; x < right; ++x) {
                    rgb_row[x] = preview_rgb(row[x]);
                }
                StretchDIBits(dc, left * scale, y * scale, (right - left) * scale, scale, left, 0,
                              right - left, 1, rgb_row.data(), &dib_, DIB_RGB_COLORS, SRCCOPY);
            }
        } else {
            FillRect(dc, &paint.rcPaint, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(240, 240, 240));
            const auto line = [dc](int y, const wchar_t *text) {
                TextOutW(dc, 40, y, text, static_cast<int>(std::wcslen(text)));
            };
            line(42, setup_ == Setup::choose ? L"Choose a simulator password"
                                             : L"Confirm the simulator password");
            std::array<wchar_t, LockInput::capacity + 1> mask{};
            std::fill_n(mask.begin(), setup_input().value().size(), L'*');
            line(114, mask.data());
            line(175, setup_status_);
            SetStretchBltMode(dc, COLORONCOLOR);
            std::array<std::uint16_t, screen_width> row{};
            std::array<std::uint32_t, screen_width> rgb_row{};
            for (int y = 117; y < screen_height; ++y) {
                if (y * scale >= paint.rcPaint.bottom || (y + 1) * scale <= paint.rcPaint.top) continue;
                render_setup_footer_row(credential_.valid, y, row.data(), flow_.accent_index());
                for (int x = 0; x < screen_width; ++x) rgb_row[x] = preview_rgb(row[x]);
                StretchDIBits(dc, 0, y * scale, client_width, scale, 0, 0, screen_width, 1,
                              rgb_row.data(), &dib_, DIB_RGB_COLORS, SRCCOPY);
            }
        }
        EndPaint(window, &paint);
        if (power_.manager().transfers_allowed()) {
            power_.manager().presented(GetTickCount64());
            update_power_caption(window);
        }
    }

    std::filesystem::path path_ = credential_path();
    Credential credential_;
    SimCard card_;
    WindowsNetwork network_;
    basalt::preview::DemoWifi demo_wifi_;
    WifiInspector inspector_;
    preview::DemoBle demo_ble_;
    BleInspector ble_inspector_{demo_ble_};
    DemoAudio audio_;
    DemoMotion demo_motion_;
    SensorManager sensors_{demo_motion_};
    AuxiliaryControls auxiliary_{&ble_inspector_,&audio_,&sensors_};
    WindowsSshClient ssh_;
    WindowsHistoryStore history_{path_.empty() ? std::filesystem::path{} :
                                 path_.parent_path() / L"preview-history.bin"};
    WindowsThemeStore theme_{path_.empty() ? std::filesystem::path{} : path_.parent_path()};
    WindowsSettingsStore settings_{path_.empty() ? std::filesystem::path{} : path_.parent_path()};
    WindowsPowerStore energy_store_{path_.empty() ? std::filesystem::path{} : path_.parent_path()};
    PreviewPower power_{energy_store_};
    EventLog journal_{GetTickCount64()};
    LockFlow flow_{verify_current, &path_, Card{card_}, true, &network_, &ssh_, &history_};
    TerminalView painted_terminal_view_ = TerminalView::live;
    LockInput chosen_;
    LockInput confirmation_;
    Setup setup_ = Setup::none;
    const wchar_t *setup_status_ = L"";
    LockOverlay overlay_ = LockOverlay::none;
    bool control_pending_ = false;
    WelcomeArt art_;
    std::optional<std::uint64_t> armed_deadline_;
    std::wstring shown_power_caption_;
    int simulated_battery_index_ = 0;
    bool clock_timer_active_ = false;
    WPARAM wake_key_ = 0, held_arrow_ = 0;
    KeyRepeat arrow_repeat_;
    LockScreen repeat_screen_{};
    unsigned repeat_modifiers_ = 0;
    bool focused_ = false, utility_timer_active_ = false;
    SystemClock system_clock_{[]() noexcept -> std::int64_t { return std::time(nullptr); }};
    std::array<char, 6> clock_{};
    std::array<char, 24> date_{};
    std::optional<UiState> painted_state_;
    BITMAPINFO dib_{};
};

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto *create = reinterpret_cast<const CREATESTRUCTW *>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto *preview = reinterpret_cast<Preview *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return preview ? preview->dispatch(window, message, wparam, lparam)
                   : DefWindowProcW(window, message, wparam, lparam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int show) {
    SetProcessDPIAware();
    WNDCLASSW type{};
    type.lpfnWndProc = window_proc;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    type.lpszClassName = window_class;
    if (!RegisterClassW(&type)) {
        return 1;
    }

    Preview preview(welcome_option(args));
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT size{0, 0, client_width, client_height};
    if (!AdjustWindowRect(&size, style, FALSE)) {
        return 1;
    }
    const HWND window = CreateWindowExW(
        0, window_class, L"BasaltOS Preview", style, CW_USEDEFAULT, CW_USEDEFAULT,
        size.right - size.left, size.bottom - size.top, nullptr, nullptr, instance, &preview);
    if (!window) {
        return 1;
    }
    ShowWindow(window, show);
    MSG message{};
    BOOL result;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        // Before translating, so a wake keystroke cannot ever enqueue WM_CHAR.
        if (message.hwnd == window && preview.consume_idle_key(message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
        if (message.hwnd == window) preview.observe_dispatched_key(message);
    }
    return result < 0 ? 1 : static_cast<int>(message.wParam);
}
