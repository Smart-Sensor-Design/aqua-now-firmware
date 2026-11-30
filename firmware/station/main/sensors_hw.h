#pragma once

#include <stdbool.h>

#include "aqn_meas.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* GPIO19 (alimentação do NTC) como saída em nível BAIXO; ADC1 canais 1 (pH), 7
 * (NTC, "ESP T+") e 2 (referência, "ESP T−"), 12 bits, 12 dB. Chamar uma vez, depois de heater_hw_init_safe(). */
esp_err_t sensors_hw_init(void);

/* Callbacks para aqn_meas_init: temp_power aciona o GPIO19 e cada leitura é UMA
 * amostra bruta do ADC (0 a 4095). */
const aqn_meas_hw_t *sensors_hw_meas(void);

/* Contagem média do pH em volts, pela calibração de fábrica do ADC (curve
 * fitting), interpolando entre contagens inteiras. Devolve false se o chip não
 * tem calibração de fábrica ou a contagem é inválida: a estação então marca
 * falha de pH (flag 3). */
bool sensors_hw_ph_volts(float counts, float *volts);

/* Mesma conversão para o canal do NTC (GPIO8, "ESP T+") e para a referência (GPIO3, "ESP T−"). Falso = temperatura
 * inválida. */
bool sensors_hw_temp_volts(float counts, float *volts);
bool sensors_hw_temp_ref_volts(float counts, float *volts);

#ifdef __cplusplus
}
#endif
