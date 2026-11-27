#include "aqn_ph.h"
#include "check.h"

/* Os volts abaixo são fixtures da conta, não medidas do PH4502C: os nominais
 * reais saem da bancada (Task 11). */
int main(void) {
    aqn_ph_point_t p2[2] = {{7.0f, 2.500f}, {4.0f, 3.040f}};
    aqn_ph_cal_t c;
    CHECK(aqn_ph_cal_fit(p2, 2, 25.0f, &c) == 0);
    CHECK_NEAR(c.v7, 2.500f, 1e-4f);
    CHECK_NEAR(c.slope_v_ph, -0.180f, 1e-4f);
    CHECK_NEAR(aqn_ph_from_volts(2.8f, 25.0f, &c), 5.3333f, 0.002f);
    CHECK_NEAR(aqn_ph_from_volts(2.8f, 35.0f, &c), 5.3875f, 0.003f); /* inclinação * 308,15/298,15 */
    CHECK_NEAR(aqn_ph_from_volts(2.5f, 35.0f, &c), 7.0f, 1e-3f);     /* pH 7 não muda com a temperatura */
    CHECK(isnan(aqn_ph_from_volts(NAN, 25.0f, &c)));

    aqn_ph_point_t p3[3] = {{7, 2.500f}, {4, 3.040f}, {10, 1.960f}}; /* colineares */
    CHECK(aqn_ph_cal_fit(p3, 3, 25.0f, &c) == 0);
    CHECK_NEAR(c.slope_v_ph, -0.180f, 1e-4f);
    CHECK_NEAR(c.v7, 2.500f, 1e-4f);

    CHECK(aqn_ph_cal_fit(p2, 1, 25.0f, &c) == -1);
    aqn_ph_point_t dup[2] = {{7, 2.5f}, {7, 2.6f}};
    CHECK(aqn_ph_cal_fit(dup, 2, 25.0f, &c) == -1);

    aqn_ph_cal_t k = {2.500f, -0.180f, 25.0f};
    CHECK(aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));
    k.slope_v_ph = -0.166f; CHECK(aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));   /* 92,2 % */
    k.slope_v_ph = -0.160f; CHECK(!aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));  /* 88,9 % */
    k.slope_v_ph = -0.183f; CHECK(aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));   /* 101,7 % */
    k.slope_v_ph = -0.186f; CHECK(!aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));  /* 103,3 % */
    k.slope_v_ph = -0.180f; k.v7 = 2.54f;
    CHECK(!aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));                          /* offset de 40 mV */

    return g_fail != 0;
}
