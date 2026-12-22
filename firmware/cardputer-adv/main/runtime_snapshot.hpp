#pragma once

#include "basalt/pixel_ui.hpp"

namespace basalt { class LockFlow; }
namespace basalt::device {
// Project the current session state onto the device display; no hardware I/O.
UiState snapshot(const LockFlow& flow, bool cursor, const char* notice);
}
