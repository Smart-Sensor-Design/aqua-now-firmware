#include "aqn_meas.h"

#include "aqn_stats.h"

#include <math.h>
#include <string.h>

static uint16_t clamp_samples(uint16_t n)
{
    if (n < 1) {
        return 1;
    }
    return n > AQN_MEAS_MAX_SAMPLES ? AQN_MEAS_MAX_SAMPLES : n;
}

aqn_meas_cfg_t aqn_meas_cfg_default(void)
{
    const aqn_meas_cfg_t c = {
        .ph_samples = 32,
        .temp_samples = 20,
        .sample_gap_ms = 5,
        .ph_settle_ms = 200,
        .temp_settle_ms = 100,
        .idle_ms = 1000,
        .temp_only = false,
    };
    return c;
}

void aqn_meas_init(aqn_meas_t *m, const aqn_meas_cfg_t *cfg, const aqn_meas_hw_t *hw)
{
    memset(m, 0, sizeof *m);
    m->cfg = *cfg;
    m->cfg.ph_samples = clamp_samples(cfg->ph_samples);
    m->cfg.temp_samples = clamp_samples(cfg->temp_samples);
    m->hw = *hw;
    m->state = AQN_MEAS_ST_PH_SETTLE;
    m->started = false;
    m->hw.temp_power(false, m->hw.ctx);   /* NTC desenergizado antes de qualquer coisa */
}

void aqn_meas_abort(aqn_meas_t *m)
{
    m->hw.temp_power(false, m->hw.ctx);
    m->state = AQN_MEAS_ST_IDLE;
    m->started = false;   /* o próximo step reinicia o ciclo e a contagem do assentamento */
}

static aqn_meas_out_t no_event(void)
{
    const aqn_meas_out_t o = {
        .ev = AQN_MEAS_EV_NONE, .mean_counts = NAN, .min_counts = NAN, .max_counts = NAN, .ref_mean_counts = NAN,
    };
    return o;
}

static aqn_meas_out_t close_phase(const aqn_meas_t *m, aqn_meas_ev_t ev, int requested)
{
    aqn_meas_out_t o;
    o.ev = ev;
    o.requested = requested;
    o.used = aqn_stats_trimmed_mean(m->samples, m->n_valid, &o.mean_counts);
    o.min_counts = m->min_c;
    o.max_counts = m->max_c;
    o.rail_samples = m->n_rail;
    o.valid = o.used > 0 && o.used >= requested / 2 && m->n_rail == 0;
    if (ev == AQN_MEAS_EV_TEMP && o.valid) {
        o.valid = (m->max_c - m->min_c) <= AQN_MEAS_MAX_TEMP_SPREAD_COUNTS;
    }
    o.ref_valid = false;
    o.ref_mean_counts = NAN;
    if (ev == AQN_MEAS_EV_TEMP && m->hw.read_temp_ref_raw != NULL) {
        const int used = aqn_stats_trimmed_mean(m->ref_samples, m->n_ref_valid, &o.ref_mean_counts);
        o.ref_valid = used > 0 && used >= requested / 2 && m->n_ref_rail == 0;
    }
    return o;
}

/* Uma amostra por chamada, respeitando o intervalo. Com `ref`, lê a referência do NTC logo depois de cada amostra.
 * Devolve true quando a fase pediu todas as amostras. */
static bool take_sample(aqn_meas_t *m, uint32_t now_ms, uint16_t requested,
                        bool (*read)(float *, void *), bool (*ref)(float *, void *))
{
    if (m->n_taken != 0 && (uint32_t)(now_ms - m->last_sample_at) < m->cfg.sample_gap_ms) {
        return false;
    }
    float counts;
    if (read(&counts, m->hw.ctx)) {
        m->samples[m->n_valid++] = counts;   /* n_valid <= requested <= 32 */
        if (counts <= 0.0f || counts >= AQN_MEAS_RAIL_COUNTS) {
            m->n_rail++;
        }
        if (isnan(m->min_c) || counts < m->min_c) m->min_c = counts;
        if (isnan(m->max_c) || counts > m->max_c) m->max_c = counts;
    }
    if (ref != NULL && ref(&counts, m->hw.ctx)) {
        m->ref_samples[m->n_ref_valid++] = counts;
        if (counts <= 0.0f || counts >= AQN_MEAS_RAIL_COUNTS) {
            m->n_ref_rail++;
        }
    }
    m->last_sample_at = now_ms;
    m->n_taken++;
    return m->n_taken >= requested;
}

