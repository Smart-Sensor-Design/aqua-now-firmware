#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Conversão do NTC 10 kΩ (β 3950) em temperatura, a partir da TENSÃO no GPIO8 ("ESP T+").
 *
 * Circuito (folha 6, modificado em 30/11/2026): R11 = 10 kΩ do GPIO19 ("ESP V", 3,3 V) até o nó; o NTC (J5,
 * "Sensor T") do nó ao GND; C11 filtra. Então V = Vcc · R_ntc / (R11 + R_ntc) e R_ntc = R11 · V / (Vcc − V).
 * Temperatura MAIOR dá tensão MENOR. 0 °C ≈ 2,53 V, 25 °C = 1,65 V, 50 °C ≈ 0,87 V.
 *
 * Validade: V ≥ 90 % de Vcc (≈ −17 °C) é NTC aberto (o R11 puxa o nó para Vcc) e V ≤ 5 % de Vcc (≈ 100 °C) é
 * NTC em curto. Os dois dão NAN, e a leitura inválida desliga o aquecedor. */

typedef struct {
    float series_ohm;  /* R11; padrão 10000 */
    float vcc_v;       /* tensão nominal do GPIO19 alto (ESP V); padrão 3,3. Usada direto só sem referência */
    float ref_gain;    /* Vcc = ref_gain · V("ESP T−", IO3); padrão 2 (R12 = R13). 0 = placa sem referência */
    float r0_ohm;      /* resistência do NTC em t0_c; 10000 */
    float t0_c;        /* 25 */
    float beta;        /* 3950 */
    float gain;        /* correção por sonda: T = gain * T_beta + offset_c; padrão 1 */
    float offset_c;    /* padrão 0 */
} aqn_ntc_cal_t;

#define AQN_NTC_OPEN_FRAC   0.90f   /* V/Vcc a partir do qual o NTC está aberto */
#define AQN_NTC_SHORT_FRAC  0.05f   /* V/Vcc até o qual o NTC está em curto */
#define AQN_NTC_VCC_TOL     0.10f   /* Vcc medido pela referência aceito em vcc_v · (1 ± 0,10) */

aqn_ntc_cal_t aqn_ntc_cal_default(void);

/* volts: tensão calibrada no GPIO8. Devolve a resistência do NTC em Ω, ou NAN se aberto, em curto, NaN ou Vcc
 * inválido. */
float aqn_ntc_volts_to_ohm(float volts, const aqn_ntc_cal_t *cal);

/* Vcc medido pela referência "ESP T−": ref_gain · ref_volts, ou NAN se ref_gain <= 0, NaN ou fora de
 * vcc_v · (1 ± AQN_NTC_VCC_TOL) (R12/R13 aberto, IO3 solto, ADC muito fora). Medir o Vcc assim cancela também o erro de
 * ganho do ADC, que lê T+ e T− com o mesmo erro. */
float aqn_ntc_vcc_from_ref(float ref_volts, const aqn_ntc_cal_t *cal);

/* Devolve °C (já com gain/offset_c), ou NAN nos mesmos casos de aqn_ntc_volts_to_ohm. */
float aqn_ntc_volts_to_celsius(float volts, const aqn_ntc_cal_t *cal);

/* Ajusta t_ref ≈ gain * t_meas + offset_c por mínimos quadrados (calibração em
 * banho de 3 pontos: 15, 25 e 35 °C). Devolve 0, ou -1 se n < 2 ou se as
 * medidas não variam. */
int aqn_ntc_fit_linear(const float *t_meas, const float *t_ref, int n,
                       float *gain, float *offset_c);

#ifdef __cplusplus
}
#endif
