#pragma once
#include "esp_system.h"
using temperature_sensor_handle_t=void*;
struct temperature_sensor_config_t {int range_min,range_max;};
#define TEMPERATURE_SENSOR_CONFIG_DEFAULT(min,max) {min,max}
int temperature_sensor_install(const temperature_sensor_config_t*,temperature_sensor_handle_t*);
int temperature_sensor_enable(temperature_sensor_handle_t); int temperature_sensor_get_celsius(temperature_sensor_handle_t,float*);
int temperature_sensor_disable(temperature_sensor_handle_t); int temperature_sensor_uninstall(temperature_sensor_handle_t);
