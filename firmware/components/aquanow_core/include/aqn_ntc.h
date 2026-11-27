#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Conversão do NTC 10 kΩ (β 3950) lido pelo ADC de 12 bits em temperatura.
 *
 * A fórmula é a de temperature_monitor.c do Fish Finder (branch
 * totalmente-funcional): R = series_ohm / (4095 / raw - 1), equação Beta, depois
 * a correção por sonda.
 *
 * ATENÇÃO: essa fórmula equivale a NTC no lado do GND e resistor em série no
 * 3,3 V, ou seja, temperatura MAIOR dá contagem MENOR (o comentário do código
 * do Fish Finder diz o contrário). A topologia real da placa AquaNow vem das
 * folhas restantes do esquemático; test_ntc.c fixa o comportamento atual para
 * que qualquer mudança falhe de forma visível. */

typedef struct {
    float series_ohm;  /* resistor efetivo; padrão 12520 (Fish Finder, commit 6bd6ec2) */
    float r0_ohm;      /* resistência do NTC em t0_c; 10000 */
    float t0_c;        /* 25 */
    float beta;        /* 3950 */
    float gain;        /* correção por sonda: T = gain * T_beta + offset_c; padrão 1 */
    float offset_c;    /* padrão 0 */
} aqn_ntc_cal_t;

aqn_ntc_cal_t aqn_ntc_cal_default(void);

/* adc_avg: contagem média do ADC (0..4095). Devolve °C, ou NAN se a contagem
 * for <= 0 (em curto), >= 4095 (aberto) ou NaN. */
float aqn_ntc_raw_to_celsius(float adc_avg, const aqn_ntc_cal_t *cal);

/* Ajusta t_ref ≈ gain * t_meas + offset_c por mínimos quadrados (calibração em
 * banho de 3 pontos: 15, 25 e 35 °C). Devolve 0, ou -1 se n < 2 ou se as
 * medidas não variam. */
int aqn_ntc_fit_linear(const float *t_meas, const float *t_ref, int n,
                       float *gain, float *offset_c);

#ifdef __cplusplus
}
#endif
