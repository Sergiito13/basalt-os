#include "basalt/pixel_ui.hpp"
#include "display.hpp"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace basalt::device {
namespace {
DMA_ATTR std::uint16_t pixels[strip_rows * screen_width];
esp_lcd_panel_io_handle_t io{};
esp_lcd_panel_handle_t panel{};
bool owns_bus = false;
bool pwm = false;
unsigned current = 0;
PanelPower panel_power;
constexpr auto mode = LEDC_LOW_SPEED_MODE;
constexpr auto channel = LEDC_CHANNEL_0;

// GPIO38 also powers RGB. Never drive the RGB data line.
bool backlight() {
    ledc_timer_config_t timer{};
    timer.speed_mode = mode;
    timer.timer_num = LEDC_TIMER_0;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.freq_hz = 5000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    ledc_channel_config_t light{};
    light.gpio_num = GPIO_NUM_38;
    light.speed_mode = mode;
    light.channel = channel;
    light.timer_sel = timer.timer_num;
    current = 0;
    panel_power.reset();
    pwm = ledc_timer_config(&timer) == ESP_OK && ledc_channel_config(&light) == ESP_OK;
    return pwm;
}

bool done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *context) {
    BaseType_t wake = pdFALSE;
    vTaskNotifyGiveFromISR(static_cast<TaskHandle_t>(context), &wake);
    return wake == pdTRUE;
}
} // namespace

// Called only by app_main. Deleting the IO drains any pending DMA before reuse.
bool close_display() {
    if (pwm) ledc_stop(mode, channel, 0);
    pwm = false;
    gpio_set_level(GPIO_NUM_38, 0);
    if (panel && esp_lcd_panel_del(panel) != ESP_OK) return false;
    panel = nullptr;
    if (io && esp_lcd_panel_io_del(io) != ESP_OK) return false;
    io = nullptr;
    if (owns_bus && spi_bus_free(SPI3_HOST) != ESP_OK) return false;
    owns_bus = false;
    ulTaskNotifyTake(pdTRUE, 0);
    return true;
}

bool open_display() {
    // A previous teardown failed. Retry close before reusing the DMA buffer.
    if (panel || io || owns_bus) return false;
    if (gpio_set_direction(GPIO_NUM_38, GPIO_MODE_OUTPUT) != ESP_OK ||
        gpio_set_level(GPIO_NUM_38, 0) != ESP_OK || !backlight()) return false;
    spi_bus_config_t bus{};
    bus.mosi_io_num = 35;
    bus.sclk_io_num = 36;
    bus.miso_io_num = bus.quadwp_io_num = bus.quadhd_io_num = -1;
    bus.data4_io_num = bus.data5_io_num = bus.data6_io_num = bus.data7_io_num = -1;
    bus.max_transfer_sz = sizeof pixels;
    if (spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
    owns_bus = true;
    esp_lcd_panel_io_spi_config_t spi{};
    spi.cs_gpio_num = 37;
    spi.dc_gpio_num = 34;
    spi.pclk_hz = 10000000;
    spi.trans_queue_depth = 1;
    spi.lcd_cmd_bits = spi.lcd_param_bits = 8;
    spi.flags.sio_mode = true;
    spi.on_color_trans_done = done;
    spi.user_ctx = xTaskGetCurrentTaskHandle();
    if (esp_lcd_new_panel_io_spi(SPI3_HOST, &spi, &io) != ESP_OK) return false;

    esp_lcd_panel_dev_config_t config{};
    config.reset_gpio_num = 33;
    config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR;
    config.bits_per_pixel = 16;
    if (esp_lcd_new_panel_st7789(io, &config, &panel) != ESP_OK ||
        esp_lcd_panel_reset(panel) != ESP_OK) return false;
    vTaskDelay(pdMS_TO_TICKS(150));
    // M5GFX RDDID has one dummy bit before the first ID byte.
    std::uint8_t id[4]{};
    if (esp_lcd_panel_io_rx_param(io, 0x04, id, sizeof id) != ESP_OK ||
        !expected_id(id[0], id[1]))
        ESP_LOGW("Basalt LCD", "RDDID inconclusive; using fixed ADV ST7789 profile");
    // Match M5GFX's ST7789 LCMCTRL and rotation 1 refresh direction.
    constexpr std::uint8_t lcm = 0x0c;
    constexpr std::uint8_t madctl = 0x20 | 0x40 | 0x04 | 0x08; // MV, MX, MH, BGR
    return esp_lcd_panel_init(panel) == ESP_OK &&
           esp_lcd_panel_io_tx_param(io, 0xc0, &lcm, 1) == ESP_OK &&
           esp_lcd_panel_swap_xy(panel, true) == ESP_OK &&
           esp_lcd_panel_mirror(panel, true, false) == ESP_OK &&
           esp_lcd_panel_io_tx_param(io, 0x36, &madctl, 1) == ESP_OK &&
           esp_lcd_panel_set_gap(panel, 40, 240 - 135 - 52) == ESP_OK &&
           esp_lcd_panel_invert_color(panel, true) == ESP_OK &&
           esp_lcd_panel_disp_on_off(panel, true) == ESP_OK;
}

bool paint(const UiState &state, int brightness, Redraw redraw) {
    const auto render = [&](int y, int slot) {
        auto *line = pixels + slot * screen_width;
        render_row(state, y, line);
        for (int x = 0; x < screen_width; ++x) line[x] = wire565(line[x]);
    };
    const auto submit = [](int top, int end) {
        return esp_lcd_panel_draw_bitmap(panel, 0, top, screen_width, end, pixels) == ESP_OK;
    };
    const auto wait = [] { return ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(250)) == 1; };
    const auto light = [](int percent) {
        const auto target = duty(percent);
        if (target == current) return true;
        if (ledc_set_duty_and_update(mode, channel, target, 0) != ESP_OK) return false;
        current = target;
        return true;
    };
    return panel_power.present(brightness, redraw, light,
        [](bool on) { return esp_lcd_panel_disp_on_off(panel, on) == ESP_OK; },
        [&](Redraw requested) { return send_frame(requested, state, render, submit, wait); });
}
} // namespace basalt::device
