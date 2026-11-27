#include "adc_shared.h"

#include <string.h>

#include "esp_log.h"

static const char *TAG = "adc_shared";

/* Índice 0 = ADC_UNIT_1, índice 1 = ADC_UNIT_2. */
static adc_oneshot_unit_handle_t s_units[2];

esp_err_t adc_shared_acquire_unit(adc_unit_t unit, adc_oneshot_unit_handle_t *out_handle)
{
    if (out_handle == NULL || (unit != ADC_UNIT_1 && unit != ADC_UNIT_2)) {
        return ESP_ERR_INVALID_ARG;
    }
    const int idx = (unit == ADC_UNIT_1) ? 0 : 1;

    if (s_units[idx] != NULL) {
        *out_handle = s_units[idx];
        return ESP_OK;
    }

    adc_oneshot_unit_init_cfg_t init_cfg;
    memset(&init_cfg, 0, sizeof init_cfg);
    init_cfg.unit_id = unit;

    const esp_err_t err = adc_oneshot_new_unit(&init_cfg, &s_units[idx]);
    if (err != ESP_OK) {
        s_units[idx] = NULL;
        ESP_LOGE(TAG, "falha ao criar a unidade ADC%d: %s", idx + 1, esp_err_to_name(err));
        return err;
    }
    *out_handle = s_units[idx];
    return ESP_OK;
}
