#include "aqn_meas.h"
#include "check.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Hardware falso: registra o nível do GPIO19 (power) em cada leitura e o tempo
 * decorrido desde a última troca de nível. */
typedef struct {
    bool power;
    uint32_t now;
    uint32_t t_off, t_on;                 /* instante da última troca de nível */
    int ph_reads, temp_reads;
    int ph_reads_power_on, temp_reads_power_off;
    uint32_t min_ph_elapsed, min_temp_elapsed;
    uint32_t last_ph_at, last_temp_at;    /* instante da leitura anterior do mesmo tipo */
    bool have_ph, have_temp;
    uint32_t min_ph_gap, min_temp_gap;    /* menor intervalo entre leituras consecutivas */
    bool temp_adc_fails;
    bool first_power_event_logged;
    bool first_power_level;
} fake_t;

static void f_power(bool on, void *ctx) {
    fake_t *f = ctx;
    if (!f->first_power_event_logged) {
        f->first_power_event_logged = true;
        f->first_power_level = on;
    }
    f->power = on;
    if (on) f->t_on = f->now; else f->t_off = f->now;
}

static bool f_ph(float *counts, void *ctx) {
    fake_t *f = ctx;
    f->ph_reads++;
    if (f->power) f->ph_reads_power_on++;
    const uint32_t el = f->now - f->t_off;
    if (el < f->min_ph_elapsed) f->min_ph_elapsed = el;
    if (f->have_ph && (uint32_t)(f->now - f->last_ph_at) < f->min_ph_gap) {
        f->min_ph_gap = f->now - f->last_ph_at;
    }
    f->have_ph = true;
    f->last_ph_at = f->now;
    *counts = 1800.0f;
    return true;
}

static bool f_temp(float *counts, void *ctx) {
    fake_t *f = ctx;
    f->temp_reads++;
    if (!f->power) f->temp_reads_power_off++;
    const uint32_t el = f->now - f->t_on;
    if (el < f->min_temp_elapsed) f->min_temp_elapsed = el;
    if (f->have_temp && (uint32_t)(f->now - f->last_temp_at) < f->min_temp_gap) {
        f->min_temp_gap = f->now - f->last_temp_at;
    }
    f->have_temp = true;
    f->last_temp_at = f->now;
    if (f->temp_adc_fails) return false;
    *counts = 1818.4f;
    return true;
}

typedef struct {
    aqn_meas_out_t first_ph, first_temp;
    bool got_ph, got_temp;
    int ph_outs, temp_outs;
    int ph_outs_after_first_temp;
    bool power_on_at_temp_event;      /* NTC ainda energizado quando o evento TEMP saiu */
    bool have_ph_out, have_gap;
    uint32_t last_ph_out_t;
    uint32_t min_ph_out_gap;          /* menor intervalo entre dois eventos PH seguidos */
} run_t;

static aqn_meas_cfg_t test_cfg(void) {
    aqn_meas_cfg_t c = aqn_meas_cfg_default();
    c.ph_settle_ms = 200;
    c.temp_settle_ms = 100;
    return c;
}

static aqn_meas_hw_t hw_of(fake_t *f) {
    aqn_meas_hw_t hw = { f_power, f_ph, f_temp, f };
    return hw;
}

static void fake_reset(fake_t *f, uint32_t now) {
    memset(f, 0, sizeof *f);
    f->min_ph_elapsed = UINT32_MAX;
    f->min_temp_elapsed = UINT32_MAX;
    f->min_ph_gap = UINT32_MAX;
    f->min_temp_gap = UINT32_MAX;
    f->now = now;
}

/* Passos de 1 ms a partir de t0 (o contador sem sinal dá a volta sozinho). */
static void run_steps(aqn_meas_t *m, fake_t *f, uint32_t t0, uint32_t steps, run_t *r) {
    for (uint32_t i = 0; i < steps; i++) {
        const uint32_t t = t0 + i;
        f->now = t;
        const aqn_meas_out_t o = aqn_meas_step(m, t);
        if (o.ev == AQN_MEAS_EV_PH) {
            if (!r->got_ph) { r->first_ph = o; r->got_ph = true; }
            r->ph_outs++;
            if (r->got_temp) r->ph_outs_after_first_temp++;
            if (r->have_ph_out) {
                const uint32_t gap = t - r->last_ph_out_t;
                if (!r->have_gap || gap < r->min_ph_out_gap) { r->min_ph_out_gap = gap; r->have_gap = true; }
            }
            r->have_ph_out = true;
            r->last_ph_out_t = t;
        } else if (o.ev == AQN_MEAS_EV_TEMP) {
            if (!r->got_temp) { r->first_temp = o; r->got_temp = true; }
            r->temp_outs++;
            if (f->power) r->power_on_at_temp_event = true;
        }
    }
}

