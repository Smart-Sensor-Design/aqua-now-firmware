#include "aqn_ctrl.h"

#include <math.h>
#include <string.h>

#include "aqn_ntc.h"
#include "aqn_ph.h"
#include "aqn_safety.h"

void aqn_ctrl_init(aqn_ctrl_t *c, const aqn_cfg_t *cfg)
{
    memset(c, 0, sizeof *c);
    c->cfg = *cfg;
    aqn_pid_init(&c->pid, cfg->pid_kp, cfg->pid_ki, cfg->pid_kd, 1.0f, 0.0f, 0.0f);
    aqn_window_init(&c->win, AQN_CTRL_WINDOW_MS);
    c->control_active = (cfg->type == AQN_TYPE_C) && (cfg->mode == AQN_MODE_FIXED);
    c->setpoint_c = (float)cfg->fixed_setpoint_x10 / 10.0f;
    c->tmax_c = (float)cfg->tmax_x10 / 10.0f;
    c->temp_c = NAN;
    c->ph = NAN;
}

aqn_ctrl_out_t aqn_ctrl_step(aqn_ctrl_t *c, const aqn_ctrl_in_t *in, uint32_t now_ms)
{
    if (in->ev.ev == AQN_MEAS_EV_TEMP) {
        /* Com referência (ref_gain > 0) o Vcc é o medido no "ESP T−"; sem ela válida, a leitura é inválida. */
        aqn_ntc_cal_t ntc = c->cfg.ntc;
        bool ok = in->ev.valid && in->temp_volts_ok;
        if (ok && ntc.ref_gain > 0.0f) {
            const float vcc = (in->ev.ref_valid && in->temp_ref_volts_ok) ? aqn_ntc_vcc_from_ref(in->temp_ref_volts, &ntc) : NAN;
            ok = !isnan(vcc);
            ntc.vcc_v = vcc;
        }
        const float t = ok ? aqn_ntc_volts_to_celsius(in->temp_volts, &ntc) : NAN;
        if (isnan(t)) {
            c->temp_last_ok = false;   /* NTC aberto, em curto, mau contato ou ADC falhou: inválida já */
        } else {
            c->temp_c = t;
            c->temp_last_ok = true;
            c->had_valid = true;
        }
        c->have_temp = true;           /* o evento chegou: a medição está viva (mesmo inválida) */
        c->temp_at = now_ms;
    } else if (in->ev.ev == AQN_MEAS_EV_PH) {
        c->ph = NAN;
        c->ph_ok = false;
        c->ph_seen = true;
        if (in->ev.valid && in->ph_volts_ok) {
            const float comp_c = c->temp_last_ok ? c->temp_c : c->cfg.ph.t_cal_c;
            c->ph = aqn_ph_from_volts(in->ph_volts, comp_c, &c->cfg.ph);
            c->ph_ok = !isnan(c->ph);
        }
    }

    /* Uma medição travada não mantém o aquecedor ligado com a última temperatura. */
    const bool temp_valid = c->temp_last_ok &&
                            aqn_temp_is_fresh(c->have_temp, c->temp_at, now_ms, AQN_TEMP_MAX_AGE_MS);

    if (!temp_valid) {
        c->duty = 0.0f;
        aqn_pid_reset(&c->pid);
        aqn_window_set_on(&c->win, 0);
        c->pid_ran = false;
    } else if (c->control_active &&
               (!c->pid_ran || (uint32_t)(now_ms - c->last_pid_ms) >= AQN_CTRL_WINDOW_MS)) {
        /* O PID roda a cada janela; o tempo ligado calculado vale a partir da próxima
         * (latência de uma janela, desprezível frente à inércia térmica dos tanques). */
        c->duty = aqn_pid_step(&c->pid, c->setpoint_c, c->temp_c, 0.0f, 0.0f,
                               (float)AQN_CTRL_WINDOW_MS / 1000.0f);
        aqn_window_set_on(&c->win, aqn_window_on_ms(c->duty, AQN_CTRL_WINDOW_MS, AQN_CTRL_MIN_ON_MS));
        c->last_pid_ms = now_ms;
        c->pid_ran = true;
    }

    /* Intertravamentos a CADA passo: nenhuma condição espera a janela. */
    const aqn_safety_in_t sin = {
        .temp_valid = temp_valid,
        .temp_c = c->temp_c,
        .tmax_c = c->tmax_c,
        .heater_enabled = c->control_active && c->cfg.heater_enabled,
        .had_valid_reading = c->had_valid,
    };
    const aqn_safety_out_t so = aqn_safety_eval(&sin);

    aqn_ctrl_out_t out;
    const bool win_level = aqn_window_level(&c->win, now_ms, so.heater_allowed);
    out.heater = c->always_on ? true : win_level;
    out.temp_c = c->temp_c;
    out.temp_valid = temp_valid;
    out.ph = c->ph;
    out.ph_valid = c->ph_ok;
    out.setpoint_c = c->setpoint_c;
    out.duty = c->always_on ? 1.0f : c->duty;
    out.flags = so.flags | ((c->ph_seen && !c->ph_ok) ? AQN_FLAG_PH_SENSOR : 0u);
    out.event = (in->ev.ev != AQN_MEAS_EV_NONE);
    return out;
}
