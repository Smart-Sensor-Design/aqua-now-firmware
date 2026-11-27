#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* pH a partir da tensão de saída do módulo PH4502C (PO, GPIO2).
 *
 * O ganho do módulo é dele (ajustado por trimpot), então a calibração é feita
 * em VOLTS contra tampões, não em mV do eletrodo. A tensão em pH 7 não depende
 * da temperatura; a inclinação escala com (T + 273,15) / (t_cal + 273,15). */

typedef struct {
    float ph;
    float volts;
} aqn_ph_point_t;

typedef struct {
    float v7;          /* tensão do módulo em pH 7 (V) */
    float slope_v_ph;  /* V por unidade de pH, medida a t_cal_c (negativa) */
    float t_cal_c;     /* temperatura da água na calibração */
} aqn_ph_cal_t;

/* Mínimos quadrados de V = a + b·pH; v7 = a + 7b e slope = b. Devolve 0, ou -1
 * se n < 2 ou se todos os pontos têm o mesmo pH. */
int aqn_ph_cal_fit(const aqn_ph_point_t *pts, int n, float t_cal_c, aqn_ph_cal_t *out);

/* pH = 7 + (V - v7) / (slope · (T + 273,15) / (t_cal + 273,15)). NAN se volts ou
 * a temperatura forem NaN ou se a calibração tiver inclinação zero. */
float aqn_ph_from_volts(float volts, float temp_c, const aqn_ph_cal_t *cal);

/* Critério de aceite: |inclinação| entre 92 % e 102 % da nominal E tensão em pH 7
 * a no máximo v7_tol_v do nominal. Os nominais do PH4502C vêm da bancada. */
bool aqn_ph_cal_accept(const aqn_ph_cal_t *cal, float nominal_slope_v_ph,
                       float nominal_v7, float v7_tol_v);

#ifdef __cplusplus
}
#endif
