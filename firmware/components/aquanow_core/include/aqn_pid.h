#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PID com antecipação para o aquecedor (o aquecedor só aquece: a saída é um
 * ciclo de trabalho de 0 a duty_max, nunca negativo).
 *
 *   duty = clamp( kp·e + I + kd·de/dt
 *                 + ff_rate_gain · taxa_da_referência
 *                 + ff_loss_per_c · ΔT ,  0, duty_max )          e = setpoint − medida
 *
 * - antecipação: a taxa de variação da referência (°C/min) acompanha o
 *   aquecimento matinal dos tanques naturais sem atraso; a perda estimada é
 *   proporcional ao ΔT;
 * - anti-windup por integração condicional, com a integral limitada a
 *   [0, duty_max];
 * - setpoint ou medida NaN dão duty 0 e não alteram o estado (uma leitura
 *   inválida nunca vira potência nem contamina o integrador). */

typedef struct {
    float kp, ki, kd;
    float i_term, prev_err;
    float duty_max;       /* limite de potência, 0..1 */
    float ff_loss_per_c;  /* duty por °C de ΔT */
    float ff_rate_gain;   /* duty por (°C/min) da referência */
    bool has_prev;
} aqn_pid_t;

void  aqn_pid_init(aqn_pid_t *p, float kp, float ki, float kd,
                   float duty_max, float ff_loss_per_c, float ff_rate_gain);
void  aqn_pid_reset(aqn_pid_t *p);

/* ref_rate em °C/min; delta_t_c em °C; dt_s em segundos. Devolve 0..duty_max. */
float aqn_pid_step(aqn_pid_t *p, float setpoint_c, float meas_c,
                   float ref_rate_c_per_min, float delta_t_c, float dt_s);

#ifdef __cplusplus
}
#endif
