#include "basalt/lock_flow.hpp"

#include <iostream>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

struct TestSsh final : SshClient {
    SshStart result = SshStart::started;
    SshState state = SshState::running;
    SshTarget target{};
    int starts = 0, cancels = 0;
    SshStart start(const SshTarget &request) noexcept override {
        target = request;
        ++starts;
        return result;
    }
    SshState poll() noexcept override { return state; }
    void cancel() noexcept override { ++cancels; }
};

int main() {
    TestSsh ssh;
    LockFlow flow([](const void *, std::u16string_view) noexcept { return true; }, nullptr, {}, true,
                  nullptr, &ssh);
    CHECK(flow.type(u'x') && flow.press(LockKey::enter) && flow.press(LockKey::enter));
    const auto run = [&](std::u16string_view cmd) {
        for (auto ch : cmd) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    const auto line = [&] { return std::string_view(flow.shell().lines()[0].value.data()); };
    for (const auto bad : {u"ssh", u"ssh -a", u"ssh x@@127.0.0.1", u"ssh x;id@127.0.0.1",
                           u"ssh -x@127.0.0.1", u"ssh x@0.0.0.0", u"ssh x@8.8.8.8 id",
                           u"ssh x@127.0.0.1 -p 0", u"ssh x@127.0.0.1 -p 65536",
                           u"ssh -p 22 -p 23 x@127.0.0.1", u"ssh x@name"}) {
        CHECK(run(bad) && flow.shell().output() == ShellOutput::error && ssh.starts == 0);
    }
    CHECK(run(u"ssh -p 2222 basalt@127.0.0.1") && flow.shell().ssh_active());
    CHECK(ssh.target.port == 2222 && std::string_view(ssh.target.user.data()) == "basalt");
    CHECK((ssh.target.address == IPv4{127, 0, 0, 1}));
    CHECK(!flow.type(u'x') && !flow.press(LockKey::enter) && !flow.poll_network());
    ssh.state = SshState::closed;
    CHECK(flow.poll_network() && !flow.shell().ssh_active() && line() == "SSH cerrado. Terminal local.");
    CHECK(run(u"pwd") && line() == "/");
    CHECK(run(u"ssh basalt@127.0.0.1 -p 2222") && flow.press(LockKey::escape));
    CHECK(!flow.shell().ssh_active() && ssh.cancels == 1 && flow.screen() == LockScreen::terminal);
    ssh.result = SshStart::missing_hosts;
    CHECK(run(u"ssh basalt@127.0.0.1") && !flow.shell().ssh_active() && ssh.target.port == 22);
    CHECK(line() == "Falta la huella de confianza");
    ssh.result = SshStart::missing_key;
    CHECK(run(u"ssh basalt@127.0.0.1") && line() == "Falta la clave privada de Basalt");
    ssh.result = SshStart::started;
    ssh.state = SshState::error;
    CHECK(run(u"ssh basalt@127.0.0.1") && flow.poll_network() && flow.shell().output() == ShellOutput::error);
    struct Settings final : SettingsStore {
        Read read(Record &out) noexcept override {
            SettingsValues values;
            values.quick_lock = true;
            out = encode(values);
            return Read::ready;
        }
        bool write(const Record &) noexcept override { return false; }
    } settings;
    flow.load_settings(settings);
    ssh.state = SshState::running;
    CHECK(run(u"ssh basalt@127.0.0.1") && flow.shell().ssh_active());
    const auto cancels = ssh.cancels;
    CHECK(flow.press(LockKey::quick_lock) && flow.screen() == LockScreen::lock);
    CHECK(!flow.shell().ssh_active() && ssh.cancels == cancels + 1);
    CHECK(run(u"x") && flow.screen() == LockScreen::terminal && !flow.shell().ssh_active());
    return 0;
}
