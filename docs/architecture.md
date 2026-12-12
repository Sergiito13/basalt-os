# Architecture

## Desktop foundation

The root `CMakeLists.txt` is the desktop entry point and the source of the
project version. It supplies the version to the core at build time.

- `core/` contains the platform-independent C++17 core. Its public
  `basalt::system_identity()` function returns views of the system name and
  version with static storage duration.
- `simulator/` builds the desktop console executable. It reads the shared
  identity from the core and writes it to standard output.
- `tests/` uses CTest to check the core identity directly and to verify the
  simulator's exit status and output.

## Future device build

The M5Stack Cardputer ADV uses an ESP32-S3FN8 in its Stamp-S3A module.
[Official M5Stack Cardputer ADV documentation](https://docs.m5stack.com/en/core/Cardputer-Adv).

A future ESP-IDF project will have its own entry point and register the
shared core sources as an ESP-IDF component. That build will supply the
core with the same project version. Device-specific code and FreeRTOS
belong to the device build. The desktop entry point uses the host
toolchain and the core stays free of ESP-IDF and FreeRTOS dependencies.

The ESP32-S3's physical internal SRAM capacity and the application's
available heap are separate figures. Static instruction and data
allocations consume some of that SRAM. Measure free heap on the device
with the actual firmware configuration.
[Espressif ESP32-S3 memory types](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/memory-types.html).
