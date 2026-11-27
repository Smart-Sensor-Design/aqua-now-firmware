#include "aqn_safety.h"
#include "check.h"

int main(void) {
    aqn_safety_in_t in = { .temp_valid = true, .temp_c = 30.0f, .tmax_c = 35.0f,
                           .heater_enabled = true, .had_valid_reading = true };
    aqn_safety_out_t o = aqn_safety_eval(&in);
    CHECK(o.heater_allowed && o.flags == AQN_FLAG_HEATER_ENABLED);

    in.temp_c = 35.0f;                                   /* igual a Tmax: ainda permitido */
    CHECK(aqn_safety_eval(&in).heater_allowed);
    in.temp_c = 35.1f;
    o = aqn_safety_eval(&in);
    CHECK(!o.heater_allowed && (o.flags & AQN_FLAG_OVERTEMP));

    in.temp_c = 30.0f;                                   /* ADC aberto ou em curto */
    in.temp_valid = false;
    o = aqn_safety_eval(&in);
    CHECK(!o.heater_allowed && (o.flags & AQN_FLAG_TEMP_SENSOR));

    in.temp_valid = true;
    in.tmax_c = 60.0f;                                   /* isola a faixa de 0 a 50 °C do Tmax */
    in.temp_c = 50.0f;  CHECK(aqn_safety_eval(&in).heater_allowed);
    in.temp_c = 50.1f;
    o = aqn_safety_eval(&in);
    CHECK(!o.heater_allowed && (o.flags & AQN_FLAG_TEMP_SENSOR) && !(o.flags & AQN_FLAG_OVERTEMP));
    in.temp_c = -0.1f;  CHECK(!aqn_safety_eval(&in).heater_allowed);
    in.temp_c = 0.0f;   CHECK(aqn_safety_eval(&in).heater_allowed);
    in.temp_c = NAN;
    o = aqn_safety_eval(&in);
    CHECK(!o.heater_allowed && (o.flags & AQN_FLAG_TEMP_SENSOR));

    in.temp_c = 30.0f;                                   /* limite inválido nunca libera o aquecedor */
    in.tmax_c = NAN;
    CHECK(!aqn_safety_eval(&in).heater_allowed);
    in.tmax_c = 35.0f;

    in.had_valid_reading = false;                        /* boot seguro: sem a primeira leitura válida */
    CHECK(!aqn_safety_eval(&in).heater_allowed);
    in.had_valid_reading = true;

    in.heater_enabled = false;
    o = aqn_safety_eval(&in);
    CHECK(!o.heater_allowed && !(o.flags & AQN_FLAG_HEATER_ENABLED));

    /* contingência da referência: limites exatos de 600 s e 21 600 s */
    CHECK(aqn_ref_state(0) == AQN_REF_NORMAL);
    CHECK(aqn_ref_state(600) == AQN_REF_NORMAL);
    CHECK(aqn_ref_state(601) == AQN_REF_HOLD);
    CHECK(aqn_ref_state(21600) == AQN_REF_HOLD);
    CHECK(aqn_ref_state(21601) == AQN_REF_SAFE);
    CHECK(aqn_ref_state(0xFFFFFFFFu) == AQN_REF_SAFE);

    CHECK(aqn_ref_flags(AQN_REF_NORMAL) == 0);
    CHECK(aqn_ref_flags(AQN_REF_HOLD) == AQN_FLAG_NO_REFERENCE);
    CHECK(aqn_ref_flags(AQN_REF_SAFE) == (AQN_FLAG_NO_REFERENCE | AQN_FLAG_CONTINGENCY));

    CHECK_NEAR(aqn_setpoint_select(AQN_REF_NORMAL, 28.0f, 27.0f, 20.0f), 28.0f, 1e-6f);
    CHECK_NEAR(aqn_setpoint_select(AQN_REF_HOLD,   28.0f, 27.0f, 20.0f), 27.0f, 1e-6f);
    CHECK_NEAR(aqn_setpoint_select(AQN_REF_SAFE,   28.0f, 27.0f, 20.0f), 20.0f, 1e-6f);

    /* validade da leitura: uma medição travada não pode manter o aquecedor ligado
     * com a última temperatura. Vale por max_age_ms; sem leitura ou mais velha, não. */
    CHECK(AQN_TEMP_MAX_AGE_MS == 5000u);
    CHECK(!aqn_temp_is_fresh(false, 0, 100, 5000));                /* nunca houve leitura */
    CHECK(aqn_temp_is_fresh(true, 1000, 1000, 5000));              /* agora */
    CHECK(aqn_temp_is_fresh(true, 1000, 6000, 5000));              /* exatamente 5000 ms: ainda vale */
    CHECK(!aqn_temp_is_fresh(true, 1000, 6001, 5000));             /* 5001 ms: vencida */
    CHECK(aqn_temp_is_fresh(true, 0xFFFFFF00u, 0x000000FFu, 5000));/* volta do contador: 511 ms */
    CHECK(!aqn_temp_is_fresh(true, 0xFFFFFF00u, 0x00001800u, 5000));/* depois da volta: 6400 ms */
    CHECK(!aqn_temp_is_fresh(true, 6000, 1000, 5000));             /* relógio "voltou": vencida */

    /* numeração das flags: a da especificação */
    CHECK(AQN_FLAG_HEATER_ENABLED == (1u << 1) && AQN_FLAG_TEMP_SENSOR == (1u << 2));
    CHECK(AQN_FLAG_PH_SENSOR == (1u << 3) && AQN_FLAG_OVERTEMP == (1u << 4));
    CHECK(AQN_FLAG_NO_REFERENCE == (1u << 6) && AQN_FLAG_CONTINGENCY == (1u << 12));

    return g_fail != 0;
}
