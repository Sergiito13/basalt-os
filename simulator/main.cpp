#include "basalt/system_identity.hpp"

#include <iostream>

int main() {
    const auto identity = basalt::system_identity();
    std::cout << identity.name << ' ' << identity.version << '\n';
    return std::cout ? 0 : 1;
}
