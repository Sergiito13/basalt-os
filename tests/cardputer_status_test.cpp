#include "analog.hpp"
#include "mock_network.hpp"
#include "basalt/shell.hpp"
#include <cstring>

using namespace basalt;
using namespace basalt::device;

int main() {
    AnalogPhase phase;
    int calls = 0;
    auto forbidden = [&] { ++calls; return 100; };
    if (!phase.entropy([&] { phase.battery_mv(forbidden); })) return 1;
    if (phase.battery_mv([&] { phase.entropy(forbidden); return 1905; }) != 3810) return 2;
    if (calls || phase.entropy(forbidden) || phase.battery_mv([] { return 0; })) return 3;
    if (phase.entropy(forbidden) || phase.battery_mv(forbidden) || calls) return 4;

    MockNetwork mock;
    SystemControls controls;
    Shell shell({}, &controls, &mock);
    auto run = [&](const char *cmd, int row, const char *expected) {
        shell.reset();
        while (*cmd) if (!shell.type(*cmd++)) return false;
        shell.submit();
        return std::strstr(shell.lines()[row].value.data(), expected) != nullptr;
    };
    if (!run("ifconfig", 0, "SIMULACION") || !run("ifconfig if1", 2, "192.0.2.1")) return 5;
    if (mock.start_ping({}, 750) != PingStart::error || mock.poll_ping().status != PingStatus::error) return 6;
    controls.battery_mv = []() noexcept { return 3810; };
    if (!run("status", 1, "3810 mV")) return 7;
    controls.battery_mv = []() noexcept { return 0; };
    if (!run("status", 1, "no disponible")) return 8;
}
