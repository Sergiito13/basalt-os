#include "basalt/lock_flow.hpp"
#include "basalt/session_ui.hpp"
#include "media_poll.hpp"
#include "sim_card.hpp"

#include <array>
#include <cstdio>

using namespace basalt;
using basalt::device::MediaPoll;
using basalt::preview::SimCard;
using Key = LockKey;
using State = Card::StorageState;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (false)

struct Probe {
    SimCard &card;
    bool corrupt = false, missing = false;
    static void read(void *ctx, ResourceSample &out) noexcept {
        const auto &p = *static_cast<Probe *>(ctx);
        out.sd_mounted = p.card.mounted() ? ResourceSample::State::yes : ResourceSample::State::no;
        Card::Space space{};
        if (!p.missing && p.card.space(space) == Card::Error::none) {
            out.sd_total = space.total;
            out.sd_free = p.corrupt ? space.total + 1 : space.free;
        }
    }
};

struct Settings final : SettingsStore {
    Record record = encode(SettingsValues{});
    unsigned writes = 0;
    Read read(Record &out) noexcept override { out = record; return Read::ready; }
    bool write(const Record &out) noexcept override { record = out; ++writes; return true; }
};

struct MediaFixture {
    bool ready = true;
    unsigned reads = 0, mounts = 0, unmounts = 0;
    bool mounted() const noexcept { return ready; }
    void mount() noexcept { ++mounts; ready = true; }
    void unmount() noexcept { ++unmounts; ready = false; }
    Card::Error space(Card::Space &out) noexcept { ++reads; out = {8192, 0}; return Card::Error::none; }
};

struct FailingProvider final : Card::Provider {
    State state = State::mounted;
    bool fail = true;
    int ejects = 0, reconnects = 0, writes = 0;
    bool mounted() const noexcept override { return state == State::mounted; }
    State storage_state() const noexcept override { return state; }
    Card::Error eject() noexcept override {
        ++ejects;
        state = fail ? State::cleanup_pending : State::ejected;
        return fail ? Card::Error::io : Card::Error::none;
    }
    Card::Error reconnect() noexcept override { ++reconnects; state = State::mounted; return Card::Error::none; }
    Card::Error stat(const char *, Card::Info &) const noexcept override { return Card::Error::read_only; }
    Card::Error list(const char *, Card::Visit, void *) const noexcept override { return Card::Error::read_only; }
    Card::Error read(const char *, std::uint64_t, char *, std::size_t, std::size_t &out) const noexcept override { out = 0; return Card::Error::read_only; }
    Card::Error space(Card::Space &) const noexcept override { return Card::Error::io; }
    Card::Error mutate(Card::Write, const char *, const char *) noexcept override { ++writes; return Card::Error::read_only; }
};

static bool submit(LockFlow &flow, std::u16string_view command) {
    for (auto c : command) if (!flow.type(c)) return false;
    return flow.press(Key::enter);
}

static std::uint64_t frame_hash(const LockFlow &flow) {
    auto state = session_ui_state(flow);
    state.monitor = &flow.monitor();
    std::array<std::uint16_t, screen_width + 2> buffer{};
    std::uint64_t hash = 14695981039346656037ull;
    for (int y = 0; y < screen_height; ++y) {
        buffer.front() = buffer.back() = 0x7ab5;
        render_row(state, y, buffer.data()+1);
        if (buffer.front() != 0x7ab5 || buffer.back() != 0x7ab5) return 0;
        for (int x = 1; x <= screen_width; ++x) hash = (hash ^ buffer[x]) * 1099511628211ull;
    }
    return hash;
}

