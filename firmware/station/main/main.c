#include "aqn_board.h"
#include "esp_app_desc.h"
#include "esp_log.h"

static const char *TAG = "aquanow";

void app_main(void)
{
    ESP_LOGI(TAG, "AquaNow estação %s", esp_app_get_description()->version);
    ESP_LOGI(TAG, "pinos: pH=GPIO%d NTC=GPIO%d NTC_alim=GPIO%d aquecedor=GPIO%d",
             AQN_PIN_PH_ADC, AQN_PIN_TEMP_ADC, AQN_PIN_TEMP_POWER, AQN_PIN_HEATER);
}
