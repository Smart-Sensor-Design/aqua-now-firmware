#include "aqn_pid.h"
#include "check.h"

int main(void) {
    aqn_pid_t p;
    aqn_pid_init(&p, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
    CHECK_NEAR(aqn_pid_step(&p, 25, 25, 0, 0, 10), 0.0f, 1e-6f);   /* erro zero */
    CHECK_NEAR(aqn_pid_step(&p, 26, 25, 0, 0, 10), 0.5f, 1e-6f);   /* kp * 1 °C */
    CHECK_NEAR(aqn_pid_step(&p, 35, 25, 0, 0, 10), 1.0f, 1e-6f);   /* satura em duty_max */
    CHECK_NEAR(aqn_pid_step(&p, 24, 25, 0, 0, 10), 0.0f, 1e-6f);   /* acima do setpoint: nunca negativo */

    aqn_pid_init(&p, 0.5f, 0.0f, 0.0f, 0.7f, 0.0f, 0.0f);          /* limite de potência */
    CHECK_NEAR(aqn_pid_step(&p, 35, 25, 0, 0, 10), 0.7f, 1e-6f);

    /* anti-windup: 100 passos saturados, depois erro de -2 °C */
    aqn_pid_init(&p, 0.5f, 0.1f, 0.0f, 1.0f, 0.0f, 0.0f);
    for (int i = 0; i < 100; i++) aqn_pid_step(&p, 35, 25, 0, 0, 10);
    CHECK_NEAR(aqn_pid_step(&p, 23, 25, 0, 0, 10), 0.0f, 1e-6f);   /* sem excesso de integral acumulado */

    /* antecipação */
    aqn_pid_init(&p, 0, 0, 0, 1.0f, 0.05f, 2.0f);
    CHECK_NEAR(aqn_pid_step(&p, 25, 25, 0.1f, 0, 10), 0.2f, 1e-4f);      /* taxa da referência */
    CHECK_NEAR(aqn_pid_step(&p, 25, 25, 0.0f, 3.0f, 10), 0.15f, 1e-4f);  /* perda proporcional ao ΔT */
    CHECK_NEAR(aqn_pid_step(&p, 25, 25, -0.1f, 0, 10), 0.0f, 1e-6f);     /* referência esfriando: não vira negativo */

    /* medição inválida (NaN) nunca vira potência e não contamina o integrador */
    aqn_pid_init(&p, 0.5f, 0.1f, 0.0f, 1.0f, 0.0f, 0.0f);
    CHECK_NEAR(aqn_pid_step(&p, 26, NAN, 0, 0, 10), 0.0f, 1e-6f);
    const float after = aqn_pid_step(&p, 26, 25, 0, 0, 10);
    CHECK(!isnan(after) && after >= 0.5f && after <= 1.0f);

    /* reset zera o estado */
    aqn_pid_init(&p, 0.5f, 0.1f, 0.0f, 1.0f, 0.0f, 0.0f);
    for (int i = 0; i < 5; i++) aqn_pid_step(&p, 26, 25, 0, 0, 10);
    aqn_pid_reset(&p);
    CHECK_NEAR(aqn_pid_step(&p, 25.2f, 25, 0, 0, 10), 0.1f + 0.1f * 0.2f * 10.0f, 1e-4f);

    return g_fail != 0;
}
