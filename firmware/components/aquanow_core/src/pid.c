#include "aqn_pid.h"

#include <math.h>
#include <string.h>

void aqn_pid_init(aqn_pid_t *p, float kp, float ki, float kd,
                  float duty_max, float ff_loss_per_c, float ff_rate_gain)
{
    memset(p, 0, sizeof *p);
    p->kp = kp;
    p->ki = ki;
    p->kd = kd;
    p->duty_max = duty_max;
    p->ff_loss_per_c = ff_loss_per_c;
    p->ff_rate_gain = ff_rate_gain;
}

void aqn_pid_reset(aqn_pid_t *p)
{
    p->i_term = 0.0f;
    p->prev_err = 0.0f;
    p->has_prev = false;
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

float aqn_pid_step(aqn_pid_t *p, float setpoint_c, float meas_c,
                   float ref_rate_c_per_min, float delta_t_c, float dt_s)
{
    if (isnan(setpoint_c) || isnan(meas_c)) {
        return 0.0f;
    }
    const float err = setpoint_c - meas_c;
    const float p_term = p->kp * err;
    const float d_term = (p->has_prev && dt_s > 0.0f) ? p->kd * (err - p->prev_err) / dt_s : 0.0f;
    const float ff = p->ff_rate_gain * ref_rate_c_per_min + p->ff_loss_per_c * delta_t_c;

    /* Integração condicional: não acumula enquanto a saída já está saturada no
     * mesmo sentido do erro. */
    const float unsat = p_term + p->i_term + d_term + ff;
    const bool sat_hi = unsat > p->duty_max && err > 0.0f;
    const bool sat_lo = unsat < 0.0f && err < 0.0f;
    if (!sat_hi && !sat_lo) {
        p->i_term = clampf(p->i_term + p->ki * err * dt_s, 0.0f, p->duty_max);
    }

    p->prev_err = err;
    p->has_prev = true;
    return clampf(p_term + p->i_term + d_term + ff, 0.0f, p->duty_max);
}
