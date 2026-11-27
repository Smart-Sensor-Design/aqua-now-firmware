#include "aqn_stats.h"
#include "check.h"

int main(void) {
    float m;

    float a[10] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 100};
    CHECK(aqn_stats_trimmed_mean(a, 10, &m) == 9);
    CHECK_NEAR(m, 1.0f, 1e-6f);

    float b[3] = {NAN, 2.0f, 4.0f};
    CHECK(aqn_stats_trimmed_mean(b, 3, &m) == 2);
    CHECK_NEAR(m, 3.0f, 1e-6f);

    float c[2] = {NAN, NAN};
    CHECK(aqn_stats_trimmed_mean(c, 2, &m) == 0);
    CHECK(isnan(m));

    float d[1] = {5.0f};
    CHECK(aqn_stats_trimmed_mean(d, 1, &m) == 1);
    CHECK_NEAR(m, 5.0f, 1e-6f);

    float e[4] = {2, 2, 2, 2};                       /* desvio zero: nada é descartado */
    CHECK(aqn_stats_trimmed_mean(e, 4, &m) == 4);
    CHECK_NEAR(m, 2.0f, 1e-6f);

    CHECK(aqn_stats_trimmed_mean(a, 0, &m) == 0);
    CHECK(isnan(m));

    return g_fail != 0;
}
