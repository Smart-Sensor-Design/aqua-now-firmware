#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "aqn_cfg.h"
#include "aqn_meas.h"
#include "aqn_pid.h"
#include "aqn_window.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Lógica de integração da estação, SEM FreeRTOS nem GPIO: recebe o evento da medição
 * e o instante, e devolve o nível do aquecedor. A tarefa do ESP-IDF só entrega
 * hardware e tempo. Fica aqui, e não na tarefa, para ser testada no PC: foi nesta
 * fronteira (evento da medição -> temperatura -> intertravamento) que a revisão
 * achou o contato intermitente do NTC virando temperatura falsa "válida".
 *
 * Uma chamada por passo de 1 ms. Todas as dúvidas resolvem para aquecedor desligado:
 * leitura inválida, leitura vencida (AQN_TEMP_MAX_AGE_MS), boot sem leitura válida,
 * T > Tmax. O intertravamento é avaliado em TODO passo, nunca espera a janela.
 *
 * Fase 1: só "tipo C em modo setpoint fixo, habilitado" controla; os modos ΔT ficam
 * com o aquecedor desligado até existir a referência (Fase 2). O PID roda a cada
 * janela e o tempo ligado vale a partir da janela seguinte. */

#define AQN_CTRL_WINDOW_MS  10000u   /* janela do PID e do aquecedor */
#define AQN_CTRL_MIN_ON_MS   1000u   /* tempo mínimo ligado */

typedef struct {
    aqn_meas_out_t ev;      /* evento da medição neste passo (AQN_MEAS_EV_NONE se nenhum) */
    bool ph_volts_ok;       /* a cola converteu a contagem do pH em volts (só no evento PH) */
    float ph_volts;
    bool temp_volts_ok;     /* a cola converteu a contagem do NTC em volts (só no evento TEMP) */
    float temp_volts;
    bool temp_ref_volts_ok; /* a cola converteu a referência "ESP T−" (ev.ref_mean_counts) em volts */
    float temp_ref_volts;
} aqn_ctrl_in_t;

typedef struct {
    bool heater;            /* nível do GPIO7 neste passo */
    float temp_c;           /* última temperatura válida; NAN até a primeira */
    bool temp_valid;        /* a leitura vale agora (válida e dentro de AQN_TEMP_MAX_AGE_MS) */
    float ph;
    bool ph_valid;
    float setpoint_c;
    float duty;             /* 0..1 do PID, no início da última janela */
    uint32_t flags;         /* AQN_FLAG_* de aqn_safety.h */
    bool event;             /* houve evento neste passo: a cola publica e registra */
} aqn_ctrl_out_t;

typedef struct {
    aqn_cfg_t cfg;
    aqn_pid_t pid;
    aqn_window_t win;
    bool control_active;
    float setpoint_c, tmax_c;
    float temp_c;
    bool temp_last_ok, have_temp, had_valid;
    uint32_t temp_at;
    float ph;
    bool ph_ok, ph_seen;
    float duty;
    bool pid_ran;
    uint32_t last_pid_ms;
    /* Aquecedor SEMPRE ligado (GPIO7 alto em todo passo), a estação só monitora a temperatura:
     * a temperatura, os flags (OVERTEMP, TEMP_SENSOR) e o pH continuam sendo calculados e
     * publicados, mas NENHUM intertravamento nem o PID desliga o aquecedor. Desligado por
     * padrão (aqn_ctrl_init); quem liga é a cola (Kconfig AQN_AQUECEDOR_SEMPRE_LIGADO). */
    bool always_on;
} aqn_ctrl_t;

void aqn_ctrl_init(aqn_ctrl_t *c, const aqn_cfg_t *cfg);
aqn_ctrl_out_t aqn_ctrl_step(aqn_ctrl_t *c, const aqn_ctrl_in_t *in, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
