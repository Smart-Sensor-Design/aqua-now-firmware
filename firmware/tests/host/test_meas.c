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
    int temp_mode, ph_mode;               /* padrões de leitura, ver f_temp e f_ph */
    int temp_idx, ph_idx;                 /* índice da leitura dentro do padrão */
    bool first_power_event_logged;
    bool first_power_level;
    int ref_reads, ref_reads_power_off;   /* leituras do "ESP T−" (IO3) e quantas com o NTC desligado */
    int ref_mode, ref_idx;                /* padrões de leitura, ver f_ref */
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
    const int i = f->ph_idx++;
    /* modo 1: uma amostra no trilho do ADC por fase de 32 */
    *counts = (f->ph_mode == 1 && i % 32 == 5) ? 4095.0f : 1800.0f;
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
    const int i = f->temp_idx++;
    switch (f->temp_mode) {
    case 1: *counts = (i % 2) ? 4095.0f : 1818.4f; break;        /* contato intermitente: metade no trilho */
    case 2: *counts = (i % 20 == 7) ? 4095.0f : 1818.4f; break;  /* uma amostra no trilho por fase de 20 */
    case 3: *counts = (i % 2) ? 1900.0f : 1700.0f; break;        /* bimodal sem trilho: espalhamento de 200 */
    case 4: *counts = (i % 2) ? 1830.0f : 1810.0f; break;        /* espalhamento de 20: ruído normal */
    case 5: *counts = (i % 20 == 3) ? 0.0f : 1818.4f; break;     /* uma amostra no trilho de baixo (curto ao GND) */
    default: *counts = 1818.4f;
    }
    return true;
}

/* "ESP T−" (IO3): Vcc/2 do R12/R13, só tem tensão com o GPIO19 alto. */
static bool f_ref(float *counts, void *ctx) {
    fake_t *f = ctx;
    f->ref_reads++;
    if (!f->power) f->ref_reads_power_off++;
    const int i = f->ref_idx++;
    switch (f->ref_mode) {
    case 1: *counts = (i % 20 == 4) ? 4095.0f : 2000.0f; break;   /* uma amostra no trilho por fase */
    case 2: return false;                                         /* ADC falha */
    case 3: *counts = (i % 2) ? 2004.0f : 1996.0f; break;         /* ruído normal */
    case 4: *counts = 2000.0f + 10.0f * (float)(i / 20); break;   /* um valor por fase de 20: fase k lê 2000 + 10k */
    default: *counts = f->power ? 2000.0f : 0.0f;
    }
    return true;
}

typedef struct {
    aqn_meas_out_t first_ph, first_temp, last_temp;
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
    aqn_meas_hw_t hw = { f_power, f_ph, f_temp, f, NULL };
    return hw;
}

