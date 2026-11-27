#include "aqn_ph.h"

#include <math.h>

int aqn_ph_cal_fit(const aqn_ph_point_t *pts, int n, float t_cal_c, aqn_ph_cal_t *out)
{
    if (n < 2) {
        return -1;
    }
    double sx = 0.0, sy = 0.0;
    for (int i = 0; i < n; i++) {
        sx += pts[i].ph;
        sy += pts[i].volts;
    }
    const double mx = sx / n, my = sy / n;
    double sxx = 0.0, sxy = 0.0;
    for (int i = 0; i < n; i++) {
        sxx += (pts[i].ph - mx) * (pts[i].ph - mx);
        sxy += (pts[i].ph - mx) * (pts[i].volts - my);
    }
    if (sxx < 1e-9) {
        return -1;
    }
    const double b = sxy / sxx;
    const double a = my - b * mx;
    out->v7 = (float)(a + 7.0 * b);
    out->slope_v_ph = (float)b;
    out->t_cal_c = t_cal_c;
    return 0;
}

float aqn_ph_from_volts(float volts, float temp_c, const aqn_ph_cal_t *cal)
{
    if (isnan(volts) || cal->slope_v_ph == 0.0f) {
        return NAN;
    }
    const double scale = (temp_c + 273.15) / (cal->t_cal_c + 273.15);
    return (float)(7.0 + (volts - cal->v7) / (cal->slope_v_ph * scale));
}

bool aqn_ph_cal_accept(const aqn_ph_cal_t *cal, float nominal_slope_v_ph,
                       float nominal_v7, float v7_tol_v)
{
    if (nominal_slope_v_ph == 0.0f) {
        return false;
    }
    const float ratio = fabsf(cal->slope_v_ph) / fabsf(nominal_slope_v_ph);
    return ratio >= 0.92f && ratio <= 1.02f && fabsf(cal->v7 - nominal_v7) <= v7_tol_v;
}
