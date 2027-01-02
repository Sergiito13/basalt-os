#pragma once

#include "basalt/card.hpp"
#include "basalt/reading_font.hpp"
#include "basalt/appearance.hpp"
#include "basalt/history_store.hpp"
#include "basalt/event_log.hpp"
#include "basalt/app_requirements.hpp"
#include "basalt/network_diagnostics.hpp"
#include "basalt/ssh_client.hpp"
#include "basalt/shell_search.hpp"
#include "basalt/shell_tools.hpp"
#include "basalt/system_clock.hpp"

#include <array>

namespace basalt {

struct SystemControls {
    int brightness = 100;
    bool simulated = false;
    bool power_control_unavailable = false;
    bool clock_service_registered = false;
    int (*battery_mv)() noexcept = nullptr;
    std::uint64_t (*monotonic_ms)() noexcept = nullptr;
    // Mutually exclusive legacy civil provider and runtime-owned Basalt clock.
    union {
        std::int64_t (*utc_seconds)() noexcept = nullptr;
        SystemClock *system_clock;
    };
    SystemClock *clock() const noexcept { return clock_service_registered ? system_clock : nullptr; }
    const char *(*firmware_version)() noexcept = nullptr;
    void (*reboot)() noexcept = nullptr;
    bool (*temperature_tenths)(int &) noexcept = nullptr;
    ThemeStore *theme_store = nullptr;
    Appearance appearance{};
    const EventLog *event_log = nullptr;
    DegradedMode degraded{};
    HardwareCapabilities hardware{};
    AppMemoryAdmission memory_admission{};
    RequirementCheck admission(AppRequirement required, AppMemoryBudget budget) const noexcept {
        const auto result = requirements(required);
        if (!result.allowed || memory_admission.allows(budget)) return result;
        return {RequirementResource::memory, CapabilityState::pending, false};
    }
    RequirementCheck document_admission() const noexcept {
        return admission(AppRequirement::documents, document_app_memory);
    }
    RequirementCheck requirements(AppRequirement required) const noexcept {
        return check_app_requirement(required, degraded, hardware, monotonic_ms != nullptr);
    }
    bool documents_allowed() const noexcept {
        return requirements(AppRequirement::documents).allowed;
    }
};

enum class ShellOutput { welcome, mascot, cleared, listing, help, commands, unknown, text, error };

class Shell {
  public:
    static constexpr int capacity = 56, visible_input = 32, history_limit = 16, rows = 6, columns = 34;
    enum class Icon { none, file, directory };
    struct Line {
        std::array<char, columns + 1> value{};
        Icon icon = Icon::none;
    };
    constexpr Shell(Card card = {}, SystemControls *system = nullptr,
                    NetworkDiagnostics *network = nullptr, SshClient *ssh = nullptr,
                    HistoryStore *history_store = nullptr) noexcept
        : card_(card), system_(system), network_(network), ssh_(ssh), history_store_(history_store) {}

    static constexpr int scrollback_limit = 48, scrollback_visible = 8;
    enum class HistoryInk : unsigned char { output, command, error };
    struct VisualLine {
        std::array<char, columns + 1> value{};
        HistoryInk ink = HistoryInk::output;
    };
    static_assert(sizeof(VisualLine) == columns + 2);
    static constexpr int output_rows(ReadingFont font) noexcept {
        return font == ReadingFont::large ? 7 : scrollback_visible;
    }
    bool scroll_output(bool older, ReadingFont = ReadingFont::compact) noexcept;
    bool follow_output() noexcept;
    bool viewing_output() const noexcept { return scroll_offset_ != 0; }
    int scrollback_size() const noexcept { return scroll_count_; }
    int scrollback_first(ReadingFont = ReadingFont::compact) const noexcept;
    int scrollback_end() const noexcept { return scroll_count_ - scroll_offset_ + (viewing_output() ? 1 : 0); }
    const VisualLine* scrollback_line(int index) const noexcept;
    const char *input() const noexcept { return input_.data(); }
    const char *submitted() const noexcept { return submitted_.data(); }
    int length() const noexcept { return length_; }
    int cursor() const noexcept { return cursor_; }
    int first_visible() const noexcept { return first_visible_; }
    ShellOutput output() const noexcept { return output_; }
    const auto &lines() const noexcept { return lines_; }
    const Appearance &appearance() const noexcept;
    bool set_start_directory(std::string_view path) noexcept;
    HistoryStore::Read restore_saved_history() noexcept;
    bool has_history_store() const noexcept { return history_store_ != nullptr; }
    bool clear_saved_history() noexcept { return history_store_ && erase_persistence(); }
    void storage_lost() noexcept;
    const char *cwd() const noexcept { return cwd_.data(); }
    bool paging() const noexcept { return utility_more_ || interface_page_ || (paging_ && (!catalogue() || !length_)); }
    void cancel_page() noexcept;
    bool utility_pending() const noexcept { return sleeping_ || tools_.active(); }
    bool utility_running() const noexcept { return sleeping_ || (tools_.active() && !utility_more_); }
    bool integrity_pending() const noexcept { return tools_.integrity_active(); }
    bool poll_utility() noexcept;
    void cancel_utility() noexcept;
    bool ping_pending() const noexcept { return ping_pending_; }
    bool poll_network() noexcept;
    void cancel_ping() noexcept;
    bool ssh_active() const noexcept { return ssh_active_; }
    bool poll_ssh() noexcept;
    void cancel_ssh() noexcept;
    bool confirming_remove() const noexcept { return remove_path_[0] != 0; }
    bool confirming_create() const noexcept {
        return confirming_remove() && (pending_write_==Card::Write::mkdir || pending_write_==Card::Write::touch);
    }
    const Card::Path &edit_path() const noexcept { return modal_path_; }
    const Card::Path &view_path() const noexcept { return modal_path_; }
    void cancel_remove() noexcept;
    bool searching() const noexcept { return search_.active(); }
    bool poll_text() noexcept;
    void cancel_search() noexcept;
    bool confirming_poweroff() const noexcept { return power_pending_ || reboot_pending_; }
    void cancel_poweroff() noexcept;

