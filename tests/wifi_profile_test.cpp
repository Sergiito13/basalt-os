#include "basalt/wifi_profile.hpp"

#include <iostream>
#include <string>
#include <string_view>

using basalt::valid_wifi_profile;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed: " #expr << '\n'; return 1; } } while (false)

int main() {
    CHECK(valid_wifi_profile("basalt-lab", std::string(8, 'a')));
    CHECK(valid_wifi_profile(std::string(32, 's'), std::string(63, 'b')));
    CHECK(valid_wifi_profile("red de prueba", "dos palabras"));
    CHECK(!valid_wifi_profile({}, std::string(8, 'a')));
    CHECK(!valid_wifi_profile(std::string(33, 's'), std::string(8, 'a')));
    CHECK(!valid_wifi_profile(std::string_view("a\0b", 3), std::string(8, 'a')));
    CHECK(!valid_wifi_profile("basalt-lab", {}));
    CHECK(!valid_wifi_profile("basalt-lab", std::string(7, 'a')));
    CHECK(!valid_wifi_profile("basalt-lab", std::string(64, 'b')));
    CHECK(!valid_wifi_profile("basalt-lab", "bad\nline"));
    CHECK(!valid_wifi_profile("basalt-lab", "eight\xC3\xA9"));
    return 0;
}