int main(void) {
    /* test_defaults */
    const aqn_meas_cfg_t d = aqn_meas_cfg_default();
    CHECK(d.ph_samples == 32 && d.temp_samples == 20 && d.sample_gap_ms == 5);
    CHECK(d.ph_settle_ms == 200 && d.temp_settle_ms == 100 && d.idle_ms == 1000);

    /* test_init_powers_off_first */
    {
        fake_t f; fake_reset(&f, 0);
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of(&f);
        aqn_meas_init(&m, &c, &hw);
        CHECK(f.first_power_event_logged && f.first_power_level == false);
    }

    /* test_never_both_active, test_sample_counts, test_settling_respected */
    {
        fake_t f; fake_reset(&f, 0);
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 20000, &r);

        CHECK(f.ph_reads > 0 && f.temp_reads > 0);
        CHECK(f.ph_reads_power_on == 0);      /* pH nunca com o NTC energizado */
        CHECK(f.temp_reads_power_off == 0);   /* temperatura só com o NTC energizado */

        CHECK(r.got_ph && r.got_temp);
        CHECK(r.first_ph.requested == 32 && r.first_ph.used == 32 && r.first_ph.valid);
        CHECK(r.first_temp.requested == 20 && r.first_temp.used == 20 && r.first_temp.valid);
        CHECK_NEAR(r.first_ph.mean_counts, 1800.0f, 1e-3f);
        CHECK_NEAR(r.first_temp.mean_counts, 1818.4f, 1e-3f);

        CHECK(f.min_ph_elapsed >= 200);       /* assentamento depois de desligar o NTC */
        CHECK(f.min_temp_elapsed >= 100);     /* assentamento depois de ligar o NTC */
        CHECK(r.ph_outs >= 5 && r.temp_outs >= 5);
        CHECK(!r.power_on_at_temp_event);     /* temp_power(false) vem antes do evento TEMP */
        CHECK(r.have_gap && r.min_ph_out_gap >= 1000);   /* a pausa (idle_ms) entre ciclos existe */
    }

    /* test_adc_failure_invalid: todas as leituras de temperatura falham */
    {
        fake_t f; fake_reset(&f, 0); f.temp_adc_fails = true;
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 20000, &r);
        CHECK(r.got_temp);
        CHECK(!r.first_temp.valid && r.first_temp.used == 0 && isnan(r.first_temp.mean_counts));
        CHECK(r.ph_outs_after_first_temp >= 1);   /* o ciclo não trava */
        CHECK(!r.power_on_at_temp_event);         /* NTC desenergizado antes do evento sair */
    }

    /* test_abort_powers_off: para no meio da fase de temperatura */
    {
        fake_t f; fake_reset(&f, 0);
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        uint32_t t = 0;
        while (!f.power && t < 5000) { run_steps(&m, &f, t, 1, &r); t++; }
        CHECK(f.power == true);
        aqn_meas_abort(&m);
        CHECK(f.power == false);
        /* depois do abort o ciclo recomeça e o pH volta a ser lido com o NTC desligado */
        f.ph_reads_power_on = 0;
        const int ph_before = r.ph_outs;
        run_steps(&m, &f, t, 3000, &r);
        CHECK(r.ph_outs > ph_before && f.ph_reads_power_on == 0);
    }

    /* test_millis_wrap: o contador de ms dá a volta em cada fase do ciclo. A volta
     * acontece `wrap_in` ms depois do início: durante o assentamento do pH (100),
     * a amostragem do pH (250), o assentamento da temperatura (400), a amostragem
     * da temperatura (500) e a espera (800). */
    {
        const uint32_t wrap_in[] = {100, 250, 400, 500, 800};
        for (unsigned k = 0; k < sizeof wrap_in / sizeof wrap_in[0]; k++) {
            const uint32_t t0 = 0u - wrap_in[k];   /* volta a zero em wrap_in[k] ms */
            fake_t f; fake_reset(&f, t0);
            aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of(&f);
            aqn_meas_init(&m, &c, &hw);
            run_t r; memset(&r, 0, sizeof r);
            run_steps(&m, &f, t0, 5000, &r);
            CHECK(r.ph_outs >= 3 && r.temp_outs >= 3);
            CHECK(f.min_ph_elapsed >= 200 && f.min_ph_elapsed < 100000);
            CHECK(f.min_temp_elapsed >= 100 && f.min_temp_elapsed < 100000);
            CHECK(f.min_ph_gap >= 5 && f.min_temp_gap >= 5);   /* intervalo entre amostras */
            CHECK(r.have_gap && r.min_ph_out_gap >= 1000);     /* e a pausa entre ciclos */
            CHECK(f.ph_reads_power_on == 0 && f.temp_reads_power_off == 0);
        }
    }

    return g_fail != 0;
}
