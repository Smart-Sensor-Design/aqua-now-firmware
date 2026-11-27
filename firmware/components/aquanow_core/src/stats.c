#include "aqn_stats.h"

#include <math.h>

int aqn_stats_trimmed_mean(const float *v, int n, float *out)
{
    /* Passagem 1: média e desvio-padrão populacional das amostras válidas. */
    int valid = 0;
    double sum = 0.0;
    for (int i = 0; i < n; i++) {
        if (!isnan(v[i])) {
            sum += v[i];
            valid++;
        }
    }
    if (valid == 0) {
        *out = NAN;
        return 0;
    }
    const double mean = sum / valid;

    double var = 0.0;
    for (int i = 0; i < n; i++) {
        if (!isnan(v[i])) {
            const double d = v[i] - mean;
            var += d * d;
        }
    }
    const double limit = 2.0 * sqrt(var / valid);

    /* Passagem 2: média só dos que ficaram dentro de 2σ. */
    int used = 0;
    double kept = 0.0;
    for (int i = 0; i < n; i++) {
        if (!isnan(v[i]) && fabs(v[i] - mean) <= limit) {
            kept += v[i];
            used++;
        }
    }
    *out = (float)(kept / used); /* used >= 1: ao menos 75 % cabem em 2σ (Chebyshev) */
    return used;
}
