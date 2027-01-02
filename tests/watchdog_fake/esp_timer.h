#pragma once
#include <cstdint>
extern std::uint64_t clock_ms;
inline std::int64_t esp_timer_get_time() { return static_cast<std::int64_t>(clock_ms*1000); }
