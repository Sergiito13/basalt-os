#include "basalt/boot_progress.hpp"
#include "basalt/lock_flow.hpp"
#include "preview_power.hpp"
#include "preview_state.hpp"
#include "sim_card.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <string_view>

using namespace basalt;
using namespace basalt::preview;
namespace {
using K = LockKey;
using S = LockScreen;
using State = Card::StorageState;
std::uint64_t clock_ms = 100;
unsigned cycle = 0;
std::uint64_t now() noexcept { return clock_ms; }
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "cycle %u line %d: %s\n", cycle, __LINE__, #x); return false; } } while (false)

struct Settings final : SettingsStore {
    Record record{};
    unsigned writes = 0;
    Settings() {
        SettingsValues value{};
        value.auto_lock = AutoLock::minute1;
        value.quick_lock = true;
        value.unlock_destination = UnlockDestination::terminal;
        record = encode(value);
    }
    Read read(Record &out) noexcept override { out = record; return Read::ready; }
    bool write(const Record &next) noexcept override { ++writes; record = next; return true; }
};

struct Checkpoint final : PowerStore {
    Record record{};
    Read state = Read::missing;
    unsigned attempts = 0, writes = 0;
    bool fail = false;
    Read read(Record &out) noexcept override { if (state == Read::ready) out = record; return state; }
    bool write(const Record &next) noexcept override {
        ++attempts;
        if (fail) return false;
        record = next;
        state = Read::ready;
        ++writes;
        return true;
    }
};

// Counting adapter around the same RAM provider used by the desktop and Studio.
// It counts actual I/O calls; changing the synthetic medium is not application I/O.
struct TrackingCard final : Card::Provider {
    SimCard card{8ull * 1024 * 1024 * 1024};
    mutable unsigned reads = 0, stats = 0, lists = 0, metadata = 0;
    mutable std::size_t largest_read = 0;
    unsigned writes = 0, ejections = 0, reconnects = 0;
    bool mounted() const noexcept override { return card.mounted(); }
    State storage_state() const noexcept override { return card.storage_state(); }
    Card::Error stat(const char *p, Card::Info &out) const noexcept override { ++stats; return card.stat(p,out); }
    Card::Error list(const char *p, Card::Visit v, void *ctx) const noexcept override { ++lists; return card.list(p,v,ctx); }
    Card::Error read(const char *p, std::uint64_t offset, char *out, std::size_t cap, std::size_t &count) const noexcept override {
        ++reads; largest_read = std::max(largest_read, cap); return card.read(p,offset,out,cap,count);
    }
    Card::Error space(Card::Space &out) const noexcept override { ++metadata; return card.space(out); }
    Card::Error eject() noexcept override { ++ejections; return card.eject(); }
    Card::Error reconnect() noexcept override { ++reconnects; return card.reconnect(); }
    Card::Error mutate(Card::Write op, const char *from, const char *to) noexcept override {
        ++writes; return card.mutate(op,from,to);
    }
    bool writable_editor() const noexcept override { return true; }
    Card::Error replace_text(const char *p, std::string_view text) noexcept override {
        ++writes; return card.replace_text(p,text);
    }
    Card::Error append_note(std::string_view text) noexcept override { ++writes; return card.append_note(text); }
    unsigned accesses() const noexcept { return reads + stats + lists + metadata; }
};

struct Rig {
    Settings settings;
    Checkpoint durable;
    TrackingCard media;
    EventLog journal{clock_ms};
    LockFlow flow{[](const void *, std::u16string_view pin) noexcept { return pin == u"ok"; },
        nullptr, Card{media}, true};
    PreviewPower power{durable};
    MediaDiagnostic diagnostic = MediaDiagnostic::ready;
    unsigned samples = 0;

    static void probe(void *ctx, ResourceSample &out) noexcept {
        auto &r = *static_cast<Rig *>(ctx);
        ++r.samples;
        out.sd_mounted = r.media.mounted() ? ResourceSample::State::yes : ResourceSample::State::no;
        Card::Space info{};
        if (r.media.space(info) == Card::Error::none) { out.sd_free = info.free; out.sd_total = info.total; }
    }

