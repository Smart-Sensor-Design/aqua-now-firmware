#include "aqn_ntc.h"

#include <math.h>

#define AQN_ADC_MAX 4095.0

aqn_ntc_cal_t aqn_ntc_cal_default(void)
{
    const aqn_ntc_cal_t c = {
        .series_ohm = 12520.0f,
        .r0_ohm = 10000.0f,
        .t0_c = 25.0f,
        .beta = 3950.0f,
        .gain = 1.0f,
        .offset_c = 0.0f,
    };
    return c;
}

float aqn_ntc_raw_to_celsius(float adc_avg, const aqn_ntc_cal_t *cal)
{
    /* `!(x > 0)` também rejeita NaN. */
    if (!(adc_avg > 0.0f) || adc_avg >= (float)AQN_ADC_MAX) {
        return NAN;
    }
    const double r_ntc = cal->series_ohm / ((AQN_ADC_MAX / adc_avg) - 1.0);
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