aqn_meas_out_t aqn_meas_step(aqn_meas_t *m, uint32_t now_ms)
{
    if (!m->started) {
        m->started = true;
        if (m->cfg.temp_only) {                      /* bancada: o NTC liga uma vez e fica */
            m->hw.temp_power(true, m->hw.ctx);
            m->power_on_at = now_ms;
            m->state = AQN_MEAS_ST_TEMP_SETTLE;
        } else {
            m->state = AQN_MEAS_ST_PH_SETTLE;
            m->power_off_at = now_ms;   /* o NTC já estava desligado (init ou abort) */
        }
    }

    switch (m->state) {
    case AQN_MEAS_ST_IDLE:
        if ((uint32_t)(now_ms - m->phase_at) >= m->cfg.idle_ms) {
            if (m->cfg.temp_only) {                  /* já energizado e assentado: amostra direto */
                m->state = AQN_MEAS_ST_TEMP_SAMPLING;
                m->n_taken = 0;
                m->n_valid = 0;
                m->n_rail = 0;
                m->n_ref_valid = 0;
                m->n_ref_rail = 0;
                m->min_c = NAN;
                m->max_c = NAN;
            } else {
                m->state = AQN_MEAS_ST_PH_SETTLE;
            }
        }
        break;

    case AQN_MEAS_ST_PH_SETTLE:
        if ((uint32_t)(now_ms - m->power_off_at) >= m->cfg.ph_settle_ms) {
            m->state = AQN_MEAS_ST_PH_SAMPLING;
            m->n_taken = 0;
            m->n_valid = 0;
            m->n_rail = 0;
            m->n_ref_valid = 0;
            m->n_ref_rail = 0;
            m->min_c = NAN;
            m->max_c = NAN;
        }
        break;

    case AQN_MEAS_ST_PH_SAMPLING:
        if (take_sample(m, now_ms, m->cfg.ph_samples, m->hw.read_ph_raw, NULL)) {
            const aqn_meas_out_t o = close_phase(m, AQN_MEAS_EV_PH, m->cfg.ph_samples);
            m->hw.temp_power(true, m->hw.ctx);   /* só agora o NTC pode ser energizado */
            m->power_on_at = now_ms;
            m->state = AQN_MEAS_ST_TEMP_SETTLE;
            return o;
        }
        break;

    case AQN_MEAS_ST_TEMP_SETTLE:
        if ((uint32_t)(now_ms - m->power_on_at) >= m->cfg.temp_settle_ms) {
            m->state = AQN_MEAS_ST_TEMP_SAMPLING;
            m->n_taken = 0;
            m->n_valid = 0;
            m->n_rail = 0;
            m->n_ref_valid = 0;
            m->n_ref_rail = 0;
            m->min_c = NAN;
            m->max_c = NAN;
        }
        break;

    case AQN_MEAS_ST_TEMP_SAMPLING:
        if (take_sample(m, now_ms, m->cfg.temp_samples, m->hw.read_temp_raw, m->hw.read_temp_ref_raw)) {
            if (!m->cfg.temp_only) {
                m->hw.temp_power(false, m->hw.ctx);  /* desenergiza ANTES de devolver o evento */
                m->power_off_at = now_ms;
            }
            const aqn_meas_out_t o = close_phase(m, AQN_MEAS_EV_TEMP, m->cfg.temp_samples);
            m->state = AQN_MEAS_ST_IDLE;
            m->phase_at = now_ms;
            return o;
        }
        break;
    }
    return no_event();
}
