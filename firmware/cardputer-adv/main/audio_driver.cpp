#include "audio_driver.hpp"
#include "basalt/audio_test_tone.hpp"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace basalt::device {
namespace {
constexpr int rate=24000;
constexpr int timeout_ms=20;
constexpr auto caps=MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
}

bool BoardAudio::write(std::uint8_t reg,std::uint8_t value) noexcept {
    const std::uint8_t bytes[]{reg,value};
    return codec_ && i2c_master_transmit(codec_,bytes,sizeof bytes,timeout_ms)==ESP_OK;
}

bool BoardAudio::begin() noexcept {
    if (!bus_ || codec_ || tx_ || heap_caps_get_free_size(caps)<32768 ||
        heap_caps_get_largest_free_block(caps)<8192) return false;
    if (i2c_master_probe(bus_,0x18,timeout_ms)!=ESP_OK) return false;
    i2c_device_config_t dev{};
    dev.dev_addr_length=I2C_ADDR_BIT_LEN_7;
    dev.device_address=0x18;
    dev.scl_speed_hz=100000;
    if (i2c_master_bus_add_device(bus_,&dev,&codec_)!=ESP_OK) return false;

    // Fixed board mapping: MCLK pin unconnected; ES8311 derives it from BCLK.
    // 16-bit Philips I2S, both slots identical, TX only. GPIO46 not assigned.
    i2s_chan_config_t channel=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1,I2S_ROLE_MASTER);
    channel.dma_desc_num=3;
    channel.dma_frame_num=120;
    channel.auto_clear_after_cb=true;
    if (i2s_new_channel(&channel,&tx_,nullptr)!=ESP_OK) return false;
    i2s_std_config_t config{};
    config.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(rate);
    config.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);
    config.gpio_cfg.mclk=I2S_GPIO_UNUSED;
    config.gpio_cfg.bclk=GPIO_NUM_41;
    config.gpio_cfg.ws=GPIO_NUM_43;
    config.gpio_cfg.dout=GPIO_NUM_42;
    config.gpio_cfg.din=I2S_GPIO_UNUSED;
    if (i2s_channel_init_std_mode(tx_,&config)!=ESP_OK || i2s_channel_enable(tx_)!=ESP_OK) return false;
    running_=true;

    // Board-specific facts cross-checked against M5Unified's Cardputer ADV
    // speaker callback (MIT). No M5Unified code imported. Keep the DAC
    // attenuated before enabling it; never initialise the microphone path.
    codec_configured_=true;
    if (!write(0x00,0x80) || !write(0x01,0xB5) || !write(0x02,0x18) ||
        !write(0x32,0xA7) || !write(0x0D,0x01) || !write(0x12,0x00) ||
        !write(0x13,0x10) || !write(0x37,0x08)) return false;
    deadline_us_=esp_timer_get_time()+350000;
    return true;
}

bool BoardAudio::send(const std::int16_t *samples,unsigned frames) noexcept {
    if (!running_ || esp_timer_get_time()>=deadline_us_ || frames!=120) return false;
    const auto size=frames*2*sizeof(*samples);
    std::size_t written{};
    return i2s_channel_write(tx_,samples,size,&written,timeout_ms)==ESP_OK && written==size;
}

bool BoardAudio::finish() noexcept {
    bool good=true;
    // Drain at most three 5 ms buffers. On any failure still attempt every
    // downstream cleanup, and preserve failed handles for runtime retry.
    if (running_) vTaskDelay(pdMS_TO_TICKS(20)+1);
    if (codec_configured_) {
        const bool quiet=write(0x32,0x00);
        const bool down=write(0x12,0x02);
        const bool power=write(0x0D,0xFC);
        const bool reset=write(0x00,0x00);
        codec_configured_=!(quiet && down && power && reset);
        good=!codec_configured_;
    }
    if (running_) {
        if (i2s_channel_disable(tx_)==ESP_OK) running_=false;
        else good=false;
    }
    if (tx_ && !running_) {
        if (i2s_del_channel(tx_)==ESP_OK) tx_=nullptr;
        else good=false;
    }
    // A vanished codec must not strand the shared bus. Keep the error, but
    // release its driver child after stopping I2S regardless of register ACK.
    if (codec_ && !running_) {
        if (i2c_master_bus_rm_device(codec_)==ESP_OK) { codec_=nullptr; codec_configured_=false; }
        else good=false;
    }
    return good&&!tx_&&!codec_;
}

bool BoardAudio::play_test(int volume) noexcept {
    return run_audio_test(*this,volume);
}

} // namespace basalt::device
