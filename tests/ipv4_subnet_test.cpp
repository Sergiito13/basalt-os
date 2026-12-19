#include "basalt/ipv4_subnet.hpp"

#include <iostream>

using namespace basalt;

#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr << '\n'; return 1; } } while (false)

int main() {
    const auto lan = ipv4_subnet("192.168.10.37/27");
    CHECK(lan && lan->mask == 0xffffffe0u && lan->network == 0xc0a80a20u);
    CHECK(lan->has_broadcast() && lan->broadcast == 0xc0a80a3fu);
    CHECK(lan->first == 0xc0a80a21u && lan->last == 0xc0a80a3eu && lan->address_count == 30);

    const auto all = ipv4_subnet("1.2.3.4/0");
    CHECK(all && all->mask == 0 && all->network == 0 && all->broadcast == 0xffffffffu);
    CHECK(all->first == 1 && all->last == 0xfffffffeu && all->address_count == 4294967294ull);

    const auto edge = ipv4_subnet("255.255.255.255/30");
    CHECK(edge && edge->broadcast == 0xffffffffu && edge->first == 0xfffffffdu && edge->last == 0xfffffffeu);

    const auto point = ipv4_subnet("10.0.0.1/31");
    CHECK(point && !point->has_broadcast() && point->first == 0x0a000000u &&
          point->last == 0x0a000001u && point->address_count == 2);

    const auto host = ipv4_subnet("255.255.255.255/32");
    CHECK(host && !host->has_broadcast() && host->first == 0xffffffffu &&
          host->last == host->first && host->address_count == 1);

    for (const auto *invalid : {"", "/", "1.2.3.4", "1.2.3.4/", "1.2.3.4/33", "1.2.3.4/99",
             "1.2.3.4/002", "256.0.0.1/24", "1..3.4/24", "1.2.3/24", "1.2.3.4.5/24",
             "01.2.3.4/24", "1.2.3.4/01", " 1.2.3.4/24", "1.2.3.4/24x", "1.2.3.4/-1",
             "2555.2.3.4/24", "1.2.3.4/24/25", "::1/32"}) {
        CHECK(!ipv4_subnet(invalid));
    }
    return 0;
}
