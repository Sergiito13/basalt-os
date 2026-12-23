#pragma once

#include "driver/i2c_master.h"
#include "peripheral_recovery.hpp"
#include <cstdint>

namespace basalt::device {
struct KeyboardController {
    i2c_master_bus_handle_t bus{};
    i2c_master_dev_handle_t chip{};
    PeripheralLease lease;

    bool read(std::uint8_t reg, std::uint8_t &value) {
        return i2c_master_transmit_receive(chip, &reg, 1, &value, 1, 50) == ESP_OK;
    }

    bool write(std::uint8_t reg, std::uint8_t value) {
        const std::uint8_t data[] = {reg, value};
        return i2c_master_transmit(chip, data, sizeof data, 50) == ESP_OK;
    }

    bool configure(std::uint8_t reg, std::uint8_t value) {
        std::uint8_t actual{};
        return write(reg, value) && read(reg, actual) && actual == value;
    }

    bool discard_pending() {
        std::uint8_t n{}, ignored{};
        if (!read(3, n) || n > 10) return false;
        while (n--) if (!read(4, ignored)) return false;
        return write(2, 9);
    }

    bool start() {
        if (lease.pending() && !close()) return false;
        i2c_master_bus_config_t config{};
        config.i2c_port = I2C_NUM_0;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.sda_io_num = GPIO_NUM_8;
        config.scl_io_num = GPIO_NUM_9;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = true;
        i2c_master_bus_handle_t opened{};
        if (i2c_new_master_bus(&config, &opened) != ESP_OK) return false;
        bus = opened;
        lease.acquired_bus();
        i2c_device_config_t dev{};
        dev.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        dev.device_address = 0x34;
        dev.scl_speed_hz = 100000;
        i2c_master_dev_handle_t added{};
        if (i2c_master_bus_add_device(bus, &dev, &added) != ESP_OK) return false;
        chip = added;
        lease.acquired_child();
        // KP_GPIO1..3, then CFG with key and overflow reporting enabled.
        if (!configure(0x1d, 0x7f) || !configure(0x1e, 0xff) ||
            !configure(0x1f, 0) || !configure(1, 9)) return false;
        if (!discard_pending()) return false;
        lease.enable();
        return true;
    }

    bool close() noexcept {
        return lease.release([&] {
            if (i2c_master_bus_rm_device(chip) != ESP_OK) return false;
            chip = nullptr;
            return true;
        }, [&] {
            if (i2c_del_master_bus(bus) != ESP_OK) return false;
            bus = nullptr;
            return true;
        });
    }

    ~KeyboardController() { close(); }
};
} // namespace basalt::device
