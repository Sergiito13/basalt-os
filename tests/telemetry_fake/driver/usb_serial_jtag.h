#pragma once
#include "esp_system.h"
#include <cstddef>
struct usb_serial_jtag_driver_config_t {unsigned tx_buffer_size{},rx_buffer_size{};};
bool usb_serial_jtag_is_connected(); bool usb_serial_jtag_is_driver_installed();
int usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t*); int usb_serial_jtag_driver_uninstall();
int usb_serial_jtag_wait_tx_done(unsigned); int usb_serial_jtag_write_bytes(const void*,std::size_t,unsigned);
