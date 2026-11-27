#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "aqn_cfg.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float temp_c;
    bool temp_valid;
    float ph;
    bool ph_valid;
    float setpoint_c;
    float duty;          /* 0..1, calculado pelo PID no início da última janela */
    bool heater_on;      /* nível atual do GPIO7 */
    uint32_t flags;      /* AQN_FLAG_* de aqn_safety.h */
} aqn_state_t;

/* Cria a tarefa de controle (passo de 1 ms): medição exclusiva pH ↔ temperatura,
 * PID por janela de 10 s e intertravamentos. Nesta fase só os modos "desligado"
 * e "setpoint fixo" controlam o aquecedor; os modos ΔT dependem do beacon (Fase 2)
 * e ficam com o aquecedor desligado. cfg é copiada. */
void control_task_start(const aqn_cfg_t *cfg);

aqn_state_t control_task_get_state(void);

#ifdef __cplusplus
}
#endif
