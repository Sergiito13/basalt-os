#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "soc/adc_channel.h"

namespace basalt::device {
int read_pin_mv() noexcept {
    static_assert(ADC1_GPIO10_CHANNEL == ADC_CHANNEL_9);
    adc_oneshot_unit_init_cfg_t config{};
    config.unit_id = ADC_UNIT_1;
    adc_oneshot_unit_handle_t unit{};
    if (adc_oneshot_new_unit(&config, &unit) != ESP_OK) return 0;

    adc_oneshot_chan_cfg_t channel{};
    channel.atten = ADC_ATTEN_DB_12;
    channel.bitwidth = ADC_BITWIDTH_DEFAULT;
    adc_cali_curve_fitting_config_t curve{};
    curve.unit_id = config.unit_id;
    curve.chan = ADC_CHANNEL_9;
    curve.atten = channel.atten;
    curve.bitwidth = channel.bitwidth;
    adc_cali_handle_t cal{};
    int raw{}, mv{};
    bool ok = adc_oneshot_config_channel(unit, curve.chan, &channel) == ESP_OK &&
              adc_cali_create_scheme_curve_fitting(&curve, &cal) == ESP_OK;
    if (ok) {
        ok = adc_oneshot_read(unit, curve.chan, &raw) == ESP_OK &&
             raw > 0 && raw < 4095 && adc_cali_raw_to_voltage(cal, raw, &mv) == ESP_OK;
        if (adc_cali_delete_scheme_curve_fitting(cal) != ESP_OK) ok = false;
    }
    if (adc_oneshot_del_unit(unit) != ESP_OK) ok = false;
    return ok ? mv : 0;
}
} // namespace basalt::device
