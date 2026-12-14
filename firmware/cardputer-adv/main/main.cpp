#include "basalt/shell.hpp"
#include "sd_card.hpp"

#include "esp_log.h"

namespace {
constexpr char tag[] = "Basalt SD";
}

extern "C" void app_main() {
    basalt::device::SdCard sd;
    const auto status = sd.mount();
    if (status != ESP_OK)
        ESP_LOGW(tag, "Tarjeta no montada: %s", esp_err_to_name(status));
    basalt::Shell shell{basalt::Card{sd}};
    // A one-shot serial smoke target; no keyboard, display or writes to the card.
    for (const char *command : {"ls", "df"}) {
        ESP_LOGI(tag, "bs> %s", command);
        for (const char *ch = command; *ch; ++ch) shell.type(*ch);
        shell.submit();
        for (const auto &line : shell.lines())
            if (line.value.front()) ESP_LOGI(tag, "%s", line.value.data());
    }
}
