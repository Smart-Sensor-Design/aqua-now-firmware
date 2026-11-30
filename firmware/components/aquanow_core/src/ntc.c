#include "aqn_ntc.h"

#include <math.h>

aqn_ntc_cal_t aqn_ntc_cal_default(void)
{
    const aqn_ntc_cal_t c = {
        .series_ohm = 10000.0f,
        .vcc_v = 3.3f,
        .ref_gain = 2.0f,
        .r0_ohm = 10000.0f,
        .t0_c = 25.0f,
        .beta = 3950.0f,
        .gain = 1.0f,
        .offset_c = 0.0f,
    };
    return c;
}

float aqn_ntc_volts_to_ohm(float volts, const aqn_ntc_cal_t *cal)
{
    /* `!(x > y)` também rejeita NaN. */
    if (!(cal->vcc_v > 0.0f) || !(cal->series_ohm > 0.0f)) {
        return NAN;
    }
    const float frac = volts / cal->vcc_v;
    if (!(frac > AQN_NTC_SHORT_FRAC) || !(frac < AQN_NTC_OPEN_FRAC)) {
        return NAN;
    }
    return (float)((double)cal->series_ohm * frac / (1.0 - frac));
}

float aqn_ntc_vcc_from_ref(float ref_volts, const aqn_ntc_cal_t *cal)
{
    if (!(cal->ref_gain > 0.0f)) {
        return NAN;
    }
    const float vcc = cal->ref_gain * ref_volts;
    if (!(fabsf(vcc - cal->vcc_v) <= AQN_NTC_VCC_TOL * cal->vcc_v)) {
        return NAN;
    }
    return vcc;
}

float aqn_ntc_volts_to_celsius(float volts, const aqn_ntc_cal_t *cal)
{
    const float r_ntc = aqn_ntc_volts_to_ohm(volts, cal);
    if (isnan(r_ntc)) {
        return NAN;
    }
    const double inv_t = log(r_ntc / cal->r0_ohm) / cal->beta + 1.0 / (cal->t0_c + 273.15);
    const double t_c = 1.0 / inv_t - 273.15;
    return (float)(cal->gain * t_c + cal->offset_c);
}

int aqn_ntc_fit_linear(const float *t_meas, const float *t_ref, int n,
                       float *gain, float *offset_c)
{
    if (n < 2) {
        return -1;
    }
    double sx = 0.0, sy = 0.0;
    for (int i = 0; i < n; i++) {
        sx += t_meas[i];
        sy += t_ref[i];
    }
    const double mx = sx / n, my = sy / n;
    double sxx = 0.0, sxy = 0.0;
    for (int i = 0; i < n; i++) {
        sxx += (t_meas[i] - mx) * (t_meas[i] - mx);
        sxy += (t_meas[i] - mx) * (t_ref[i] - my);
    }
    if (sxx < 1e-9) {
        return -1;
    }
    const double g = sxy / sxx;
    *gain = (float)g;
    *offset_c = (float)(my - g * mx);
    return 0;
}
