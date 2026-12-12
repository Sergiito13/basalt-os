# Basalt OS

Basalt OS is a pocket system project inspired by the volcanic basalt of the
Canary Islands. Its mascot is Peren, a Canarian gecko. Its visual identity draws
on basalt black, volcanic orange, and the landscapes of Teide.

The initial hardware target is the ESP32-S3-based M5Stack Cardputer ADV.
FreeRTOS is planned for the device build.
[Official M5Stack Cardputer ADV documentation](https://docs.m5stack.com/en/core/Cardputer-Adv).

## Current scope

Phase 01 is partially implemented. The C++17 desktop foundation includes a
portable core and a console simulator that prints the shared system name and
version. The root `CMakeLists.txt` supplies the version. The simulator has no
hardware emulation, UI, lifecycle, authentication, or services. Firmware and
device support are future work.

## Build and test

Run these commands from the repository root with CMake and CTest 3.21 or
later, Ninja, and a working C++17 compiler available on PATH. For MSVC,
use a Developer PowerShell session. If CMake needs an explicit compiler
selection, add a flag such as `-DCMAKE_CXX_COMPILER=clang++` on first configure.

### Windows (PowerShell)

```powershell
cmake --preset desktop-debug
cmake --build --preset desktop-debug
ctest --preset desktop-debug
.\build\desktop-debug\simulator\basalt_simulator.exe
```

### Linux

```sh
cmake --preset desktop-debug
cmake --build --preset desktop-debug
ctest --preset desktop-debug
./build/desktop-debug/simulator/basalt_simulator
```

See the [architecture](docs/architecture.md) and [roadmap](ROADMAP.md).
