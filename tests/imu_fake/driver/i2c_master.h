#pragma once
#include <cstddef>
#include <cstdint>
using esp_err_t=int;
inline constexpr esp_err_t ESP_OK=0;
struct FakeBus; struct FakeChip;
using i2c_master_bus_handle_t=FakeBus*;
using i2c_master_dev_handle_t=FakeChip*;
inline constexpr int I2C_ADDR_BIT_LEN_7=7;
struct i2c_device_config_t { int dev_addr_length{}; std::uint16_t device_address{}; std::uint32_t scl_speed_hz{}; };
esp_err_t i2c_master_bus_add_device(i2c_master_bus_handle_t,const i2c_device_config_t*,i2c_master_dev_handle_t*);
esp_err_t i2c_master_bus_rm_device(i2c_master_dev_handle_t);
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t,const std::uint8_t*,std::size_t,int);
esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t,const std::uint8_t*,std::size_t,std::uint8_t*,std::size_t,int);
