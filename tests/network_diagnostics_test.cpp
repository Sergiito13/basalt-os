#include "basalt/lock_flow.hpp"

#include <iostream>

using namespace basalt;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

struct Network final : NetworkDiagnostics {
    IPv4 target{};
    unsigned starts = 0, reads = 0;
    NetSnapshot values{{NetState::present, NetState::present, NetState::absent, NetState::error}, true};
    NetSnapshot snapshot() noexcept override { ++reads; return values; }
    std::uint16_t timeout = 0;
    PingStart start_status = PingStart::started;
    PingReply result{PingStatus::pending};
    bool available = true;
    const char *label() const noexcept override { return "Red de prueba"; }
    bool ipv4(NetworkInfo &info) noexcept override {
        info = {{192, 0, 2, 1}, {255, 255, 255, 0}};
        return available;
    }
    bool interfaces(Visit visit, void *ctx) noexcept override {
        for (std::uint32_t i = 1; i <= 6; ++i) {
            const NetworkInterface iface{i, i % 2 == 0, i == 2, {{192, 0, 2, 1}, {255, 255, 255, 0}}};
            if (!visit(ctx, iface)) break;
        }
        return true;
    }
    PingStart start_ping(IPv4 address, std::uint16_t ms) noexcept override {
        ++starts; target = address; timeout = ms; return start_status;
    }
    PingReply poll_ping() noexcept override { return result; }
};

int main() {
    Network net;
    LockFlow flow([](const void *, std::u16string_view) noexcept { return true; }, nullptr, {}, true, &net);
    CHECK(flow.type(u'x') && flow.press(LockKey::enter) && flow.press(LockKey::enter));
    const auto run = [&](std::u16string_view command) {
        for (auto ch : command) if (!flow.type(ch)) return false;
        return flow.press(LockKey::enter);
    };
    const auto line = [&](int row = 0) { return std::string_view(flow.shell().lines()[row].value.data()); };
    CHECK(run(u"ifconfig") && line() == "Red de prueba");
    CHECK(line(1) == "IPv4: 192.0.2.1" && line(2) == "Mascara: 255.255.255.0");
    CHECK(run(u"ifconfig -a") && flow.shell().paging() && line(1) == "if1 DOWN sin IPv4");
    CHECK(line(2) == "if2 UP 192.0.2.1");
    CHECK(flow.press(LockKey::enter) && !flow.shell().paging() && line(1) == "if5 DOWN sin IPv4");
    CHECK(run(u"ifconfig -a") && flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal);
    CHECK(run(u"ifconfig if2") && line(1) == "if2 UP" && line(3) == "Mascara: 255.255.255.0");
    CHECK(run(u"ifconfig if1") && line(1) == "if1 DOWN" && line(2) == "Sin IPv4");
    CHECK(run(u"ifconfig if99") && line(1) == "Interfaz no encontrada");
    CHECK(run(u"ifconfig if2 up") && flow.shell().output() == ShellOutput::error);
    net.available = false;
    CHECK(run(u"ifconfig") && line(1) == "Sin interfaz IPv4 activa");
    for (const auto invalid : {u"ping", u"ping localhost", u"ping 127.0.0", u"ping 256.0.0.1",
                               u"ping 127.0.0.01", u"ping 127.0.0.1 2", u"ping 224.0.0.1", u"ping 255.255.255.255", u"ping -c 0 127.0.0.1",
                               u"ping -c 11 127.0.0.1", u"ping -W 4 127.0.0.1", u"ping -W 127.0.0.1",
                               u"ping -c 2 -c 3 127.0.0.1", u"ping -z 127.0.0.1"})
        CHECK(run(invalid) && flow.shell().output() == ShellOutput::error);
    CHECK(net.starts == 0);
    CHECK(run(u"ping 127.0.0.1") && flow.shell().ping_pending() && net.starts == 1);
    CHECK((net.target == IPv4{127, 0, 0, 1}) && net.timeout == 750);
    CHECK(!flow.poll_network());
    net.result = {PingStatus::reply, 2};
    CHECK(flow.poll_network() && !flow.shell().ping_pending() && line(1) == "Respuesta: 2 ms");
    CHECK(run(u"ping 192.0.2.2") && flow.shell().ping_pending());
    net.result = {PingStatus::timeout};
    CHECK(flow.poll_network() && line(1) == "Sin respuesta");
    CHECK(run(u"ping 127.0.0.1") && flow.press(LockKey::escape));
    CHECK(flow.screen() == LockScreen::terminal && !flow.poll_network() && line() == "Ping cancelado");
    net.start_status = PingStart::busy;
    CHECK(run(u"ping 127.0.0.1") && !flow.shell().ping_pending() && line() == "Todavia hay un ping pendiente");
    net.start_status = PingStart::started;
    CHECK(run(u"ping 127.0.0.1") && run(u"pwd") && !flow.poll_network() && line() == "/");

    const auto previous = net.starts;
    CHECK(run(u"ping -W 1 -c 3 127.0.0.1") && net.timeout == 1000 && net.starts == previous + 1);
    net.result = {PingStatus::reply, 2};
    CHECK(flow.poll_network() && flow.shell().ping_pending() && net.starts == previous + 2);
    net.result = {PingStatus::timeout};
    CHECK(flow.poll_network() && flow.shell().ping_pending() && net.starts == previous + 3);
    net.result = {PingStatus::reply, 4};
    CHECK(flow.poll_network() && !flow.shell().ping_pending() && line(3) == "3 env / 2 rec / 33% perdidos");
    CHECK(run(u"ping -c 4 127.0.0.1") && flow.press(LockKey::escape));
    CHECK(!flow.poll_network() && net.starts == previous + 4);

    CHECK(net.reads == 0 && run(u"net diag") && flow.screen() == LockScreen::net_diag);
    CHECK(net.reads == 1 && flow.net_diagnostic().simulated && flow.net_diagnostic().states == net.values.states);
    CHECK(flow.press(LockKey::help) && flow.net_help() && net.reads == 1);
    net.values.states.fill(NetState::error);
    CHECK(flow.press(LockKey::enter) && !flow.net_help() && flow.net_diagnostic().states == net.values.states);
    CHECK(flow.press(LockKey::escape) && flow.screen() == LockScreen::terminal && net.reads == 2);
    CHECK(run(u"red diagnostico") && flow.screen() == LockScreen::net_diag);
    CHECK(flow.press(LockKey::escape) && net.reads == 3 && net.starts == previous + 4);
    Shell offline;
    for (char ch : std::string_view("ping 127.0.0.1")) CHECK(offline.type(ch));
    CHECK(offline.submit() == Shell::Result::redraw);
    CHECK(std::string_view(offline.lines()[0].value.data()) == "Red no disponible");
    return 0;
}
