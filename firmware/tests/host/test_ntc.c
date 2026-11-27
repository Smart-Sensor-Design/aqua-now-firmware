#include "aqn_ntc.h"
#include "check.h"

int main(void) {
    aqn_ntc_cal_t c = aqn_ntc_cal_default();
    CHECK_NEAR(c.series_ohm, 12520.0f, 0.1f);
    CHECK_NEAR(c.beta, 3950.0f, 0.1f);
    CHECK_NEAR(c.r0_ohm, 10000.0f, 0.1f);
    CHECK_NEAR(c.t0_c, 25.0f, 0.01f);
    CHECK_NEAR(c.gain, 1.0f, 1e-6f);
    CHECK_NEAR(c.offset_c, 0.0f, 1e-6f);

    /* NTC = 10 kΩ => 25 °C; contagem = 4095 * 10000 / (10000 + 12520) = 1818,4 */
    CHECK_NEAR(aqn_ntc_raw_to_celsius(1818.4f, &c), 25.0f, 0.05f);

    /* mais quente => contagem menor (NTC no lado do GND) */
    CHECK_NEAR(aqn_ntc_raw_to_celsius(1500.0f, &c), 32.46f, 0.15f);
    CHECK(aqn_ntc_raw_to_celsius(1500.0f, &c) > aqn_ntc_raw_to_celsius(1818.4f, &c));

    CHECK(isnan(aqn_ntc_raw_to_celsius(0.0f, &c)));    /* em curto ao GND */
    CHECK(isnan(aqn_ntc_raw_to_celsius(4095.0f, &c))); /* aberto */
    CHECK(isnan(aqn_ntc_raw_to_celsius(-1.0f, &c)));

    c.offset_c = 0.3f;
    CHECK_NEAR(aqn_ntc_raw_to_celsius(1818.4f, &c), 25.3f, 0.05f);
    c.offset_c = 0.0f;
    c.gain = 1.01f;
    CHECK_NEAR(aqn_ntc_raw_to_celsius(1818.4f, &c), 25.25f, 0.05f);

    /* ajuste: medido = 1,01 * ref + 0,2 */
    float ref[3] = {15, 25, 35}, meas[3] = {15.35f, 25.45f, 35.55f}, g, o;
    CHECK(aqn_ntc_fit_linear(meas, ref, 3, &g, &o) == 0);
    CHECK_NEAR(g, 0.990099f, 1e-4f);
    CHECK_NEAR(o, -0.198020f, 1e-4f);
    CHECK(aqn_ntc_fit_linear(meas, ref, 1, &g, &o) == -1);
    float same[3] = {20, 20, 20};
    CHECK(aqn_ntc_fit_linear(same, ref, 3, &g, &o) == -1);

    return g_fail != 0;
}
