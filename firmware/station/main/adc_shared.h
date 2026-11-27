#pragma once

#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* O driver adc_oneshot permite UM handle por unidade ADC: uma segunda chamada a
 * adc_oneshot_new_unit() para a mesma unidade falha. O pH (GPIO2, ADC1_CH1) e o
 * NTC (GPIO8, ADC1_CH7) estão ambos no ADC1, então dividem o mesmo handle; cada
 * canal ainda configura a própria atenuação.
 *
 * Padrão adaptado de adc_shared.c do Fish Finder (branch totalmente-funcional).
 *
 * Não é thread-safe: chamar só durante a inicialização, antes das tarefas. Depois
 * disso adc_oneshot_read() usa o lock da própria unidade. */
esp_err_t adc_shared_acquire_unit(adc_unit_t unit, adc_oneshot_unit_handle_t *out_handle);

#ifdef __cplusplus
}
#endif
