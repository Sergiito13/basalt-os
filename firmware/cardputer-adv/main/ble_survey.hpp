#pragma once
#include "basalt/ble_inspector.hpp"
namespace basalt::device {
BleSurvey &board_ble_survey() noexcept;
bool board_ble_busy() noexcept;
bool board_ble_fault() noexcept;
}
