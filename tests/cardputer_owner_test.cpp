#include "owner.hpp"
#include "input.hpp"
#include "media_poll.hpp"
#include <cstring>

using namespace basalt;
using namespace basalt::device;

namespace {
#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (false)

// Deterministic fake. Nothing from this file is linked into firmware.
struct Store {
    Read state = Read::missing;
    Record saved{};
    std::int64_t time = 0;
    int calls = 0;
    bool write_error = false, kdf_error = false, stale = false;
    std::int64_t now_ms() const { return time; }
    Read read(Record &out) {
        out = saved;
        if (stale) ++out.hash[0];
        return state;
    }
    bool create(const Record &record) {
        if (write_error) return false;
        saved = record;
        state = Read::valid;
        return true;
    }
    bool random(std::uint8_t *salt) { salt[0] = 42; return true; }
    bool derive(std::u16string_view value, const std::uint8_t *salt, std::uint8_t *out) {
        ++calls;
        for (auto c : value) *out++ = static_cast<std::uint8_t>(c ^ salt[0]);
        return !kdf_error;
    }
    bool digest(const Record &record, std::uint8_t *sum) {
        std::memcpy(sum, record.hash, sizeof record.hash);
        return true;
    }
    bool equal(const void *a, const void *b, std::size_t n) { return !std::memcmp(a, b, n); }
};

struct Media : Card::Provider {
    bool present = true;
    int attempts = 0;
    void mount() { present = ++attempts > 1; }
    void unmount() { present = false; }
    bool mounted() const noexcept override { return present; }
    Card::Error stat(const char *, Card::Info &info) const noexcept override {
        info = {false, 1};
        return Card::Error::none;
    }
    Card::Error list(const char *, Card::Visit, void *) const noexcept override {
        return Card::Error::none;
    }
    Card::Error space(Card::Space &) const noexcept override { return Card::Error::io; }
    Card::Error read(const char *, std::uint64_t, char *out, std::size_t,
                     std::size_t &n) const noexcept override {
        *out = 'a';
        n = 1;
        return Card::Error::none;
    }
};

template<class Sink>
bool enter(Sink &sink, std::u16string_view text) {
    for (auto c : text) if (!sink.type(c)) return false;
    return sink.press(LockKey::enter);
}
} // namespace