    void start(bool safe = false) noexcept {
        flow.set_clocks(now,nullptr);
        flow.set_event_log(&journal);
        flow.set_monitor_probe(ResourceMonitor::Source::windows, probe, this);
        flow.load_settings(settings,safe);
        power.load(clock_ms);
    }

    // Same ordering as desktop preview/BSF4: automatic lock before the
    // energy wake decision, and no document action on the first wake key.
    bool consume_wake() noexcept {
        flow.poll_auto_lock();
        power.manager().update(clock_ms);
        return power.manager().activity(clock_ms);
    }
    bool key(K key) noexcept { return consume_wake() || flow.press(key); }
    bool type(char16_t ch) noexcept { return consume_wake() || flow.type(ch); }
    bool run(std::u16string_view text) noexcept {
        for (auto ch : text) if (!type(ch)) return false;
        return key(K::enter);
    }
    void advance(std::uint64_t elapsed) noexcept {
        clock_ms += elapsed;
        flow.poll_auto_lock();
        power.manager().update(clock_ms);
        if (power.manager().transfers_allowed()) {
            flow.poll_network();
            flow.poll_viewer();
            flow.poll_app();
            flow.poll_monitor(static_cast<std::uint32_t>(clock_ms));
        }
    }
    void sample_storage() noexcept {
        clock_ms += ResourceMonitor::interval_ms;
        flow.poll_monitor(static_cast<std::uint32_t>(clock_ms));
    }
    void present(bool present, bool replacement = false) noexcept {
        const auto old = diagnostic;
        media.card.set_present(present);
        if (present && replacement)
            media.card.replace_text("/sd/docs/nota.txt", "NUEVA\n");
        flow.storage_changed(media.mounted());
        diagnostic = media.storage_state() == State::ejected ? MediaDiagnostic::ejected :
            media.mounted() ? MediaDiagnostic::ready : MediaDiagnostic::mount_unavailable;
        journal.observe_media(old,diagnostic,clock_ms);
        flow.observe_media_health(diagnostic);
    }
};

bool black_frame(const Rig &r) {
    auto state = ui_state(r.flow);
    if (r.power.manager().off()) state.screen = Screen::powered_off;
    std::array<std::uint16_t, screen_width + 2> pixels{};
    for (int y = 0; y < screen_height; ++y) {
        pixels.front() = pixels.back() = 0x7ab5;
        render_row(state,y,pixels.data()+1);
        CHECK(pixels.front() == 0x7ab5 && pixels.back() == 0x7ab5);
        CHECK(std::all_of(pixels.begin()+1,pixels.end()-1,[](auto color) { return color == 0; }));
    }
    return true;
}

bool sleep_draft() {
    clock_ms = 100;
    Rig r;
    r.start();
    CHECK(r.run(u"ok") && r.flow.screen() == S::terminal);
    CHECK(r.run(u"edit /sd/docs/nota.txt") && r.flow.screen() == S::editor && r.flow.editor().ready());
    CHECK(r.type(u'Q') && r.flow.editor().dirty() && r.flow.editor().content() == "QHola desde Basalt.");
    CHECK(r.key(K::sessions) && r.key(K::enter) && r.flow.screen() == S::apps);
    CHECK(r.key(K::enter) && r.run(u"6*7") && r.flow.app_lifecycle().foreground(AppId::calculator));
    const auto frozen = r.media.accesses();
    constexpr unsigned rounds = 128;
    for (cycle = 0; cycle < rounds; ++cycle) {
        r.advance(30000);
        CHECK(r.power.manager().state() == PowerState::idle_short && !r.power.manager().transfers_allowed());
        r.advance(30000);
        CHECK(r.flow.screen() == S::lock && !r.flow.session_view().enabled);
        if (cycle % 8 == 0) { r.present(false); r.present(true,true); }
        r.advance(60000);
        CHECK(r.power.manager().state() == PowerState::idle_long && r.flow.screen() == S::lock);
        CHECK(r.media.accesses() == frozen && !r.media.writes && !r.settings.writes);
        if (cycle == 0 || cycle == rounds-1) CHECK(black_frame(r));
        // 'x' must only wake, never be appended to the authentication input.
        CHECK(r.type(u'x') && r.power.manager().state() == PowerState::active && r.flow.screen() == S::lock);
        CHECK(r.run(u"wrong") && r.flow.screen() == S::lock);
        CHECK(r.run(u"ok") && r.flow.screen() == S::app_tool && r.flow.app_lifecycle().foreground(AppId::calculator));
        CHECK(std::string_view(r.flow.apps().result()) == "42");
        CHECK(r.key(K::sessions) && r.key(K::enter) && r.flow.screen() == S::editor);
        CHECK(r.flow.editor().dirty() && !r.flow.editor().writable() && r.flow.editor().content() == "QHola desde Basalt.");
        CHECK(r.key(K::commands) && r.flow.editor().mode() == TextEditor::Mode::edit && !r.media.writes);
        CHECK(r.key(K::sessions) && r.key(K::enter) && r.flow.screen() == S::app_tool);
        CHECK(r.power.manager().measurement(clock_ms).wakes == cycle+1);
    }
    CHECK(r.media.accesses() == frozen && !r.media.writes && !r.durable.attempts);
    CHECK(r.journal.size() == EventLog::capacity && r.journal.overwritten() > 0);
    for (std::size_t i = 1; i < r.journal.size(); ++i)
        CHECK(r.journal.newest(i-1)->seconds >= r.journal.newest(i)->seconds);
    std::printf("%u cross-system sleep/lock/wake cycles; 16 media replacements; no additional media I/O or writes; %u event records overwritten; max read %zu B; draft and app result retained\n", rounds, r.journal.overwritten(), r.media.largest_read);
    return true;
}

bool storage_sleep() {
    clock_ms = 100;
    cycle = 0;
    Rig r;
    r.start();
    CHECK(r.run(u"ok") && r.run(u"monitor") && r.flow.screen() == S::monitor);
    CHECK(r.key(K::down) && r.key(K::commands));
    r.sample_storage();
    CHECK(r.flow.storage().valid() && r.key(K::enter) && r.flow.storage().confirming());
    r.advance(60000);
    CHECK(r.flow.screen() == S::lock && !r.flow.storage().active() && !r.flow.storage().confirming());
    const auto first = r.media.accesses();
    r.present(false);
    r.advance(60000);
    CHECK(r.power.manager().off() && r.media.accesses() == first && !r.media.ejections);
    CHECK(r.key(K::enter) && r.flow.screen() == S::lock && r.run(u"ok") && r.flow.screen() == S::monitor);
    CHECK(r.key(K::commands));
    r.sample_storage();
    CHECK(r.flow.storage().state() == State::unavailable && !r.flow.storage().valid());
    r.present(true);
    r.sample_storage();
    CHECK(r.flow.storage().state() == State::mounted && r.flow.storage().valid());
    r.media.card.set_cleanup_fault(true);
    CHECK(r.key(K::enter) && r.flow.storage().confirming() && r.key(K::enter));
    CHECK(r.media.storage_state() == State::cleanup_pending && !r.flow.storage().valid() && r.media.ejections == 1);
    r.advance(120000);
    CHECK(r.flow.screen() == S::lock && r.power.manager().off());
    const auto pending = r.media.accesses();
    r.present(false); r.present(true);
    CHECK(r.media.storage_state() == State::cleanup_pending && !r.media.reconnects && r.media.accesses() == pending);
    CHECK(r.type(u'x') && r.run(u"ok") && r.flow.screen() == S::monitor);
    CHECK(r.key(K::commands));
    r.sample_storage();
    CHECK(r.flow.storage().state() == State::cleanup_pending && !r.flow.storage().valid());
    CHECK(r.key(K::enter) && r.media.storage_state() == State::cleanup_pending && r.media.ejections == 2);
    r.media.card.set_cleanup_fault(false);
    CHECK(r.key(K::enter) && r.media.storage_state() == State::ejected && r.media.ejections == 3 && !r.media.reconnects);
    r.present(false); r.present(true);
    CHECK(r.media.storage_state() == State::ejected && !r.media.reconnects);
    CHECK(r.key(K::enter) && r.media.storage_state() == State::mounted && r.media.reconnects == 1);
    r.sample_storage();
    CHECK(r.flow.storage().valid() && !r.media.writes && !r.settings.writes);
    std::puts("Confirmation cancelled by lock; failed cleanup retained across sleep and reinsertion; explicit retry and reconnect only");
    return true;
}

bool checkpoint_restart() {
    clock_ms = 100;
    cycle = 0;
    Rig r;
    r.start();
    CHECK(r.run(u"ok") && r.run(u"edit /sd/docs/nota.txt") && r.type(u'Q'));
    r.durable.fail = true;
    auto &m = r.power.manager();
    CHECK(m.sample_battery(5,clock_ms) && m.pending_shutdown() == ShutdownReason::battery);
    r.flow.update_battery_percent(5);
    CHECK(!r.power.checkpoint(ResumeHint::lock,clock_ms) && m.state() == PowerState::active && m.checkpoint_failed());
    CHECK(r.flow.editor().dirty() && r.flow.editor().content() == "QHola desde Basalt." && r.durable.attempts == 1 && !r.durable.writes);
    CHECK(m.sample_battery(30,clock_ms) && !m.checkpoint_failed());
    r.flow.update_battery_percent(30);
    r.durable.fail = false;
    CHECK(m.request_shutdown(ShutdownReason::requested,clock_ms) && r.power.checkpoint(ResumeHint::lock,clock_ms) && m.off());
    CHECK(black_frame(r) && r.flow.editor().dirty() && r.durable.writes == 1 && !r.media.writes);
    r.advance(120000);
    CHECK(r.flow.screen() == S::lock && m.off() && r.type(u'x') && r.run(u"ok") && r.flow.screen() == S::editor);
    CHECK(r.flow.editor().dirty() && r.flow.editor().content() == "QHola desde Basalt." && !r.media.writes);
    // A real process/cold reboot does not restore authenticated RAM or drafts.
    PowerSaved saved{};
    CHECK(PowerStore::decode(r.durable.record,saved) && saved.checkpoint && saved.resume == ResumeHint::lock);
    Rig fresh;
    fresh.durable.record = r.durable.record;
    fresh.durable.state = PowerStore::Read::ready;
    fresh.start();
    CHECK(fresh.flow.screen() == S::lock && !fresh.flow.editor().dirty() && !fresh.flow.session_view().enabled);
    CHECK(fresh.power.manager().state() == PowerState::active && !fresh.durable.writes && !fresh.settings.writes);
    CHECK(fresh.run(u"ok") && fresh.flow.screen() == S::terminal);
    CHECK(fresh.run(u"edit /sd/docs/nota.txt") && fresh.flow.editor().content() == "Hola desde Basalt.");
    CHECK(!fresh.flow.editor().dirty() && !fresh.media.writes);
    std::puts("Failed critical battery checkpoint retains RAM; simulated wake retains draft; cold restart authenticates, no draft is falsely persisted");
    return true;
}

bool degraded_critical() {
    clock_ms = 100;
    cycle = 0;
    Rig r;
    r.start();
    CHECK(r.run(u"ok") && r.run(u"ver /sd/largo.txt") && r.flow.screen() == S::viewer);
    for (unsigned i = 0; i < 10 && r.flow.viewer().busy(); ++i) r.flow.poll_viewer();
    CHECK(!r.flow.viewer().busy() && std::string_view(r.flow.viewer().row(0)) == "Uno");
    CHECK(r.key(K::sessions) && r.key(K::enter) && r.flow.screen() == S::apps);
    CHECK(r.key(K::enter) && r.run(u"6*7") && r.flow.app_lifecycle().foreground(AppId::calculator));
    auto &m = r.power.manager();
    m.set_critical(CriticalTask::serial, true, clock_ms);
    const auto frozen = r.media.accesses();
    r.advance(120000);
    // Inhibiting sleep must never inhibit authentication or run parked media.
    CHECK(m.inhibited() && m.state() == PowerState::active && r.flow.screen() == S::lock);
    CHECK(!m.request_shutdown(ShutdownReason::requested, clock_ms));
    CHECK(r.flow.observe_memory_margin(diagnostic_heap_critical));
    CHECK(r.flow.observe_wifi_health(true));
    r.present(false);
    CHECK(r.media.accesses() == frozen && !r.media.writes && !r.flow.session_view().enabled);
    m.set_critical(CriticalTask::serial, false, clock_ms);
    CHECK(!m.inhibited());
    r.advance(29999);
    CHECK(m.state() == PowerState::active && r.flow.screen() == S::lock);
    r.advance(1);
    CHECK(m.state() == PowerState::idle_short);
    r.advance(90000);
    CHECK(m.state() == PowerState::idle_long && black_frame(r));
    r.present(true, true);
    CHECK(r.type(u'x') && r.run(u"ok") && r.flow.screen() == S::app_tool);
    CHECK(std::string_view(r.flow.apps().result()) == "42");
    CHECK(r.media.accesses() == frozen);
    CHECK(r.key(K::sessions) && r.flow.session_view().workspace == WorkspaceSession::terminal);
    CHECK(r.key(K::enter) && r.flow.screen() == S::terminal && !*r.flow.viewer().row(0));
    CHECK(r.run(u"ver /sd/largo.txt") && r.flow.screen() == S::terminal);
    CHECK(r.flow.observe_memory_margin(diagnostic_heap_warn) && r.flow.observe_wifi_health(false));
    CHECK(r.run(u"ver /sd/docs/nota.txt") && r.flow.screen() == S::viewer);
    for (unsigned i = 0; i < 10 && r.flow.viewer().busy(); ++i) r.flow.poll_viewer();
    CHECK(!r.flow.viewer().busy() && std::string_view(r.flow.viewer().row(0)) == "NUEVA" && !r.media.writes);
    CHECK(r.flow.degraded_mode().mask() == 0 && !r.settings.writes && !r.durable.attempts);
    std::puts("Critical hold never bypasses lock; simultaneous RAM/media/Wi-Fi degradation invalidates parked view without I/O; offline tool survives and new media opens after recovery");
    return true;
}

bool endurance() {
    // Cross the 32-bit monitor clock boundary while the 64-bit session clock
    // remains monotonic. Each round tears down the old owners, not just parks them.
    constexpr std::uint64_t origin = 0xfffffff0ull;
    constexpr unsigned rounds = 384;
    clock_ms = origin;
    Rig r;
    CHECK(r.media.card.replace_text("/sd/largo.txt",std::string(1024,'a')) == Card::Error::none);
    r.start();
    CHECK(r.run(u"ok") && r.flow.screen() == S::terminal);
    unsigned wakes = 0, replacements = 0, holds = 0;
    for (cycle = 0; cycle < rounds; ++cycle) {
        const auto initial = replacements ? "NUEVA\n" : "Hola desde Basalt.";
        CHECK(r.run(u"edit /sd/docs/nota.txt") && r.flow.screen() == S::editor);
        CHECK(r.flow.editor().ready() && r.flow.editor().content() == initial);
        CHECK(r.type(u'Q') && r.flow.editor().dirty());
        const auto draft = std::string("Q") + initial;
        CHECK(r.key(K::sessions) && r.key(K::enter) && r.flow.screen() == S::apps);
        CHECK(r.key(K::enter) && r.flow.app_lifecycle().foreground(AppId::calculator));
        CHECK(r.run(u"6*7") && std::string_view(r.flow.apps().result()) == "42");
        const auto frozen = r.media.accesses();
        auto &m = r.power.manager();
        const bool held = cycle % 3 == 0;
        const bool replaced = cycle % 4 == 0;
        if (held) {
            ++holds;
            m.set_critical(CriticalTask::build,true,clock_ms);
            m.set_critical(CriticalTask::serial,true,clock_ms);
            r.advance(60000);
            CHECK(m.inhibited() && m.state() == PowerState::active && r.flow.screen() == S::lock);
            m.set_critical(CriticalTask::build,false,clock_ms);
            CHECK(m.inhibited() && !m.request_shutdown(ShutdownReason::requested,clock_ms));
            m.set_critical(CriticalTask::serial,false,clock_ms);
            CHECK(!m.inhibited());
        } else {
            CHECK(r.key(K::quick_lock) && r.flow.screen() == S::lock);
        }
        if (replaced) {
            r.present(false);
            CHECK(r.flow.observe_memory_margin(diagnostic_heap_critical));
            CHECK(r.flow.observe_wifi_health(true));
            CHECK(r.flow.degraded_mode().mask() == 7);
            r.present(true,true);
            ++replacements;
        }
        r.advance(120000);
        CHECK(m.state() == PowerState::idle_long && !m.transfers_allowed());
        CHECK(r.media.accesses() == frozen && !r.flow.session_view().enabled);
        CHECK(r.type(u'x') && m.state() == PowerState::active && r.flow.screen() == S::lock);
        CHECK(m.measurement(clock_ms).wakes == ++wakes);
        CHECK(r.run(u"wrong") && r.flow.screen() == S::lock);
        CHECK(r.run(u"ok") && r.flow.screen() == S::app_tool);
        CHECK(r.flow.app_lifecycle().foreground(AppId::calculator) && std::string_view(r.flow.apps().result()) == "42");
        if (replaced) {
            CHECK(r.flow.observe_memory_margin(diagnostic_heap_warn) && r.flow.observe_wifi_health(false));
            CHECK(!r.flow.degraded_mode().active());
        }
        CHECK(r.key(K::escape) && r.flow.screen() == S::apps);
        CHECK(!r.flow.app_lifecycle().app() && !*r.flow.apps().input() && !*r.flow.apps().result());
        CHECK(r.key(K::sessions) && r.key(K::enter) && r.flow.screen() == S::editor);
        CHECK(r.flow.editor().dirty() && r.flow.editor().content() == draft);
        if (replaced) CHECK(!r.flow.editor().writable());
        CHECK(r.key(K::escape) && r.flow.editor().mode() == TextEditor::Mode::confirm_exit);
        CHECK(r.key(K::escape) && r.flow.screen() == S::terminal && !r.flow.editor().dirty());
        // New owner can run work; a lock cancels the real pending shell task.
        CHECK(r.run(u"grep ERROR /sd/largo.txt") && r.flow.shell().searching());
        const auto pending = r.media.accesses();
        CHECK(r.key(K::quick_lock) && r.flow.screen() == S::lock && !r.flow.shell().searching());
        CHECK(!r.flow.poll_network() && !r.flow.poll_viewer() && r.media.accesses() == pending);
        CHECK(r.run(u"ok") && r.flow.screen() == S::terminal);
        CHECK(r.run(u"monitor") && r.flow.screen() == S::monitor);
        r.sample_storage();
        CHECK(r.samples == cycle+1 && r.key(K::escape) && r.flow.screen() == S::terminal);
        CHECK(!r.flow.poll_app() && !r.flow.poll_network() && !r.flow.poll_viewer());
        CHECK(!r.media.writes && !r.settings.writes && !r.durable.attempts);
        const auto measure = m.measurement(clock_ms);
        std::uint64_t dwell = 0;
        for (auto elapsed : measure.dwell_ms) dwell += elapsed;
        CHECK(dwell == clock_ms-origin && r.journal.size() <= EventLog::capacity);
    }
    CHECK(clock_ms > 0xffffffffull && r.media.largest_read <= 256);
    CHECK(r.journal.size() == EventLog::capacity && r.journal.overwritten() > 0);
    std::printf("%u teardown/relaunch rounds, %u wakes, %u media replacements, %u dual critical holds, %u cancelled shell tasks, %u monitor samples; %u overwritten events; no writes\n",
        rounds,wakes,replacements,holds,rounds,r.samples,r.journal.overwritten());
    return true;
}
bool recovery_restart() {
    clock_ms = 100;
    cycle = 0;
    BootProgress marker{};
    CHECK(!marker.begin(false) && marker.begin(true));
    Rig r;
    r.durable.state = PowerStore::Read::ready;
    r.durable.record = PowerStore::encode({PowerProfile{},ResumeHint::lock,true});
    r.durable.record[9] ^= 1;
    const auto settings = r.settings.record;
    const auto power_record = r.durable.record;
    r.present(false);
    r.start(true);
    CHECK(r.flow.safe_boot() && r.flow.screen() == S::lock && r.flow.settings_integrity() == ConfigurationIntegrity::crc_valid);
    CHECK(r.power.status() == SettingsStatus::failed && !r.durable.writes);
    CHECK(r.run(u"wrong") && r.flow.screen() == S::lock);
    CHECK(r.run(u"ok") && r.flow.screen() == S::recovery && r.flow.recovery_fault() == RecoveryFault::boot_interrupted);
    CHECK(!r.flow.recovery_can_reset() && !r.flow.session_view().enabled);
    CHECK(r.power.manager().request_shutdown(ShutdownReason::requested,clock_ms));
    CHECK(!r.power.checkpoint(ResumeHint::lock,clock_ms) && r.power.manager().checkpoint_failed() && !r.durable.attempts);
    CHECK(r.key(K::escape) && r.flow.screen() == S::menu && r.flow.safe_boot());
    CHECK(r.key(K::enter) && r.flow.screen() == S::terminal && r.run(u"monitor"));
    CHECK(r.key(K::down) && !r.key(K::commands) && !r.flow.storage().active());
    CHECK(r.settings.record == settings && r.durable.record == power_record && !r.settings.writes && !r.media.writes);
    // Hardware readiness is a separate condition, not inferred from elapsed time.
    CHECK(!BootProgress::session_stable(30000,false) && BootProgress::session_stable(30000,true));
    marker.ready();
    CHECK(!marker.begin(true));
    Rig corrupt;
    corrupt.settings.record[9] ^= 1;
    const auto bad_settings = corrupt.settings.record;
    corrupt.present(false);
    corrupt.start(true);
    CHECK(corrupt.flow.screen() == S::lock && corrupt.flow.settings_integrity() == ConfigurationIntegrity::invalid);
    CHECK(corrupt.run(u"wrong") && corrupt.flow.screen() == S::lock);
    CHECK(corrupt.run(u"ok") && corrupt.flow.screen() == S::recovery &&
          corrupt.flow.recovery_fault() == RecoveryFault::settings_invalid);
    CHECK(!corrupt.flow.storage().active() && corrupt.settings.record == bad_settings &&
          !corrupt.settings.writes && !corrupt.media.writes);
    std::puts("Interrupted boot + corrupt power/settings records + missing media: authenticated recovery, storage controls blocked, stores unchanged");
    return true;
}
} // namespace

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const std::string_view mode(argv[1]);
    bool ok = false;
    if (mode == "sleep-draft") ok = sleep_draft();
    else if (mode == "storage-sleep") ok = storage_sleep();
    else if (mode == "checkpoint") ok = checkpoint_restart();
    else if (mode == "degraded-critical") ok = degraded_critical();
    else if (mode == "recovery") ok = recovery_restart();
    else if (mode == "endurance") ok = endurance();
    else return 2;
    if (ok) std::printf("Host object sizes: LockFlow=%zu StorageManager=%zu PowerManager=%zu UiState=%zu EventLog=%zu bytes\n",
        sizeof(LockFlow),sizeof(StorageManager),sizeof(PowerManager),sizeof(UiState),sizeof(EventLog));
    return ok ? 0 : 1;
}
