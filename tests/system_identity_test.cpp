#include "basalt/system_identity.hpp"

#include <iostream>

int main(int argc, char *argv[]) {
    const auto identity = basalt::system_identity();
    if (argc != 2 || identity.name != "Basalt OS" || identity.version != argv[1]) {
        std::cerr << "Unexpected system identity: " << identity.name << ' ' << identity.version
                  << '\n';
        return 1;
    }
    return 0;
}