int main() {
    using Gate = Owner<Store>;
    {
        Store local;
        Gate access(local);
        access.start();
        Keyboard keys;
        LockFlow session(Gate::verify, &access);
        SessionInput input(access, session);
        const auto tap = [&](unsigned code) {
            keys.apply(code | 128, input);
            keys.apply(code, input);
        };
        keys.apply(131, input); // Fn
        tap(5);                 // 1
        keys.apply(3, input);
        CHECK(access.hint());
        const auto sequence = [&] {
            for (unsigned code : {5, 11, 15, 21, 25, 31, 6, 12, 16, 22, 26, 32, 67}) tap(code);
        };
        sequence();
        CHECK(access.hint() && local.calls == 0);
        sequence();
        CHECK(access.ready() && session.screen() == LockScreen::lock);
        sequence();
        CHECK(session.screen() == LockScreen::menu);
        access.cancel();
        LockFlow restart(Gate::verify, &access);
        SessionInput retry(access, restart);
        CHECK(restart.screen() == LockScreen::lock && restart.password_length() == 0);
        for (int i = 0; i < 20; ++i) retry.type('x');
        CHECK(retry.press(LockKey::enter) && restart.invalid() && !access.waiting());
        CHECK(enter(retry, u"x") && !retry.type('a') && restart.password_length() == 0);
        access.cancel();
        CHECK(access.waiting());
    }
    constexpr auto phrase = u"Example9-Only";
    Store store;
    Gate gate(store);
    gate.start();
    CHECK(!gate.ready() && !gate.type('x') && !gate.press(LockKey::enter));
    CHECK(gate.press(LockKey::help));
    CHECK(enter(gate, u"") && enter(gate, u"short1") && enter(gate, u"aaaaaaaaaaa1"));
    CHECK(!strong(u"abcdefghijkl") && !strong(u"1234567890123456789a"));
    CHECK(store.calls == 0 && gate.length() == 0);
    CHECK(enter(gate, phrase) && enter(gate, u"Example9-Onlx"));
    CHECK(store.state == Read::missing && gate.length() == 0);
    CHECK(enter(gate, phrase) && gate.type('x') && gate.press(LockKey::escape));
    CHECK(!gate.type('x') && gate.length() == 0);
    CHECK(gate.press(LockKey::help) && enter(gate, phrase) && enter(gate, phrase));
    CHECK(gate.ready() && store.calls == 1 && !gate.press(LockKey::help));
    for (int i = 0; i < 2; ++i) {
        Store corrupt = store;
        if (i) ++corrupt.saved.version;
        else ++corrupt.saved.checksum[0];
        Gate blocked(corrupt);
        blocked.start();
        CHECK(!blocked.ready() && !blocked.press(LockKey::help));
    }
    {
        Store local = store;
        Gate rotate(local);
        rotate.start();
        constexpr auto newer = u"Different7-Key";
        CHECK(Gate::change(&rotate, u"incorrect", newer) == CredentialChange::denied);
        CHECK(Gate::change(&rotate, phrase, newer) == CredentialChange::denied && rotate.waiting());
        local.time += 1000;
        local.write_error = true;
        CHECK(Gate::change(&rotate, phrase, newer) == CredentialChange::io);
        CHECK(Gate::verify(&rotate, phrase));
        local.write_error = false;
        CHECK(Gate::change(&rotate, phrase, newer) == CredentialChange::saved);
        Gate rebooted(local);
        rebooted.start();
        CHECK(Gate::verify(&rebooted, newer) && !Gate::verify(&rebooted, phrase));
    }
    Gate boot(store);
    boot.start();
    Media media;
    MediaPoll poll;
    CHECK(poll.update(media, false, 0) && !media.present);
    CHECK(!poll.update(media, true, 10) && media.attempts == 1);
    CHECK(!poll.update(media, true, 5009) && media.attempts == 1);
    CHECK(poll.update(media, true, 5010) && media.present);
    CHECK(poll.update(media, true, 10010) && !media.present);
    CHECK(poll.update(media, true, 15010) && media.present);
    CHECK(poll.update(media, true, 15011, true) && !media.present);
    const auto attempts_after_fault = media.attempts;
    CHECK(!poll.update(media, true, 15012, true) && media.attempts == attempts_after_fault);
    CHECK(!poll.update(media, true, 20010, true) && media.attempts == attempts_after_fault);
    CHECK(poll.update(media, true, 20011, true) && media.present);
    LockFlow flow(Gate::verify, &boot, Card{media});
    flow.disable_power_control();
    for (int i = 0; i < 8; ++i) {
        CHECK(enter(flow, u"wrong") && flow.invalid() && flow.password_length() == 0);
        const int calls = store.calls;
        store.time += (1000 << (i < 5 ? i : 5)) - 1;
        CHECK(boot.waiting() && enter(flow, phrase) && store.calls == calls);
        CHECK(flow.screen() == LockScreen::lock);
        ++store.time;
        CHECK(boot.ready());
    }
    CHECK(enter(flow, phrase) && flow.screen() == LockScreen::menu);
    CHECK(flow.press(LockKey::enter) && enter(flow, u"poweroff"));
    CHECK(!flow.shell().confirming_poweroff() && flow.screen() == LockScreen::terminal);
    CHECK(enter(flow, u"brightness 45") && flow.brightness() == 45);
    CHECK(enter(flow, u"brightness 9") && flow.brightness() == 45);
    CHECK(enter(flow, u"status") && std::strstr(flow.shell().lines()[5].value.data(), "no disponible"));
    CHECK(enter(flow, u"edit /sd/test.txt") && flow.editor().ready());
    CHECK(!flow.editor().writable() && flow.type('b') && flow.press(LockKey::commands) &&
          flow.press(LockKey::enter) && flow.editor().dirty());
    CHECK(std::string_view(flow.editor().status()) == "Tarjeta de solo lectura");
    media.present = false;
    CHECK(flow.press(LockKey::commands) && flow.press(LockKey::enter) && flow.editor().dirty());
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::editor);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    CHECK(enter(flow, u"lock") && flow.screen() == LockScreen::lock);
    CHECK(enter(flow, u"x"));
    store.time += 1000;
    CHECK(boot.ready());
    store.state = Read::fault;
    CHECK(enter(flow, phrase) && flow.screen() == LockScreen::lock);
    store.time += 60000;
    CHECK(!boot.ready() && !boot.press(LockKey::help));
    for (int i = 0; i < 4; ++i) {
        Store bad;
        Gate test(bad);
        if (!i) bad.state = Read::fault;
        bad.write_error = i == 1;
        bad.kdf_error = i == 2;
        bad.stale = i == 3;
        test.start();
        if (i) CHECK(test.press(LockKey::help) && enter(test, phrase) && enter(test, phrase));
        CHECK(!test.ready() && !test.press(LockKey::help) && !test.type('x'));
    }
    return 0;
}
