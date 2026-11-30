#include "aqn_ntc.h"
#include "check.h"

#include <math.h>

/* Tensão no GPIO8 ("ESP T+") para uma temperatura, pelo circuito da folha 6 depois da modificação de 30/11/2026,
 * calculada aqui de forma independente da implementação: R11 = 10 kΩ do GPIO19 ("ESP V", 3,3 V) até o nó; o NTC
 * (J5, "Sensor T") do nó ao GND. R12/R13 formam o Vcc/2 do "ESP T−", que não entra nesta conta. */
static double r_ntc(double t_c) { return 10000.0 * exp(3950.0 * (1.0 / (t_c + 273.15) - 1.0 / 298.15)); }
static double volts_for(double t_c, double vcc) {
    const double r = r_ntc(t_c);
    return vcc * r / (10000.0 + r);
}

int main(void) {
    aqn_ntc_cal_t c = aqn_ntc_cal_default();
    CHECK_NEAR(c.series_ohm, 10000.0f, 0.1f);
    CHECK_NEAR(c.vcc_v, 3.3f, 1e-6f);
    CHECK_NEAR(c.ref_gain, 2.0f, 1e-6f);   /* "ESP T−" = Vcc · R13 / (R12 + R13) = Vcc / 2 */
    CHECK_NEAR(c.beta, 3950.0f, 0.1f);
    CHECK_NEAR(c.r0_ohm, 10000.0f, 0.1f);
    CHECK_NEAR(c.t0_c, 25.0f, 0.01f);
    CHECK_NEAR(c.gain, 1.0f, 1e-6f);
    CHECK_NEAR(c.offset_c, 0.0f, 1e-6f);

    /* NTC = 10 kΩ (25 °C): metade de 3,3 V */
    CHECK_NEAR(volts_for(25.0, 3.3), 1.65, 1e-6);
    CHECK_NEAR(aqn_ntc_volts_to_celsius(1.65f, &c), 25.0f, 0.01f);
    CHECK_NEAR(aqn_ntc_volts_to_ohm(1.65f, &c), 10000.0f, 2.0f);

    /* toda a faixa do tanque, de 0 a 50 °C */
    const double ts[] = {0.0, 10.0, 22.1, 25.0, 30.0, 35.0, 50.0};
    for (unsigned i = 0; i < sizeof ts / sizeof ts[0]; i++) {
        CHECK_NEAR(aqn_ntc_volts_to_celsius((float)volts_for(ts[i], 3.3), &c), (float)ts[i], 0.01f);
    }
    /* mais quente => tensão menor (NTC no lado do GND) */
    CHECK(volts_for(35.0, 3.3) < volts_for(22.0, 3.3));
    CHECK(aqn_ntc_volts_to_celsius(1.40f, &c) > aqn_ntc_volts_to_celsius(1.65f, &c));

    /* NTC ABERTO (J5 vazio): o R11 puxa o nó para Vcc. Acima de 90 % de Vcc (2,97 V, ≈ −17 °C) é leitura inválida,
     * mesmo que o ADC não tenha chegado ao trilho de 4095. */
    CHECK(isnan(aqn_ntc_volts_to_celsius(3.3f, &c)));
    CHECK(isnan(aqn_ntc_volts_to_celsius(0.90f * 3.3f + 0.001f, &c)));
    CHECK(isnan(aqn_ntc_volts_to_ohm(3.3f, &c)));
    CHECK(!isnan(aqn_ntc_volts_to_celsius(0.90f * 3.3f - 0.01f, &c)));
    /* 0 °C (2,53 V) ainda é leitura: o limite de aberto não come a faixa do tanque */
    CHECK(volts_for(0.0, 3.3) < 0.90 * 3.3);

    /* NTC EM CURTO: abaixo de 5 % de Vcc (0,165 V, ≈ 100 °C) é inválida; 50 °C (0,87 V) ainda é leitura */
    CHECK(isnan(aqn_ntc_volts_to_celsius(0.05f * 3.3f - 0.001f, &c)));
    CHECK(!isnan(aqn_ntc_volts_to_celsius(0.05f * 3.3f + 0.01f, &c)));
    CHECK(isnan(aqn_ntc_volts_to_celsius(0.0f, &c)));
    CHECK(isnan(aqn_ntc_volts_to_celsius(-0.1f, &c)));
    CHECK(isnan(aqn_ntc_volts_to_celsius(NAN, &c)));
    CHECK(isnan(aqn_ntc_volts_to_ohm(0.0f, &c)));

    /* Vcc diferente de 3,3 V (o GPIO19 sob carga) entra na conta */
    aqn_ntc_cal_t v = c;
    v.vcc_v = 3.25f;
    CHECK_NEAR(aqn_ntc_volts_to_celsius((float)volts_for(25.0, 3.25), &v), 25.0f, 0.01f);
    CHECK(fabsf(aqn_ntc_volts_to_celsius((float)volts_for(25.0, 3.25), &c) - 25.0f) > 0.3f);   /* com o Vcc errado, erra */
    v.vcc_v = 0.0f;                                                                             /* calibração corrompida */
    CHECK(isnan(aqn_ntc_volts_to_celsius(1.65f, &v)));

    /* Vcc medido pela referência "ESP T−" (IO3): 2 × V(T−), aceito só dentro de ±10 % do nominal */
    CHECK_NEAR(aqn_ntc_vcc_from_ref(1.65f, &c), 3.3f, 1e-5f);
    CHECK_NEAR(aqn_ntc_vcc_from_ref(1.62f, &c), 3.24f, 1e-5f);
    CHECK_NEAR(aqn_ntc_vcc_from_ref(0.5f * 3.3f * 0.91f, &c), 3.3f * 0.91f, 1e-4f);
    CHECK(isnan(aqn_ntc_vcc_from_ref(0.5f * 3.3f * 0.89f, &c)));   /* R13 aberto/IO3 solto ou ADC muito fora */
    CHECK(isnan(aqn_ntc_vcc_from_ref(0.5f * 3.3f * 1.11f, &c)));
    CHECK(isnan(aqn_ntc_vcc_from_ref(0.0f, &c)));
    CHECK(isnan(aqn_ntc_vcc_from_ref(NAN, &c)));
    aqn_ntc_cal_t sem = c;
    sem.ref_gain = 0.0f;                                             /* sem referência: não há o que medir */
    CHECK(isnan(aqn_ntc_vcc_from_ref(1.65f, &sem)));

    /* correção por sonda (banho de 3 pontos) continua valendo */
    c.offset_c = 0.3f;
    CHECK_NEAR(aqn_ntc_volts_to_celsius(1.65f, &c), 25.3f, 0.01f);
    c.offset_c = 0.0f;
    c.gain = 1.01f;
    CHECK_NEAR(aqn_ntc_volts_to_celsius(1.65f, &c), 25.25f, 0.01f);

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
