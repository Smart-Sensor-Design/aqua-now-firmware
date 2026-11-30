#include "sensors_hw.h"

#include <math.h>

#include "adc_shared.h"
#include "aqn_board.h"
#include "driver/gpio.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"

static const char *TAG = "sensors_hw";

#define AQN_ADC_UNIT   ADC_UNIT_1
#define AQN_ADC_ATTEN  ADC_ATTEN_DB_12
#define AQN_ADC_WIDTH  ADC_BITWIDTH_12
#define AQN_ADC_MAXRAW 4095

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali_ph;
static bool s_cali_ph_ok;
static adc_cali_handle_t s_cali_temp;
static bool s_cali_temp_ok;
static adc_cali_handle_t s_cali_ref;
static bool s_cali_ref_ok;

static void cb_temp_power(bool on, void *ctx)
{
    (void)ctx;
    gpio_set_level(AQN_PIN_TEMP_POWER, on ? 1 : 0);
}

static bool read_raw(int channel, float *counts)
{
    int raw = 0;
    if (s_adc == NULL || adc_oneshot_read(s_adc, (adc_channel_t)channel, &raw) != ESP_OK) {
        return false;
    }
    *counts = (float)raw;
    return true;
}

static bool cb_read_ph(float *counts, void *ctx)
{
    (void)ctx;
    return read_raw(AQN_ADC1_CH_PH, counts);
}

static bool cb_read_temp(float *counts, void *ctx)
{
    (void)ctx;
    return read_raw(AQN_ADC1_CH_TEMP, counts);
}

static bool cb_read_temp_ref(float *counts, void *ctx)
{
    (void)ctx;
    return read_raw(AQN_ADC1_CH_TEMP_REF, counts);
}

static const aqn_meas_hw_t s_meas_hw = {
    .temp_power = cb_temp_power,
    .read_ph_raw = cb_read_ph,
    .read_temp_raw = cb_read_temp,
    .ctx = NULL,
    .read_temp_ref_raw = cb_read_temp_ref,
};

const aqn_meas_hw_t *sensors_hw_meas(void)
{
    return &s_meas_hw;
}

esp_err_t sensors_hw_init(void)
{
    /* GPIO19 é o D- da USB nativa do S3: gpio_config o assume como GPIO e
     * desliga o pad USB (o console fica na UART0). NTC desenergizado desde o
     * primeiro instante: registrador em baixo antes de virar saída. */
    gpio_set_level(AQN_PIN_TEMP_POWER, 0);
    const gpio_config_t io = {
        .pin_bit_mask = 1ULL << AQN_PIN_TEMP_POWER,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&io);
    if (err != ESP_OK) {
        return err;
    }
    gpio_set_level(AQN_PIN_TEMP_POWER, 0);

    err = adc_shared_acquire_unit(AQN_ADC_UNIT, &s_adc);
    if (err != ESP_OK) {
        return err;
    }

    const adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = AQN_ADC_ATTEN,
        .bitwidth = AQN_ADC_WIDTH,
    };
    err = adc_oneshot_config_channel(s_adc, (adc_channel_t)AQN_ADC1_CH_PH, &chan_cfg);
    if (err != ESP_OK) {
        return err;
    }
    err = adc_oneshot_config_channel(s_adc, (adc_channel_t)AQN_ADC1_CH_TEMP, &chan_cfg);
    if (err != ESP_OK) {
        return err;
    }
    err = adc_oneshot_config_channel(s_adc, (adc_channel_t)AQN_ADC1_CH_TEMP_REF, &chan_cfg);
    if (err != ESP_OK) {
        return err;
    }

    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = AQN_ADC_UNIT,
        .chan = (adc_channel_t)AQN_ADC1_CH_PH,
        .atten = AQN_ADC_ATTEN,
        .bitwidth = AQN_ADC_WIDTH,
    };
    s_cali_ph_ok = (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali_ph) == ESP_OK);
    if (!s_cali_ph_ok) {
        ESP_LOGW(TAG, "sem calibração de fábrica do ADC: o pH ficará inválido (flag 3)");
    }
    const adc_cali_curve_fitting_config_t cali_temp_cfg = {
        .unit_id = AQN_ADC_UNIT,
        .chan = (adc_channel_t)AQN_ADC1_CH_TEMP,
        .atten = AQN_ADC_ATTEN,
        .bitwidth = AQN_ADC_WIDTH,
    };
    s_cali_temp_ok = (adc_cali_create_scheme_curve_fitting(&cali_temp_cfg, &s_cali_temp) == ESP_OK);
    if (!s_cali_temp_ok) {
        ESP_LOGW(TAG, "sem calibração de fábrica do ADC no canal do NTC: a temperatura ficará inválida");
    }
    const adc_cali_curve_fitting_config_t cali_ref_cfg = {
        .unit_id = AQN_ADC_UNIT,
        .chan = (adc_channel_t)AQN_ADC1_CH_TEMP_REF,
        .atten = AQN_ADC_ATTEN,
        .bitwidth = AQN_ADC_WIDTH,
    };
    s_cali_ref_ok = (adc_cali_create_scheme_curve_fitting(&cali_ref_cfg, &s_cali_ref) == ESP_OK);
    if (!s_cali_ref_ok) {
        ESP_LOGW(TAG, "sem calibração de fábrica do ADC no canal da referência do NTC: a temperatura ficará inválida");
    }
    return ESP_OK;
}

/* Contagem média (fracionária) em volts pela calibração de fábrica do ADC, interpolando entre as contagens inteiras. */
static bool contagem_em_volts(adc_cali_handle_t cali, bool ok, float counts, float *volts)
{
    if (!ok || isnan(counts) || counts < 0.0f || counts > (float)AQN_ADC_MAXRAW) {
        return false;
    }
    const int lo = (int)floorf(counts);
    const int hi = lo < AQN_ADC_MAXRAW ? lo + 1 : lo;
    int mv_lo = 0, mv_hi = 0;
    if (adc_cali_raw_to_voltage(cali, lo, &mv_lo) != ESP_OK ||
        adc_cali_raw_to_voltage(cali, hi, &mv_hi) != ESP_OK) {
        return false;
    }
    const float frac = counts - (float)lo;
    *volts = ((float)mv_lo + frac * (float)(mv_hi - mv_lo)) / 1000.0f;
    return true;
}

bool sensors_hw_ph_volts(float counts, float *volts)
{
    return contagem_em_volts(s_cali_ph, s_cali_ph_ok, counts, volts);
}

bool sensors_hw_temp_volts(float counts, float *volts)
{
    return contagem_em_volts(s_cali_temp, s_cali_temp_ok, counts, volts);
}

bool sensors_hw_temp_ref_volts(float counts, float *volts)
{
    return contagem_em_volts(s_cali_ref, s_cali_ref_ok, counts, volts);
}
