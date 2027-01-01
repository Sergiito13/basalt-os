#include "motion_driver.hpp"
#include "bmi270_config.hpp"
#include "esp_timer.h"
#include <algorithm>
#include <cstring>

namespace basalt::device {
namespace {
constexpr int timeout=20;
constexpr std::uint8_t chip_id=0x24;
}
bool BoardMotion::write_bytes(std::uint8_t reg,const std::uint8_t *bytes,unsigned size) noexcept {
    std::uint8_t packet[33]{reg};
    if (!chip_ || size>32) return false;
    std::memcpy(packet+1,bytes,size);
    return i2c_master_transmit(chip_,packet,size+1,timeout)==ESP_OK;
}
bool BoardMotion::write(std::uint8_t reg,std::uint8_t val) noexcept { return write_bytes(reg,&val,1); }
bool BoardMotion::read_bytes(std::uint8_t reg,std::uint8_t *bytes,unsigned size) noexcept {
    return chip_ && i2c_master_transmit_receive(chip_,&reg,1,bytes,size,timeout)==ESP_OK;
}
bool BoardMotion::begin() noexcept {
    if (!bus_ || chip_ || dirty_) return false;
    phase_=Phase::identify; offset_=0; ready_at_=0; identified_=dirty_=false;
    return true;
}
MotionRead BoardMotion::read(MotionSample &sample) noexcept {
    if (esp_timer_get_time()<ready_at_) return MotionRead::pending;
    std::uint8_t value{};
    switch (phase_) {
    case Phase::identify:
        // Board schematic gives 0x69; Bosch also documents 0x68. Read ID before writes.
        if (offset_>=2 || !bus_) return MotionRead::unavailable;
        {
            i2c_device_config_t dev{};
            dev.dev_addr_length=I2C_ADDR_BIT_LEN_7;
            dev.device_address=offset_++==0 ? 0x69 : 0x68;
            dev.scl_speed_hz=100000;
            i2c_master_dev_handle_t opened{};
            if (i2c_master_bus_add_device(bus_,&dev,&opened)!=ESP_OK) return MotionRead::failed;
            chip_=opened;
            if (!read_bytes(0,&value,1) || value!=chip_id) {
                if (i2c_master_bus_rm_device(chip_)!=ESP_OK) return MotionRead::failed;
                chip_=nullptr;
                return MotionRead::pending;
            }
            last_address_=static_cast<std::uint8_t>(dev.device_address);
        }
        identified_=true; offset_=0; phase_=Phase::reset; break;
    case Phase::reset:
        dirty_=true; // A timed-out register write might have reached the chip.
        if (!write(0x7e,0xb6)) return MotionRead::failed;
        ready_at_=esp_timer_get_time()+5000; phase_=Phase::awake; break;
    case Phase::awake:
        if (!write(0x7c,0x00)) return MotionRead::failed;
        ready_at_=esp_timer_get_time()+1000; phase_=Phase::init; break;
    case Phase::init:
        if (!write(0x59,0)) return MotionRead::failed;
        phase_=Phase::upload; break;
    case Phase::upload: {
        const auto word=offset_/2;
        const std::uint8_t address[]{static_cast<std::uint8_t>(word&15),static_cast<std::uint8_t>(word>>4)};
        const auto count=std::min<unsigned>(32,sizeof(bmi270_config)-offset_);
        if (!write_bytes(0x5b,address,2) || !write_bytes(0x5e,bmi270_config+offset_,count)) return MotionRead::failed;
        offset_+=count;
        if (offset_==sizeof(bmi270_config)) phase_=Phase::commit;
        break;
    }
    case Phase::commit:
        if (!write(0x59,1)) return MotionRead::failed;
        ready_at_=esp_timer_get_time()+150000; phase_=Phase::verify; break;
    case Phase::verify:
        if (!read_bytes(0x21,&value,1) || (value&15)!=1) return MotionRead::failed;
        phase_=Phase::acc; break;
    case Phase::acc: {
        // ACC_CONF: filter performance, normal bandwidth, 25Hz; ACC_RANGE: +/-4g.
        const std::uint8_t conf[]{0xa6,0x01};
        if (!write_bytes(0x40,conf,2)) return MotionRead::failed;
        phase_=Phase::gyro; break;
    }
    case Phase::gyro: {
        // GYR_CONF: performance, normal bandwidth, 25Hz; GYR_RANGE: +/-500dps.
        const std::uint8_t conf[]{0xe6,0x02};
        if (!write_bytes(0x42,conf,2)) return MotionRead::failed;
        phase_=Phase::enable; break;
    }
    case Phase::enable:
        if (!write(0x7d,0x06)) return MotionRead::failed;
        ready_at_=esp_timer_get_time()+100000; phase_=Phase::sample; break;
    case Phase::sample: {
        if (!read_bytes(0x03,&value,1)) return MotionRead::failed;
        if ((value&0xc0)!=0xc0) return MotionRead::pending;
        std::uint8_t data[12]{};
        if (!read_bytes(0x0c,data,sizeof data)) return MotionRead::failed;
        sample=decode_motion(data);
        return MotionRead::sample;
    }
    case Phase::idle: return MotionRead::failed;
    }
    return MotionRead::pending;
}
bool BoardMotion::stop() noexcept {
    phase_=Phase::idle;
    // A detached child is not proof the chip powered down. Retain uncertainty
    // and retry only the last verified address with a fresh identity check.
    if (!chip_ && dirty_) {
        if (!bus_ || !last_address_) return false;
        i2c_device_config_t dev{};
        dev.dev_addr_length=I2C_ADDR_BIT_LEN_7;
        dev.device_address=last_address_;
        dev.scl_speed_hz=100000;
        i2c_master_dev_handle_t opened{};
        if (i2c_master_bus_add_device(bus_,&dev,&opened)!=ESP_OK) return false;
        chip_=opened;
        std::uint8_t id{};
        identified_=read_bytes(0,&id,1) && id==chip_id;
    }
    if (chip_ && identified_ && dirty_) {
        // Attempt both operations even if the first write fails.
        const bool disabled=write(0x7d,0);
        const bool powersave=write(0x7c,1);
        if (disabled && powersave) dirty_=false;
    }
    // Do not strand keyboard recovery on failure to power down the sensor.
    // Failed driver removal does retain the child and forbids bus teardown.
    if (chip_) {
        if (i2c_master_bus_rm_device(chip_)!=ESP_OK) return false;
        chip_=nullptr; identified_=false;
    }
    return !dirty_;
}
}