    bool type(char16_t ch) noexcept;
    bool backspace() noexcept;
    bool move(bool right) noexcept;
    bool complete() noexcept;

    bool move_boundary(bool end) noexcept;
    bool move_word(bool right) noexcept;
    bool erase_word(bool right) noexcept;

    static constexpr int history_query_limit = 32;
    bool history_search(bool older = true) noexcept;
    bool cancel_history_search() noexcept;
    bool accept_history_search() noexcept;
    bool history_search_active() const noexcept { return history_search_active_; }
    const char* history_query() const noexcept { return history_query_.data(); }
    const char* history_match() const noexcept;
    int history_size() const noexcept { return count_; }
    bool history_enabled() const noexcept { return history_enabled_; }
    bool history_persistent() const noexcept { return history_persistent_; }

    struct CommandHit {
        const char* name = nullptr;
        const char* alternate = nullptr;
        const char* summary = nullptr;
        const char* arguments = nullptr;
        const char* example = nullptr;
    };
    static int catalogue_count() noexcept;
    static CommandHit catalogue_hit(int index) noexcept;
    static constexpr int palette_rows = 5;
    bool open_palette() noexcept;
    bool close_palette() noexcept;
    bool move_palette(int delta) noexcept;
    bool accept_palette() noexcept;
    bool palette_active() const noexcept { return palette_selected_ != 255; }
    int palette_selected() const noexcept { return palette_active() ? palette_selected_ : -1; }
    int palette_count() const noexcept { return palette_count_; }
    const char* palette_query() const noexcept { return history_query(); }
    CommandHit palette_hit(int index) const noexcept;

    static constexpr int suggestion_limit = 4;
    static constexpr unsigned suggestion_scan_limit = 256;
    int suggestion_count() const noexcept { return suggestion_count_; }
    int suggestion_selected() const noexcept { return suggestion_selected_; }
    bool more_suggestions() const noexcept { return suggestion_more_; }
    bool has_suggestion_prefix() const noexcept { return suggestion_common_ != 0; }
    const char* suggestion(int index) const noexcept {
        return index >= 0 && index < suggestion_count_ ? suggestions_[index].data() : "";
    }
    bool move_suggestion(bool down) noexcept;
    bool accept_suggestion() noexcept;
    bool dismiss_suggestions() noexcept;

    void reset() noexcept;
    void show(ShellOutput output) noexcept;

    void clear() noexcept;
    bool recall(bool older) noexcept;
    NetSnapshot net_snapshot() noexcept { return network_ ? network_->snapshot() : NetSnapshot{}; }
    enum class Result { unchanged, redraw, exit, lock, open_files, open_editor, open_viewer, open_monitor, open_net_diag, power_off };
    Result submit() noexcept;

