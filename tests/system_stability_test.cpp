#include "basalt/lock_flow.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>

using namespace basalt;

namespace {
using K = LockKey;
using S = LockScreen;
unsigned cycle = 0;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "cycle %u, line %d: %s\n", cycle, __LINE__, #expr); return false; } } while (false)

std::uint64_t clock_ms = 100;
std::uint64_t now() noexcept { return clock_ms; }
bool verify(const void *, std::u16string_view pin) noexcept { return pin == u"ok"; }
bool run(LockFlow &flow, std::u16string_view text) {
    for (auto c : text) if (!flow.type(c)) return false;
    return flow.press(K::enter);
}

class Settings final : public SettingsStore {
public:
    Record record{};
    unsigned writes = 0;
    bool fail = false;
    Settings() {
        SettingsValues v{};
        v.quick_lock = true;
        v.unlock_destination = UnlockDestination::terminal;
        record = encode(v);
    }
    Read read(Record &out) noexcept override { out = record; return Read::ready; }
    bool write(const Record &next) noexcept override {
        ++writes;
        if (fail) return false;
        record = next;
        return true;
    }
};

class Media final : public Card::Provider {
public:
    static constexpr std::string_view line = "0123456789\n";
    static constexpr std::uint64_t log_size = line.size() * 8000;
    bool present = true, read_fault = false, replacement = false;
    mutable unsigned reads = 0, lists = 0, stats = 0;
    mutable std::size_t largest_read = 0;
    unsigned writes = 0;
    std::string_view note() const noexcept { return replacement ? "NEW\n" : "OLD\n"; }
    bool mounted() const noexcept override { return present; }
    Card::Error stat(const char *path, Card::Info &info) const noexcept override {
        ++stats;
        const std::string_view name(path);
        if (name == "/sd/note.txt") info = {false, note().size()};
        else if (name == "/sd/log.txt") info = {false, log_size};
        else return Card::Error::absent;
        return Card::Error::none;
    }
    Card::Error list(const char *path, Card::Visit visit, void *ctx) const noexcept override {
        ++lists;
        if (std::string_view(path) != "/sd") return Card::Error::absent;
        if (visit(ctx, "note.txt", {false, note().size()}))
            visit(ctx, "log.txt", {false, log_size});
        return Card::Error::none;
    }
    Card::Error read(const char *path, std::uint64_t offset, char *out,
                     std::size_t cap, std::size_t &count) const noexcept override {
        ++reads;
        largest_read = std::max(largest_read, cap);
        count = 0;
        if (read_fault) return Card::Error::io;
        if (std::string_view(path) == "/sd/note.txt") {
            if (offset >= note().size()) return Card::Error::none;
            count = std::min(cap, note().size() - static_cast<std::size_t>(offset));
            std::memcpy(out, note().data() + offset, count);
        } else if (std::string_view(path) == "/sd/log.txt") {
            if (offset >= log_size) return Card::Error::none;
            count = static_cast<std::size_t>(std::min<std::uint64_t>(cap, log_size - offset));
            for (std::size_t i = 0; i < count; ++i) out[i] = line[(offset + i) % line.size()];
        } else return Card::Error::absent;
        return Card::Error::none;
    }
    Card::Error space(Card::Space &out) const noexcept override {
        out = {1024 * 1024, 512 * 1024};
        return Card::Error::none;
    }
    bool writable_editor() const noexcept override { return true; }
    Card::Error replace_text(const char *, std::string_view) noexcept override {
        ++writes;
        return Card::Error::none;
    }
    unsigned accesses() const noexcept { return reads + lists + stats; }
};

struct Probe {
    unsigned reads = 0;
    ResourceSample sample{};
    static void read(void *ctx, ResourceSample &out) noexcept {
        auto &probe = *static_cast<Probe *>(ctx);
        ++probe.reads;
        out = probe.sample;
    }
};

bool locked_media() {
    Media media;
    Settings settings;
    LockFlow flow(verify, nullptr, Card{media}, true);
    flow.set_clocks(now, nullptr);
    flow.load_settings(settings);
    CHECK(run(flow, u"ok") && flow.screen() == S::terminal);
    CHECK(run(flow, u"cd /sd") && run(flow, u"edit note.txt") && flow.editor().ready());
    CHECK(flow.type(u'Q') && flow.editor().dirty() && flow.press(K::commands));
    CHECK(flow.editor().mode() == TextEditor::Mode::confirm_save && flow.press(K::quick_lock));
    const auto frozen = media.accesses();
    media.present = false;
    flow.storage_changed(false);
    media.replacement = true;
    media.present = true;
    flow.storage_changed(true);
    CHECK(flow.screen() == S::lock && media.accesses() == frozen && media.writes == 0);
    CHECK(run(flow, u"wrong") && flow.screen() == S::lock && flow.invalid());
    CHECK(run(flow, u"ok") && flow.screen() == S::editor);
    CHECK(flow.editor().dirty() && !flow.editor().writable() && flow.editor().content() == "QOLD\n");
    CHECK(flow.editor().mode() == TextEditor::Mode::edit && flow.press(K::commands));
    CHECK(flow.editor().mode() == TextEditor::Mode::edit && media.writes == 0);
    CHECK(flow.press(K::escape) && flow.press(K::escape) && flow.screen() == S::terminal);
    CHECK(std::string_view(flow.shell().cwd()) == "/");
    CHECK(run(flow, u"ver /sd/note.txt") && flow.screen() == S::viewer);
    for (unsigned i = 0; i < 10 && flow.viewer().busy(); ++i) flow.poll_viewer();
    CHECK(!flow.viewer().busy() && std::string_view(flow.viewer().row(0)) == "NEW");
    CHECK(flow.press(K::quick_lock));
    const auto viewer_frozen = media.accesses();
    media.present = false;
    flow.storage_changed(false);
    media.present = true;
    media.replacement = false;
    flow.storage_changed(true);
    CHECK(flow.screen() == S::lock && !flow.poll_viewer() && media.accesses() == viewer_frozen);
    CHECK(run(flow, u"ok") && flow.screen() == S::terminal && !flow.viewer().busy() && !*flow.viewer().row(0));
    CHECK(run(flow, u"open archivos") && flow.screen() == S::files);
    CHECK(flow.press(K::enter) && flow.files().reading());
    CHECK(flow.press(K::quick_lock));
    const auto files_frozen = media.accesses();
    media.present = false;
    flow.storage_changed(false);
    media.present = true;
    media.replacement = true;
    flow.storage_changed(true);
    CHECK(flow.screen() == S::lock && media.accesses() == files_frozen);
    CHECK(run(flow, u"ok") && flow.screen() == S::files && !flow.files().reading());
    CHECK(std::string_view(flow.files().path()) == "/sd" && media.accesses() > files_frozen);
    CHECK(flow.press(K::enter) && std::string_view(flow.files().preview()[0].data()) == "NEW");
    CHECK(flow.press(K::quick_lock));
    const auto unchanged = media.accesses();
    CHECK(run(flow, u"ok") && flow.files().reading() && media.accesses() == unchanged);
    CHECK(flow.press(K::quick_lock));
    media.present = false;
    flow.storage_changed(false);
    CHECK(flow.screen() == S::lock && media.accesses() == unchanged);
    CHECK(run(flow, u"ok") && flow.screen() == S::files && flow.files().error() == Card::Error::missing &&
          !flow.files().reading() && !*flow.files().preview()[0].data());
    media.present = true;
    flow.storage_changed(true);
    CHECK(flow.files().error() == Card::Error::none && flow.press(K::enter));
    CHECK(std::string_view(flow.files().preview()[0].data()) == "NEW");
    CHECK(flow.press(K::escape) && flow.screen() == S::terminal && media.writes == 0);
    return true;
}

bool soak() {
    Media media;
    Settings settings;
    Probe probe;
    LockFlow flow(verify, nullptr, Card{media}, true);
    flow.set_clocks(now, nullptr);
    flow.set_monitor_probe(ResourceMonitor::Source::cardputer, Probe::read, &probe);
    flow.load_settings(settings);
    CHECK(run(flow, u"ok") && flow.screen() == S::terminal);
    constexpr unsigned rounds = 256;
    for (cycle = 0; cycle < rounds; ++cycle) {
        clock_ms += 3000;
        // Interleave bounded media work, cancellation and synthetic pressure.
        CHECK(run(flow, u"wc -l /sd/log.txt") && flow.shell().searching());
        const auto frozen = media.accesses();
        CHECK(flow.press(K::quick_lock) && flow.screen() == S::lock && !flow.shell().searching());
        CHECK(!flow.poll_network() && !flow.poll_viewer() && media.accesses() == frozen);
        CHECK(run(flow, u"ok") && flow.screen() == S::terminal && !flow.poll_network());
        CHECK(run(flow, u"ver /sd/log.txt") && flow.screen() == S::viewer);
        media.read_fault = true;
        CHECK(flow.poll_viewer() && flow.screen() == S::terminal && !flow.viewer().busy() && !*flow.viewer().row(0));
        media.read_fault = false;
        CHECK(run(flow, u"ver /sd/note.txt") && flow.screen() == S::viewer);
        for (unsigned i = 0; i < 10 && flow.viewer().busy(); ++i) flow.poll_viewer();
        CHECK(!flow.viewer().busy() && std::string_view(flow.viewer().row(0)) == "OLD" && flow.press(K::escape));
        probe.sample = {};
        if (cycle % 3 != 2) {
            probe.sample.memory_total = 384 * 1024;
            probe.sample.memory_free = cycle % 3 ? 16 * 1024 : 64 * 1024;
            probe.sample.largest_free_block = *probe.sample.memory_free;
            probe.sample.heap_min_free = *probe.sample.memory_free;
            probe.sample.stack_min_free = cycle % 3 ? 1024 : 4096;
        }
        CHECK(run(flow, u"monitor") && flow.screen() == S::monitor);
        const auto tick = static_cast<std::uint32_t>(clock_ms);
        CHECK(flow.poll_monitor(tick) && flow.press(K::down) && flow.press(K::down));
        const auto expected = cycle % 3 == 2 ? "No disponible" : cycle % 3 ? "Critico" : "Sin aviso";
        CHECK(std::string_view(flow.monitor().value(1)) == expected && std::string_view(flow.monitor().value(2)) == expected);
        const auto reads = probe.reads;
        CHECK(flow.press(K::quick_lock) && !flow.poll_monitor(tick + 2000) && probe.reads == reads);
        CHECK(run(flow, u"ok") && flow.screen() == S::monitor);
        CHECK(flow.press(K::escape) && flow.screen() == S::terminal && !flow.monitor().active());
        // Cycle through two real apps, and a provider failure while the stopwatch owns the foreground.
        CHECK(flow.press(K::escape) && flow.screen() == S::menu && flow.selection() == 0);
        CHECK(flow.press(K::down) && flow.press(K::down) && flow.press(K::enter) && flow.screen() == S::apps);
        settings.fail = true;
        const auto previous = settings.record;
        CHECK(flow.press(K::commands) && settings.record == previous && !flow.apps().favorite(AppId::calculator));
        settings.fail = false;
        if (cycle % 2 == 0) {
            CHECK(flow.press(K::enter) && flow.app_lifecycle().foreground(AppId::calculator));
            CHECK(run(flow, u"6*7") && std::string_view(flow.apps().result()) == "42");
            CHECK(flow.press(K::escape) && flow.screen() == S::apps);
        } else {
            CHECK(flow.press(K::right) && flow.press(K::enter) && flow.app_lifecycle().foreground(AppId::stopwatch));
            CHECK(flow.press(K::enter) && flow.apps().running());
            flow.set_clocks(nullptr, nullptr);
            CHECK(flow.poll_app() && flow.screen() == S::recovery && !flow.apps().running());
            CHECK(flow.recovery_fault() == RecoveryFault::stopwatch && flow.press(K::escape) && flow.screen() == S::apps);
            flow.set_clocks(now, nullptr);
        }
        CHECK(!flow.app_lifecycle().app() && !flow.apps().running() && !*flow.apps().input() && !*flow.apps().result());
        CHECK(flow.press(K::escape) && flow.screen() == S::menu && flow.selection() == 2);
        CHECK(flow.press(K::up) && flow.press(K::up) && flow.press(K::enter) && flow.screen() == S::terminal);
        CHECK(!flow.poll_app() && !flow.poll_monitor(tick) && !flow.poll_viewer() && !flow.poll_network());
    }
    flow.power_off();
    CHECK(flow.screen() == S::powered_off && !flow.press(K::enter) && !flow.type(u'x'));
    CHECK(!flow.poll_app() && !flow.poll_network() && !flow.poll_viewer() && !flow.poll_monitor(0));
    CHECK(media.writes == 0 && settings.writes == rounds && probe.reads == rounds && media.largest_read <= 256);
    std::printf("%u mixed cycles; %u synthetic media reads, %u resource samples, %u failed settings writes\n",
                rounds, media.reads, probe.reads, settings.writes);
    return true;
}

bool sessions() {
    Media media;
    Settings settings;
    SettingsValues preferences{};
    CHECK(SettingsStore::decode(settings.record, preferences));
    preferences.auto_lock = AutoLock::minute1;
    settings.record = SettingsStore::encode(preferences);
    LockFlow flow(verify, nullptr, Card{media}, true);
    flow.set_clocks(now, nullptr);
    flow.load_settings(settings);
    CHECK(!flow.press(K::sessions) && !flow.session_view().enabled);
    CHECK(run(flow, u"wrong") && flow.screen() == S::lock && !flow.press(K::sessions));
    CHECK(run(flow, u"ok") && flow.screen() == S::terminal);
    CHECK(run(flow, u"cd /sd"));
    for (auto ch : std::u16string_view(u"echo pendiente")) CHECK(flow.type(ch));
    const auto frozen = media.accesses();
    CHECK(flow.press(K::sessions) && flow.screen() == S::sessions);
    CHECK(flow.session_view().workspace == WorkspaceSession::terminal && flow.session_view().select_apps);
    CHECK(flow.press(K::enter) && flow.screen() == S::apps);
    CHECK(flow.press(K::enter) && run(flow, u"6*7"));
    CHECK(flow.app_lifecycle().foreground(AppId::calculator) && std::string_view(flow.apps().result()) == "42");
    CHECK(flow.press(K::sessions) && flow.screen() == S::sessions);
    CHECK(flow.session_view().apps == AppsSession::tool && flow.session_view().app == AppId::calculator);
    CHECK(flow.press(K::escape) && flow.screen() == S::app_tool && flow.app_lifecycle().foreground());
    CHECK(flow.press(K::sessions) && flow.screen() == S::sessions);
    clock_ms += auto_lock_ms(AutoLock::minute1);
    CHECK(flow.poll_auto_lock() && flow.screen() == S::lock && !flow.session_view().enabled);
    CHECK(run(flow, u"wrong") && flow.screen() == S::lock && !flow.press(K::sessions));
    CHECK(run(flow, u"ok") && flow.screen() == S::sessions && flow.app_lifecycle().state() == AppState::suspended);
    CHECK(flow.press(K::enter) && flow.screen() == S::terminal);
    CHECK(std::string_view(flow.shell().input()) == "echo pendiente" && std::string_view(flow.shell().cwd()) == "/sd");
    CHECK(flow.app_lifecycle().state() == AppState::suspended && media.accesses() == frozen);
    while (*flow.shell().input()) CHECK(flow.press(K::backspace));
    CHECK(run(flow, u"wc -l /sd/log.txt") && flow.shell().searching());
    CHECK(flow.press(K::sessions) && flow.screen() == S::terminal && flow.shell().searching());
    CHECK(flow.press(K::escape) && !flow.shell().searching());
    CHECK(run(flow, u"edit note.txt") && flow.screen() == S::editor && flow.editor().ready());
    CHECK(flow.type(u'Q') && flow.editor().dirty() && flow.editor().content() == "QOLD\n");
    CHECK(flow.press(K::commands) && flow.editor().mode() == TextEditor::Mode::confirm_save);
    CHECK(flow.press(K::sessions) && flow.screen() == S::editor && flow.editor().mode() == TextEditor::Mode::confirm_save);
    CHECK(flow.press(K::escape) && flow.editor().mode() == TextEditor::Mode::edit && !media.writes);
    const auto parked_accesses = media.accesses();
    for (cycle = 0; cycle < 1000; ++cycle) {
        CHECK(flow.press(K::sessions) && flow.screen() == S::sessions && flow.session_view().editor_dirty);
        CHECK(flow.press(K::enter) && flow.screen() == S::app_tool && flow.app_lifecycle().foreground());
        CHECK(std::string_view(flow.apps().result()) == "42");
        CHECK(!flow.poll_network() && !flow.poll_viewer() && !flow.poll_app() && !flow.poll_monitor(0));
        CHECK(flow.press(K::sessions) && flow.press(K::enter) && flow.screen() == S::editor);
        CHECK(flow.editor().content() == "QOLD\n" && flow.app_lifecycle().state() == AppState::suspended);
        CHECK(media.accesses() == parked_accesses && !media.writes && !settings.writes);
    }
    // Lock over the workspace leaves the parked tool suspended. Only the PIN can resume the foreground.
    CHECK(flow.press(K::quick_lock) && flow.screen() == S::lock && !flow.session_view().enabled);
    CHECK(!flow.press(K::sessions) && run(flow, u"wrong") && flow.screen() == S::lock);
    CHECK(run(flow, u"ok") && flow.screen() == S::editor && flow.app_lifecycle().state() == AppState::suspended);
    // Hot-unplug while the draft is parked and the tool is locked.
    CHECK(flow.press(K::sessions) && flow.press(K::enter) && flow.screen() == S::app_tool);
    CHECK(flow.press(K::quick_lock) && flow.screen() == S::lock);
    media.present = false;
    flow.storage_changed(false);
    media.replacement = true;
    media.present = true;
    flow.storage_changed(true);
    CHECK(flow.screen() == S::lock && media.accesses() == parked_accesses && !media.writes);
    CHECK(run(flow, u"ok") && flow.screen() == S::app_tool && flow.app_lifecycle().foreground());
    CHECK(flow.press(K::sessions) && flow.press(K::enter) && flow.screen() == S::editor);
    CHECK(flow.editor().dirty() && !flow.editor().writable() && flow.editor().content() == "QOLD\n");
    CHECK(flow.press(K::commands) && flow.editor().mode() == TextEditor::Mode::edit && !media.writes);
    CHECK(flow.press(K::escape) && flow.editor().mode() == TextEditor::Mode::confirm_exit);
    CHECK(flow.press(K::sessions) && flow.screen() == S::editor && flow.editor().dirty());
    CHECK(flow.press(K::enter) && flow.editor().mode() == TextEditor::Mode::edit);
    CHECK(flow.press(K::escape) && flow.press(K::escape) && flow.screen() == S::terminal);
    CHECK(run(flow, u"ver /sd/note.txt") && flow.screen() == S::viewer);
    for (unsigned i = 0; i < 10 && flow.viewer().busy(); ++i) flow.poll_viewer();
    CHECK(!flow.viewer().busy() && std::string_view(flow.viewer().row(0)) == "NEW");
    CHECK(flow.press(K::sessions) && flow.press(K::enter) && flow.screen() == S::app_tool);
    CHECK(flow.observe_memory_margin(diagnostic_heap_critical));
    CHECK(flow.press(K::sessions) && flow.session_view().workspace == WorkspaceSession::terminal);
    CHECK(flow.press(K::enter) && flow.screen() == S::terminal && !*flow.viewer().row(0));
    CHECK(flow.observe_memory_margin(diagnostic_heap_warn));
    // Stop the calculator normally, then demonstrate that an active stopwatch is never parked.
    CHECK(flow.press(K::sessions) && flow.press(K::enter) && flow.screen() == S::app_tool);
    CHECK(flow.press(K::escape) && flow.screen() == S::apps);
    CHECK(flow.press(K::right) && flow.press(K::enter) && flow.apps().selected() == AppId::stopwatch);
    CHECK(flow.press(K::enter) && flow.apps().running());
    CHECK(flow.press(K::sessions) && flow.screen() == S::app_tool && flow.apps().running());
    clock_ms += 2000;
    CHECK(flow.press(K::enter) && !flow.apps().running() && flow.apps().seconds() == 2);
    CHECK(flow.press(K::sessions) && flow.press(K::enter) && flow.screen() == S::terminal);
    clock_ms += 3000;
    CHECK(!flow.poll_app() && flow.apps().seconds() == 2);
    CHECK(flow.press(K::sessions) && flow.press(K::enter) && flow.screen() == S::app_tool);
    CHECK(!flow.apps().running() && flow.apps().seconds() == 2);
    CHECK(flow.press(K::escape) && flow.screen() == S::apps);
    CHECK(flow.press(K::escape) && flow.screen() == S::menu);
    // The launcher cannot silently replace a parked workspace, even after explicit lock.
    CHECK(flow.press(K::escape) && flow.screen() == S::lock);
    CHECK(run(flow, u"ok") && flow.screen() == S::menu);
    CHECK(flow.press(K::enter) && flow.screen() == S::terminal);
    flow.power_off();
    CHECK(flow.screen() == S::powered_off && !flow.session_view().enabled && !flow.press(K::sessions));
    CHECK(!flow.app_lifecycle().app() && !*flow.apps().input() && !*flow.apps().result());
    CHECK(!settings.writes && !media.writes);
    std::printf("1000 workspace switches; no parked provider polls, saved settings or SD writes\n");
    return true;
}
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const std::string_view name(argv[1]);
    if (name == "locked-media") return locked_media() ? 0 : 1;
    if (name == "soak") return soak() ? 0 : 1;
    if (name == "sessions") return sessions() ? 0 : 1;
    return 2;
}
