#include "windows_network.hpp"
#include "basalt/shell.hpp"

#include <chrono>
#include <iostream>
#include <thread>

int main() {
    using namespace basalt;
    preview::WindowsNetwork network;
    NetworkInfo info{};
    if (network.ipv4(info)) {
        if (info.address[0] == 0 || info.address[0] == 127) return 1;
        std::cout << "Windows IPv4 interface detected\n";
    } else {
        std::cout << "No non-loopback IPv4 interface found\n";
    }
    bool loopback = false;
    const auto visit = [](void *ctx, const NetworkInterface &iface) noexcept {
        if (iface.has_ipv4 && iface.info.address == IPv4{127, 0, 0, 1}) {
            *static_cast<bool *>(ctx) = true;
            return false;
        }
        return true;
    };
    if (!network.interfaces(visit, &loopback) || !loopback) {
        std::cerr << "Windows IPv4 loopback not listed\n";
        return 1;
    }
    Shell shell{{}, nullptr, &network};
    for (char ch : std::string_view("ping -c 4 -W 1 127.0.0.1"))
        if (!shell.type(ch)) return 1;
    if (shell.submit() != Shell::Result::redraw || !shell.ping_pending()) return 1;
    for (int i = 0; i < 500 && shell.ping_pending(); ++i) {
        shell.poll_network();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const std::string_view summary(shell.lines()[3].value.data());
    if (shell.ping_pending() || summary != "4 env / 4 rec / 0% perdidos") {
        std::cerr << "Unexpected Windows loopback result: " << summary << '\n';
        return 1;
    }
    std::cout << summary << '\n';
    return 0;
}