int main() {
    // Real navigation/authentication, not just inspecting a standalone model.
    SimCard card;
    Probe probe{card};
    LockFlow flow([](const void*, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr, Card{card}, true);
    flow.set_monitor_probe(ResourceMonitor::Source::windows, Probe::read, &probe);
    CHECK(!flow.storage().active() && !flow.press(Key::commands) && card.mounted());
    CHECK(submit(flow, u"qa") && flow.press(Key::enter));
    CHECK(submit(flow, u"monitor") && flow.screen() == LockScreen::monitor);
    CHECK(!flow.press(Key::commands) && flow.press(Key::down) && flow.press(Key::commands));
    CHECK(flow.storage().active() && flow.storage().simulated() && !flow.storage().valid());
    CHECK(flow.poll_monitor(0) == 127 && flow.storage().valid());
    Card::Space observed{};
    CHECK(card.space(observed) == Card::Error::none && flow.storage().space().total == observed.total && flow.storage().space().free == observed.free);
    const auto normal = frame_hash(flow);
    CHECK(normal && flow.press(Key::enter) && flow.storage().confirming() && card.mounted());
    CHECK(frame_hash(flow) && frame_hash(flow) != normal);
    CHECK(flow.press(Key::escape) && card.mounted() && !flow.storage().active());
    CHECK(flow.press(Key::commands));
    probe.corrupt = true;
    flow.poll_monitor(2000);
    CHECK(!flow.storage().valid() && flow.storage().space().total == 0);
    probe.corrupt = false;
    flow.poll_monitor(4000);
    CHECK(flow.storage().valid());
    probe.missing = true;
    flow.poll_monitor(6000);
    CHECK(!flow.storage().valid());
    probe.missing = false;
    CHECK(flow.press(Key::enter) && flow.press(Key::enter));
    CHECK(flow.storage().state() == State::ejected && !flow.storage().valid() && !card.mounted());
    Card::Path sd{'/', 's', 'd'};
    CHECK(Card{card}.write(Card::Write::touch, sd, "not-created") == Card::Error::missing);
    card.set_present(false);
    flow.storage_changed(false);
    CHECK(flow.storage().state() == State::ejected);
    card.set_present(true);
    flow.storage_changed(card.mounted());
    CHECK(!card.mounted()); // insertion alone never remounts after explicit eject
    CHECK(flow.press(Key::enter) && card.mounted() && flow.storage().state() == State::mounted);
    flow.poll_monitor(8000);
    CHECK(flow.storage().valid() && flow.storage().space().free == observed.free);
    CHECK(flow.press(Key::enter));
    card.set_present(false);
    flow.storage_changed(false);
    CHECK(!flow.storage().confirming() && flow.storage().state() == State::unavailable && !flow.storage().valid());
    card.set_present(true);
    flow.storage_changed(true);
    CHECK(flow.storage().state() == State::mounted);
    CHECK(flow.press(Key::enter) && flow.storage().confirming());
    flow.power_off();
    CHECK(!flow.storage().active() && !flow.storage().confirming());

    // Leave an actual draft parked, inspect from the Monitor app, and refuse
    // to invalidate it manually. An involuntary removal detaches but keeps text.
    LockFlow work([](const void*, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr, Card{card}, true);
    work.set_monitor_probe(ResourceMonitor::Source::windows, Probe::read, &probe);
    CHECK(submit(work, u"qa") && work.press(Key::enter) && submit(work, u"edit /sd/docs/nota.txt"));
    CHECK(work.screen() == LockScreen::editor && work.editor().ready() && work.type(u'Q') && work.editor().dirty());
    CHECK(work.press(Key::sessions) && work.press(Key::enter) && work.screen() == LockScreen::apps);
    CHECK(work.press(Key::right) && work.press(Key::down) && work.apps().selected() == AppId::monitor);
    CHECK(work.press(Key::enter) && work.press(Key::down) && work.press(Key::commands) && work.storage().active());
    CHECK(!work.storage().allowed() && !work.press(Key::enter) && card.mounted());
    card.set_present(false);
    work.storage_changed(false);
    CHECK(work.editor().dirty() && !work.editor().writable() && work.editor().content().front() == 'Q');
    card.set_present(true);
    work.storage_changed(true);
    CHECK(work.press(Key::escape) && work.press(Key::escape) && work.screen() == LockScreen::apps);
    CHECK(work.press(Key::sessions) && work.press(Key::enter) && work.screen() == LockScreen::editor);
    CHECK(work.editor().dirty() && !work.editor().writable() && work.editor().content().front() == 'Q');

    Settings store;
    SettingsValues config{};
    config.quick_lock = true;
    store.record = SettingsStore::encode(config);
    LockFlow guard([](const void*, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr, Card{card}, true);
    guard.load_settings(store);
    CHECK(submit(guard, u"qa") && guard.press(Key::enter) && submit(guard, u"monitor"));
    CHECK(guard.press(Key::down) && guard.press(Key::commands) && guard.press(Key::enter) && guard.storage().confirming());
    CHECK(guard.press(Key::quick_lock) && guard.screen() == LockScreen::lock && !guard.storage().active());
    CHECK(card.mounted() && !guard.press(Key::commands) && submit(guard, u"qa") && !guard.storage().confirming());
    CHECK(card.mounted() && !store.writes);
    LockFlow recovery([](const void*, std::u16string_view pin) noexcept { return pin == u"qa"; }, nullptr, Card{card}, true);
    recovery.load_settings(store, true);
    CHECK(submit(recovery, u"qa") && recovery.screen() == LockScreen::recovery && recovery.press(Key::enter));
    CHECK(recovery.press(Key::down) && !recovery.press(Key::commands) && !recovery.storage().active());
    CHECK(card.mounted() && !store.writes);

    // Failure is not a successful removal; retry the retained cleanup before mounting.
    FailingProvider fake;
    StorageManager manager{Card{fake}};
    CHECK(manager.open(false, false) && !manager.activate() && !fake.ejects);
    CHECK(manager.open(false, true) && manager.observe({32ULL << 30, 0}, true) && manager.valid());
    CHECK(manager.space().total == (32ULL << 30) && manager.space().free == 0);
    ResourceMonitor::Value units{};
    ResourceMonitor::format_bytes(units, manager.space().total);
    CHECK(std::string_view(units.data()) == "32.0 GiB");
    CHECK(manager.activate() && manager.activate() && manager.state() == State::cleanup_pending && !manager.valid());
    CHECK(manager.result() == Card::Error::io && fake.ejects == 1 && fake.reconnects == 0);
    fake.fail = false;
    CHECK(manager.activate() && manager.state() == State::ejected && fake.ejects == 2 && fake.reconnects == 0);
    CHECK(manager.activate() && manager.state() == State::mounted && fake.reconnects == 1 && !fake.writes);

    // The device polling path must not reacquire a user-ejected bus, even after 5 s,
    // lock/unlock, or a stale cached ready reading. Revision invalidates same-tick snapshots.
    MediaFixture media;
    MediaPoll poll;
    Card::Space cached{};
    CHECK(!poll.update(media, true, 0) && poll.snapshot(cached) && cached.free == 0 && media.reads == 1);
    media.ready = false;
    CHECK(!poll.update(media, true, 1, false, State::cleanup_pending, 1) && !poll.snapshot(cached));
    CHECK(!poll.update(media, true, 8000, false, State::cleanup_pending, 1) && media.mounts == 0);
    CHECK(!poll.update(media, false, 9000, false, State::ejected, 2));
    CHECK(!poll.update(media, true, 10000, false, State::ejected, 2) && poll.diagnostic() == MediaDiagnostic::ejected && media.mounts == 0);
    media.ready = true; // explicit reconnect
    CHECK(!poll.update(media, true, 10001, false, State::mounted, 3) && poll.snapshot(cached) && media.reads == 2);
    CHECK(!poll.update(media, true, 10002, false, State::mounted, 3) && media.reads == 2);
    std::printf("StorageManager=%zu LockFlow=%zu UiState=%zu, real navigation and simulator lifecycle validated\n", sizeof(StorageManager), sizeof(LockFlow), sizeof(UiState));
    return 0;
}
