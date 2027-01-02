#include "esp_idf_version.h"
#include "sdkconfig.h"

static_assert(ESP_IDF_VERSION == ESP_IDF_VERSION_VAL(5, 5, 7), "Use ESP-IDF 5.5.7");
static_assert(CONFIG_IDF_TARGET_ESP32S3, "Cardputer ADV requires ESP32-S3");
#if !defined(CONFIG_COMPILER_STACK_CHECK_MODE_STRONG) || CONFIG_COMPILER_STACK_CHECK_MODE_STRONG != 1
#error "BasaltOS requires strong compiler stack protection"
#endif
#if !defined(CONFIG_LWIP_DNS_MAX_HOST_IP) || CONFIG_LWIP_DNS_MAX_HOST_IP != 1
#error "BasaltOS requires a single cached DNS address per hostname"
#endif

#ifdef CONFIG_BASALT_SD_SMOKE
#include "sd_card.hpp"
#include "esp_log.h"

extern "C" void app_main() {
    static basalt::device::SdCard sd;
    basalt::Card::Space space{};
    const bool ok = sd.mount() == ESP_OK && sd.space(space) == basalt::Card::Error::none;
    sd.unmount();
    ESP_LOGI("Basalt SD smoke", "Metadata check %s", ok ? "OK" : "failed");
}
#else
namespace basalt::device { void run(); }
extern "C" void app_main() { basalt::device::run(); }
#endif