static aqn_meas_hw_t hw_of_ref(fake_t *f) {
    aqn_meas_hw_t hw = hw_of(f);
    hw.read_temp_ref_raw = f_ref;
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
            r->last_temp = o;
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
    CHECK(!d.temp_only);                  /* o modo contínuo de bancada nunca vem ligado */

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

    /* modo de bancada "NTC contínuo": NTC sempre energizado, sem fase de pH, uma leitura a cada idle_ms */
    {
        fake_t f; fake_reset(&f, 0);
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); c.temp_only = true; c.idle_ms = 200;
        aqn_meas_hw_t hw = hw_of(&f);
        aqn_meas_init(&m, &c, &hw);
        CHECK(f.first_power_level == false);            /* mesmo assim começa desenergizado */
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 5000, &r);
        CHECK(f.ph_reads == 0 && r.ph_outs == 0);       /* nenhuma leitura de pH */
        CHECK(f.temp_reads_power_off == 0);
        CHECK(r.power_on_at_temp_event && f.power);     /* o NTC continua energizado depois de cada leitura */
        CHECK(f.min_temp_elapsed >= 100);               /* assentamento depois de ligar */
        CHECK(r.temp_outs >= 15 && r.temp_outs <= 17);  /* 5 s / (200 ms de pausa + 20 amostras de 5 ms) ≈ 16 */
        CHECK(r.first_temp.valid && r.first_temp.used == 20);
        aqn_meas_abort(&m);
        CHECK(!f.power);                                /* abortar desenergiza também neste modo */
        run_steps(&m, &f, 5000, 1000, &r);
        CHECK(f.power && f.ph_reads == 0);              /* e o próximo ciclo volta a energizar, ainda sem pH */
    }

    /* test_rails_and_spread: uma leitura com amostras no trilho do ADC (NTC aberto,
     * em curto ou com mau contato) ou muito espalhada NÃO pode virar uma média
     * "válida" de aparência fria. Antes bastava metade das amostras no trilho para
     * a média robusta de 2σ não descartar nada e sair uma temperatura falsa. */
    {
        /* normal: sem trilho, min = max */
        fake_t f; fake_reset(&f, 0);
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 3000, &r);
        CHECK(r.first_temp.valid && r.first_temp.rail_samples == 0);
        CHECK_NEAR(r.first_temp.min_counts, 1818.4f, 1e-3f);
        CHECK_NEAR(r.first_temp.max_counts, 1818.4f, 1e-3f);
        CHECK(r.first_ph.valid && r.first_ph.rail_samples == 0);

        /* modo 1: contato intermitente, 10 de 20 amostras no trilho */
        fake_reset(&f, 0); f.temp_mode = 1;
        aqn_meas_init(&m, &c, &hw); memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 3000, &r);
        CHECK(!r.first_temp.valid && r.first_temp.rail_samples == 10);
        CHECK_NEAR(r.first_temp.max_counts, 4095.0f, 1e-3f);

        /* modo 2: UMA amostra no trilho já invalida a fase */
        fake_reset(&f, 0); f.temp_mode = 2;
        aqn_meas_init(&m, &c, &hw); memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 3000, &r);
        CHECK(!r.first_temp.valid && r.first_temp.rail_samples == 1);

        /* modo 3: bimodal sem trilho (200 contagens de espalhamento) */
        fake_reset(&f, 0); f.temp_mode = 3;
        aqn_meas_init(&m, &c, &hw); memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 3000, &r);
        CHECK(!r.first_temp.valid && r.first_temp.rail_samples == 0);
        CHECK_NEAR(r.first_temp.min_counts, 1700.0f, 1e-3f);
        CHECK_NEAR(r.first_temp.max_counts, 1900.0f, 1e-3f);

        /* modo 4: espalhamento de 20 contagens é ruído normal e continua válido */
        fake_reset(&f, 0); f.temp_mode = 4;
        aqn_meas_init(&m, &c, &hw); memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 3000, &r);
        CHECK(r.first_temp.valid);

        /* modo 5: uma amostra em 0 (em curto ao GND) também invalida a fase */
        fake_reset(&f, 0); f.temp_mode = 5;
        aqn_meas_init(&m, &c, &hw); memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 3000, &r);
        CHECK(!r.first_temp.valid && r.first_temp.rail_samples == 1);
        CHECK_NEAR(r.first_temp.min_counts, 0.0f, 1e-3f);

        /* pH com uma amostra no trilho (PO saturado) também é inválido */
        fake_reset(&f, 0); f.ph_mode = 1;
        aqn_meas_init(&m, &c, &hw); memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 3000, &r);
        CHECK(!r.first_ph.valid && r.first_ph.rail_samples == 1);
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

    /* referência do NTC ("ESP T−", IO3): amostrada junto com cada amostra do NTC, só com o GPIO19 alto */
    {
        fake_t f; fake_reset(&f, 0);
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of_ref(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 5000, &r);
        CHECK(r.got_temp && r.first_temp.valid);
        CHECK(r.first_temp.ref_valid);
        CHECK_NEAR(r.first_temp.ref_mean_counts, 2000.0f, 0.01f);
        CHECK(f.ref_reads == f.temp_reads);           /* um par (T+, T−) por amostra */
        CHECK(f.ref_reads_power_off == 0);
        CHECK(!r.first_ph.ref_valid);                 /* o pH não tem referência */
    }
    {   /* ruído normal: média das amostras */
        fake_t f; fake_reset(&f, 0); f.ref_mode = 3;
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of_ref(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 5000, &r);
        CHECK(r.first_temp.ref_valid);
        CHECK_NEAR(r.first_temp.ref_mean_counts, 2000.0f, 0.01f);
    }
    {   /* uma amostra da referência no trilho: referência inválida, a leitura do NTC em si continua válida */
        fake_t f; fake_reset(&f, 0); f.ref_mode = 1;
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of_ref(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 5000, &r);
        CHECK(r.first_temp.valid && !r.first_temp.ref_valid);
    }
    {   /* ADC da referência falhando */
        fake_t f; fake_reset(&f, 0); f.ref_mode = 2;
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of_ref(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 5000, &r);
        CHECK(r.first_temp.valid && !r.first_temp.ref_valid);
        CHECK(isnan(r.first_temp.ref_mean_counts));
    }
    {   /* sem a função de referência (NULL): nunca válida, nada quebra */
        fake_t f; fake_reset(&f, 0);
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); aqn_meas_hw_t hw = hw_of(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 5000, &r);
        CHECK(r.first_temp.valid && !r.first_temp.ref_valid && f.ref_reads == 0);
    }
    {   /* cada fase começa a média da referência do zero (ciclo normal e modo contínuo) */
        for (int cont = 0; cont < 2; cont++) {
            fake_t f; fake_reset(&f, 0); f.ref_mode = 4;
            aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); c.temp_only = cont; c.idle_ms = cont ? 200 : 1000;
            aqn_meas_hw_t hw = hw_of_ref(&f);
            aqn_meas_init(&m, &c, &hw);
            run_t r; memset(&r, 0, sizeof r);
            run_steps(&m, &f, 0, 6000, &r);
            CHECK(r.temp_outs >= 3);
            CHECK(r.last_temp.ref_valid);
            CHECK_NEAR(r.last_temp.ref_mean_counts, 2000.0f + 10.0f * (float)(r.temp_outs - 1), 0.01f);
        }
    }
    {   /* modo contínuo de bancada também lê a referência */
        fake_t f; fake_reset(&f, 0);
        aqn_meas_t m; aqn_meas_cfg_t c = test_cfg(); c.temp_only = true; c.idle_ms = 200;
        aqn_meas_hw_t hw = hw_of_ref(&f);
        aqn_meas_init(&m, &c, &hw);
        run_t r; memset(&r, 0, sizeof r);
        run_steps(&m, &f, 0, 2000, &r);
        CHECK(r.first_temp.ref_valid && f.ref_reads_power_off == 0);
    }

    return g_fail != 0;
}
