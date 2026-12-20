#pragma once
#include "basalt/wifi_inspector.hpp"

namespace basalt::device {
// The provider owns a background job and stays alive across display sessions.
WifiSurvey &board_wifi_survey() noexcept;
bool board_wifi_busy() noexcept;
} // namespace basalt::device