  private:
    struct Completion;
    void follow_cursor() noexcept;
    bool apply_completion(int start, int end, std::string_view) noexcept;
    void archive_output() noexcept;
    void archive_command(std::string_view) noexcept;
    void record_line(std::string_view, HistoryInk) noexcept;
    void reset_input_and_output() noexcept;
    void print(std::string_view text) noexcept;
    void fail(Card::Error error) noexcept;
    void search_page() noexcept;
    void show_interfaces(std::size_t offset) noexcept;
    void show_hex(const Card::Path &, std::uint64_t offset) noexcept;
    void tail_file(const Card::Path &, std::uint64_t size) noexcept;
    void show_file(const Card::Path &, std::uint64_t offset, int rows, bool paginate) noexcept;
    bool catalogue() const noexcept {
        return output_ == ShellOutput::help || output_ == ShellOutput::commands;
    }
    void show_catalogue(std::size_t first) noexcept;
    void next_utility_page() noexcept;
    bool execute_utility(std::string_view verb, std::string_view args) noexcept;
    bool execute_identity(std::string_view verb, std::string_view args) noexcept;
    bool theme_command(std::string_view args) noexcept;
    bool local_command(std::string_view verb, std::string_view args) noexcept;
    const char* local_alias(std::string_view word) const noexcept;
    const char* local_value(std::string_view word) const noexcept;
    void execute(std::string_view verb, std::string_view args, std::string_view source) noexcept;
    void show_free_space(Line &line) noexcept;
    void show_system_info() noexcept;
    void show_status() noexcept;
    void execute_text_window(std::string_view verb, std::string_view args, std::string_view source) noexcept;
    void execute_search(std::string_view verb, std::string_view args, std::string_view source) noexcept;
    void execute_file_change(std::string_view verb, std::string_view args) noexcept;
    void show_command_help(std::string_view name) noexcept;
    void show_history(std::string_view args) noexcept;
    void show_events(std::string_view args) noexcept;
    void execute_path(std::string_view verb, std::string_view path) noexcept;
    void list_directory(const Card::Path &resolved, bool long_list) noexcept;
    using Input = std::array<char, capacity + 1>;
    int word_boundary(bool right) const noexcept;
    const Input& history_at(int offset) const noexcept;
    void wipe_history() noexcept;
    void remember(std::string_view) noexcept;
    void refresh_history_match(bool newest, bool older) noexcept;
    void record_persistent(std::string_view) noexcept;
    void enable_persistence() noexcept;
    bool erase_persistence() noexcept;
    bool history_control(std::string_view) noexcept;
    Input input_{}, submitted_{}, draft_{};
    std::array<Input, suggestion_limit> suggestions_{};
    unsigned char suggestion_count_ = 0, suggestion_selected_ = 0, suggestion_common_ = 0;
    unsigned char suggestion_begin_ = 0, suggestion_end_ = 0;
    bool suggestion_more_ = false;
    std::array<Input, history_limit> history_{};
    int length_ = 0, cursor_ = 0, first_visible_ = 0, draft_cursor_ = 0;
    int count_ = 0, offset_ = 0, history_next_ = 0;
    ShellOutput output_ = ShellOutput::welcome;
    std::array<Line, rows> lines_{};
    std::array<VisualLine, scrollback_limit> scrollback_{};
    unsigned char scroll_next_ = 0, scroll_count_ = 0, scroll_offset_ = 0;
    bool recorded_command_ = false;
    Card card_;
    SystemControls *system_;
    NetworkDiagnostics *network_;
    SshClient *ssh_;

    HistoryStore *history_store_;
    std::array<char, history_query_limit + 1> history_query_{};
    std::array<std::uint8_t, HistoryStore::slots> history_ids_{};
    unsigned char history_query_size_ = 0, history_match_ = 0, history_id_count_ = 0;
    // The palette and history search share one query buffer; never open both.
    std::uint8_t palette_selected_ = 255, palette_count_ = 0;
    void refresh_palette() noexcept;
    bool history_search_active_ = false, history_enabled_ = true;
    bool history_persistent_ = false, history_io_error_ = false;
    bool ssh_active_ = false;
    bool ping_pending_ = false, interface_page_ = false;
    std::size_t interface_offset_ = 0;
    IPv4 ping_target_{};
    std::uint16_t ping_timeout_ = 750;
    std::uint8_t ping_count_ = 1, ping_sent_ = 0, ping_received_ = 0;
    Card::Path cwd_{'/'}, page_path_{}, remove_path_{}, modal_path_{};
    Card::Write pending_write_ = Card::Write::remove;
    std::uint64_t next_offset_ = 0;
    bool paging_ = false, hex_page_ = false, power_pending_ = false;
    static constexpr unsigned local_name = 12, local_value_limit = 24;
    struct AliasSlot { std::array<char, local_name + 1> name{}; const char *target = nullptr; };
    struct VarSlot { std::array<char, local_name + 1> name{}; std::array<char, local_value_limit + 1> value{}; };
    std::array<AliasSlot, 6> aliases_{};
    std::array<VarSlot, 4> variables_{};
    ShellSearch search_{};
    ShellTools tools_{};
    ShellTools::Row utility_next_{};
    std::uint64_t sleep_start_ = 0, sleep_length_ = 0;
    unsigned utility_rows_ = 0;
    bool sleeping_ = false, utility_more_ = false, reboot_pending_ = false;
};

} // namespace basalt
