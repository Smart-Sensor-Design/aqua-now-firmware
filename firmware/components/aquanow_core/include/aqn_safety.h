#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Intertravamentos do aquecedor, boot seguro e contingência da referência.
 * Independem do PID: quem decide se o aquecedor PODE ligar é esta lógica, e o
 * PID só decide quanto. Todas as dúvidas (NaN, leitura ausente, limite inválido)
 * resolvem para "aquecedor desligado". */

/* Bits de flags da telemetria, na numeração da especificação inicial. Os de
 * hardware que não aparece no esquemático atual (rede elétrica, boia, corrente,
 * umidade) ficam reservados. */
#define AQN_FLAG_HEATER_ENABLED (1u << 1)
#define AQN_FLAG_TEMP_SENSOR    (1u << 2)    /* falha ou fora de 0 a 50 °C */
#define AQN_FLAG_PH_SENSOR      (1u << 3)
#define AQN_FLAG_OVERTEMP       (1u << 4)
#define AQN_FLAG_NO_REFERENCE   (1u << 6)
#define AQN_FLAG_CONTINGENCY    (1u << 12)

typedef struct {
    bool  temp_valid;
    float temp_c;
    float tmax_c;
    bool  heater_enabled;
    bool  had_valid_reading;   /* houve ao menos uma leitura válida desde o boot */
} aqn_safety_in_t;

typedef struct {
    bool     heater_allowed;
    uint32_t flags;
} aqn_safety_out_t;

/* heater_allowed só se: habilitado, houve leitura válida desde o boot, a leitura
 * atual é válida e está entre 0 e 50 °C (inclusive) e temp_c <= tmax_c (T igual a
 * Tmax ainda é permitido; só T > Tmax desliga). Flags: HEATER_ENABLED espelha a
 * entrada; TEMP_SENSOR se a leitura é inválida, NaN ou fora de 0 a 50 °C;
 * OVERTEMP se temp_c > tmax_c. */
aqn_safety_out_t aqn_safety_eval(const aqn_safety_in_t *in);

/* Validade da leitura de temperatura. Se a medição travar, a última temperatura
 * não pode manter o aquecedor ligado: a leitura vale por max_age_ms (cerca de 3
 * ciclos de medição) e, vencida ou inexistente, conta como inválida. A idade usa
 * subtração sem sinal, então a volta do contador de ms não a falsifica. */
#define AQN_TEMP_MAX_AGE_MS 5000u
bool aqn_temp_is_fresh(bool have_reading, uint32_t last_reading_ms, uint32_t now_ms,
                       uint32_t max_age_ms);

typedef enum { AQN_REF_NORMAL, AQN_REF_HOLD, AQN_REF_SAFE } aqn_ref_state_t;

/* Idade da última referência recebida: até 600 s NORMAL; até 21 600 s HOLD
 * (mantém o último setpoint); acima disso SAFE (setpoint fixo de segurança). */
aqn_ref_state_t aqn_ref_state(uint32_t age_s);

/* HOLD: NO_REFERENCE. SAFE: NO_REFERENCE | CONTINGENCY. NORMAL: 0. */
uint32_t aqn_ref_flags(aqn_ref_state_t st);

/* NORMAL usa live_c, HOLD usa last_c, SAFE (e qualquer valor desconhecido) usa safe_c. */
float aqn_setpoint_select(aqn_ref_state_t st, float live_c, float last_c, float safe_c);

#ifdef __cplusplus
}
#endif
