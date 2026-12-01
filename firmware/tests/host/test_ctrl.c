#include "aqn_ctrl.h"
#include "aqn_meas.h"
#include "aqn_safety.h"
#include "check.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

/* Tensão no GPIO8 para uma temperatura (circuito de 30/11/2026: R11 10 kΩ do GPIO19 a 3,3 V até o nó, NTC do nó ao GND). */
static double volts_for_celsius(double t_c) {
    const double r = 10000.0 * exp(3950.0 * (1.0 / (t_c + 273.15) - 1.0 / 298.15));
    return 3.3 * r / (10000.0 + r);
}
/* Nos testes de ponta a ponta o "ADC" falso é linear: contagem = tensão / 3,3 · 4095 (a cola real usa a calibração do ADC). */
static double raw_for_celsius(double t_c) { return volts_for_celsius(t_c) / 3.3 * 4095.0; }
static float volts_for_raw(float counts) { return counts * 3.3f / 4095.0f; }
#define NTC_ABERTO_V 3.25f        /* J5 vazio: o R11 puxa o nó para perto de Vcc, ainda abaixo do trilho do ADC */

static aqn_cfg_t cfg_c_fixed(void) {
    aqn_cfg_t c = aqn_cfg_default();
    c.type = AQN_TYPE_C;
    c.mode = AQN_MODE_FIXED;
    c.heater_enabled = 1;
    c.fixed_setpoint_x10 = 300;     /* 30,0 °C */
    c.tmax_x10 = 350;               /* 35,0 °C */
    return c;
}

static aqn_ctrl_in_t in_none(void) {
    aqn_ctrl_in_t in;
    memset(&in, 0, sizeof in);
    in.ev.ev = AQN_MEAS_EV_NONE;
    return in;
}

static aqn_ctrl_in_t in_temp(double t_c) {
    aqn_ctrl_in_t in = in_none();
    const float raw = (float)raw_for_celsius(t_c);
    in.ev.ev = AQN_MEAS_EV_TEMP;
    in.ev.mean_counts = raw;
    in.ev.min_counts = raw;
    in.ev.max_counts = raw;
    in.ev.used = 20;
    in.ev.requested = 20;
    in.ev.valid = true;
    in.temp_volts_ok = true;
    in.temp_volts = (float)volts_for_celsius(t_c);
    in.ev.ref_valid = true;                   /* "ESP T−" = Vcc/2 */
    in.ev.ref_mean_counts = 2047.5f;
    in.temp_ref_volts_ok = true;
    in.temp_ref_volts = 1.65f;
    return in;
}

/* Medição que o ADC considera boa (sem trilho), mas com o J5 vazio: só a conversão pelo circuito sabe que é aberto. */
static aqn_ctrl_in_t in_temp_aberto(void) {
    aqn_ctrl_in_t in = in_temp(25.0);
    in.temp_volts = NTC_ABERTO_V;
    return in;
}

static aqn_ctrl_in_t in_temp_bad(void) {          /* NTC aberto, em curto, com mau contato... */
    aqn_ctrl_in_t in = in_none();
    in.ev.ev = AQN_MEAS_EV_TEMP;
    in.ev.mean_counts = NAN;
    in.ev.min_counts = NAN;
    in.ev.max_counts = NAN;
    in.ev.requested = 20;
    in.ev.valid = false;
    return in;
}

/* ---- simulação com eventos sintéticos de temperatura (a cada 1400 ms) ---------- */
typedef struct {
    double temp_c;             /* temperatura da água */
    uint32_t bad_from_ms;      /* a partir daqui os eventos são inválidos (UINT32_MAX = nunca) */
    uint32_t stop_from_ms;     /* a partir daqui não chegam mais eventos */
} scenario_t;

typedef struct {
    uint32_t on_ms;            /* ms com o aquecedor ligado */
    bool on_while_invalid;     /* aquecedor ligado com a leitura inválida (nunca pode) */
    bool on_just_before_bad;   /* estava ligado logo antes do primeiro evento inválido */
    bool off_in_same_step;     /* desligou no mesmo passo do primeiro evento inválido */
    bool on_after_stale;       /* ligado depois de a última leitura vencer */
    uint32_t last_event_rel;
    uint32_t first_on_rel;
    aqn_ctrl_out_t last;
    aqn_ctrl_out_t at_bad;
} sim_t;

static sim_t simulate(const aqn_cfg_t *cfg, uint32_t t0, uint32_t dur, scenario_t sc) {
    aqn_ctrl_t c;
    aqn_ctrl_init(&c, cfg);
    sim_t s;
    memset(&s, 0, sizeof s);
    s.first_on_rel = UINT32_MAX;
    bool seen_bad = false, prev_heater = false;
    for (uint32_t rel = 0; rel < dur; rel++) {
        aqn_ctrl_in_t in = in_none();
        const bool cadence = (rel % 1400u) == 700u;
        if (cadence && rel < sc.stop_from_ms) {
            in = (rel >= sc.bad_from_ms) ? in_temp_bad() : in_temp(sc.temp_c);
            s.last_event_rel = rel;
        }
        const aqn_ctrl_out_t o = aqn_ctrl_step(&c, &in, t0 + rel);
        if (o.heater) {
            s.on_ms++;
            if (s.first_on_rel == UINT32_MAX) s.first_on_rel = rel;
            if (!o.temp_valid) s.on_while_invalid = true;
            if (rel > s.last_event_rel + AQN_TEMP_MAX_AGE_MS && rel >= sc.stop_from_ms) s.on_after_stale = true;
        }
        if (in.ev.ev == AQN_MEAS_EV_TEMP && !in.ev.valid && !seen_bad) {
            seen_bad = true;
            s.on_just_before_bad = prev_heater;
            s.off_in_same_step = !o.heater;
            s.at_bad = o;
        }
        prev_heater = o.heater;
        s.last = o;
    }
    return s;
}

/* ---- medição REAL (aqn_meas) com hardware falso, ponta a ponta ----------------- */
typedef struct {
    uint32_t now;
    double water_c;
    uint32_t bad_from_ms;      /* a partir daqui o contato do NTC é intermitente */
    int idx;
} e2e_hw_t;

static void e2e_power(bool on, void *ctx) { (void)on; (void)ctx; }
static bool e2e_ph(float *counts, void *ctx) { (void)ctx; *counts = 1800.0f; return true; }
static bool e2e_ref(float *counts, void *ctx) { (void)ctx; *counts = 2047.5f; return true; }   /* 1,65 V */
static bool e2e_temp(float *counts, void *ctx) {
    e2e_hw_t *h = ctx;
    const int i = h->idx++;
    if (h->now >= h->bad_from_ms && (i % 2)) {
        *counts = 4095.0f;                                   /* contato aberto */
    } else {
        *counts = (float)raw_for_celsius(h->water_c);
    }
    return true;
}

typedef struct { bool on_before_bad; bool on_after_bad; bool ever_on; uint32_t first_bad_ms; } e2e_res_t;

static e2e_res_t run_e2e(double water_c, uint32_t bad_from_ms, uint32_t dur) {
    e2e_hw_t h = { 0, water_c, bad_from_ms, 0 };
    aqn_meas_hw_t hw = { e2e_power, e2e_ph, e2e_temp, &h, e2e_ref };
    aqn_meas_cfg_t mc = aqn_meas_cfg_default();
    aqn_meas_t m;
    aqn_meas_init(&m, &mc, &hw);
    const aqn_cfg_t cfg = cfg_c_fixed();
    aqn_ctrl_t c;
    aqn_ctrl_init(&c, &cfg);
    e2e_res_t r = { false, false, false, 0 };
    bool bad_seen = false;
    for (uint32_t t = 0; t < dur; t++) {
        h.now = t;
        aqn_ctrl_in_t in = in_none();
        in.ev = aqn_meas_step(&m, t);
        if (in.ev.ev == AQN_MEAS_EV_TEMP && in.ev.valid) {     /* o que a cola (control_task.c) faz com a contagem */
            in.temp_volts_ok = true;
            in.temp_volts = volts_for_raw(in.ev.mean_counts);
            in.temp_ref_volts_ok = in.ev.ref_valid;
            in.temp_ref_volts = volts_for_raw(in.ev.ref_mean_counts);
        }
        const aqn_ctrl_out_t o = aqn_ctrl_step(&c, &in, t);
        if (in.ev.ev == AQN_MEAS_EV_TEMP && !in.ev.valid && !bad_seen) {
            bad_seen = true;
            r.first_bad_ms = t;
        }
        if (o.heater) {
            r.ever_on = true;
            if (!bad_seen) r.on_before_bad = true;
            else r.on_after_bad = true;
        }
    }
    return r;
}

int main(void) {
    const aqn_cfg_t cfg = cfg_c_fixed();
    const scenario_t normal = { 25.0, UINT32_MAX, UINT32_MAX };   /* água 5 °C abaixo do setpoint */

    /* J5 vazio com o ADC "bom" (sem trilho): a conversão pelo circuito acusa aberto e o aquecedor não liga; uma leitura
     * de verdade depois disso liga normalmente (água 5 °C abaixo do setpoint) */
    {
        aqn_ctrl_t c; aqn_ctrl_init(&c, &cfg);
        bool on_aberto = false, on_depois = false, valid_aberto = false;
        for (uint32_t t = 0; t < 30000; t++) {
            aqn_ctrl_in_t in = in_none();
            if (t % 1400 == 0) in = (t < 15000) ? in_temp_aberto() : in_temp(25.0);
            const aqn_ctrl_out_t o = aqn_ctrl_step(&c, &in, t);
            if (t < 15000) { on_aberto |= o.heater; valid_aberto |= o.temp_valid; }
            else on_depois |= o.heater;
        }
        CHECK(!on_aberto);
        CHECK(!valid_aberto);
        CHECK(on_depois);
    }

    /* a cola não conseguiu converter a contagem em volts: inválida, mesmo com o ADC "bom" */
    {
        aqn_ctrl_t c; aqn_ctrl_init(&c, &cfg);
        aqn_ctrl_in_t in = in_temp(25.0);
        in.temp_volts_ok = false;
        CHECK(!aqn_ctrl_step(&c, &in, 0).temp_valid);
    }

    /* Vcc medido pela referência: com o GPIO19 a 3,20 V, T+ e T− caem juntos e a temperatura sai certa */
    {
        aqn_ctrl_t c; aqn_ctrl_init(&c, &cfg);
        aqn_ctrl_in_t in = in_temp(25.0);
        in.temp_volts = (float)(volts_for_celsius(28.0) / 3.3 * 3.20);
        in.temp_ref_volts = 1.60f;
        const aqn_ctrl_out_t o = aqn_ctrl_step(&c, &in, 0);
        CHECK(o.temp_valid);
        CHECK_NEAR(o.temp_c, 28.0f, 0.01f);
    }
    /* sem referência válida (IO3 com trilho, falha do ADC ou fora de ±10 %): leitura inválida, aquecedor desligado */
    {
        aqn_ctrl_t c; aqn_ctrl_init(&c, &cfg);
        aqn_ctrl_in_t in = in_temp(25.0);
        in.ev.ref_valid = false;
        CHECK(!aqn_ctrl_step(&c, &in, 0).temp_valid);
        in = in_temp(25.0);
        in.temp_ref_volts_ok = false;
        CHECK(!aqn_ctrl_step(&c, &in, 1).temp_valid);
        in = in_temp(25.0);
        in.temp_ref_volts = 1.40f;                                  /* Vcc "medido" de 2,8 V: algo está errado */
        CHECK(!aqn_ctrl_step(&c, &in, 2).temp_valid);
    }
    /* ref_gain = 0 (placa sem o "ESP T−"): ignora a referência e usa o vcc_v da calibração */
    {
        aqn_cfg_t semref = cfg;
        semref.ntc.ref_gain = 0.0f;
        aqn_ctrl_t c; aqn_ctrl_init(&c, &semref);
        aqn_ctrl_in_t in = in_temp(25.0);
        in.ev.ref_valid = false;
        in.temp_ref_volts_ok = false;
        const aqn_ctrl_out_t o = aqn_ctrl_step(&c, &in, 0);
        CHECK(o.temp_valid);
        CHECK_NEAR(o.temp_c, 25.0f, 0.01f);
    }

    /* boot seguro: sem nenhuma leitura o aquecedor nunca liga */
    {
        aqn_ctrl_t c; aqn_ctrl_init(&c, &cfg);
        bool ever_on = false;
        for (uint32_t t = 0; t < 20000; t++) {
            const aqn_ctrl_in_t in = in_none();
            if (aqn_ctrl_step(&c, &in, t).heater) ever_on = true;
        }
        CHECK(!ever_on);
    }

    /* aquecimento normal: abaixo do setpoint, depois da primeira leitura válida o
     * aquecedor liga (o tempo ligado calculado vale a partir da janela seguinte) */
    {
        const sim_t s = simulate(&cfg, 0, 40000, normal);
        CHECK(!s.on_while_invalid);
        CHECK(s.first_on_rel == 700);   /* liga no MESMO passo da primeira leitura válida (o 1º evento é em 700 ms), sem esperar uma janela de 10 s */
        CHECK(s.on_ms >= 29000);
        CHECK_NEAR(s.last.setpoint_c, 30.0f, 1e-4f);
        CHECK(s.last.duty >= 0.99f);
        CHECK(s.last.temp_valid && (s.last.flags & AQN_FLAG_HEATER_ENABLED));
    }

    /* NTC aberto ou em curto COM o aquecedor ligado: desliga no MESMO passo e a flag 2 sobe */
    {
        scenario_t sc = normal; sc.bad_from_ms = 25000;
        const sim_t s = simulate(&cfg, 0, 40000, sc);
        CHECK(s.on_just_before_bad);                    /* o teste só vale se estava ligado */
        CHECK(s.off_in_same_step);
        CHECK(s.at_bad.flags & AQN_FLAG_TEMP_SENSOR);
        CHECK(!s.on_while_invalid);
        CHECK(!s.last.heater);
    }

    /* medição travada: sem eventos, depois de 5 s a leitura vence e o aquecedor desliga */
    {
        scenario_t sc = normal; sc.stop_from_ms = 25000;
        const sim_t s = simulate(&cfg, 0, 45000, sc);
        CHECK(s.on_ms > 0);
        CHECK(!s.on_after_stale);
        CHECK(!s.last.heater && !s.last.temp_valid);
    }

    /* sobretemperatura: água acima de Tmax nunca liga e levanta a flag 4 */
    {
        scenario_t sc = normal; sc.temp_c = 36.0;
        const sim_t s = simulate(&cfg, 0, 40000, sc);
        CHECK(s.on_ms == 0);
        CHECK(s.last.flags & AQN_FLAG_OVERTEMP);
    }

    /* setpoint atingido: acima do setpoint e abaixo de Tmax o duty é zero */
    {
        scenario_t sc = normal; sc.temp_c = 31.0;
        const sim_t s = simulate(&cfg, 0, 40000, sc);
        CHECK(s.on_ms == 0);
        CHECK_NEAR(s.last.duty, 0.0f, 1e-6f);
    }

    /* o que não é "tipo C em setpoint fixo habilitado" nunca aquece nesta fase */
    {
        aqn_cfg_t x = cfg; x.type = AQN_TYPE_M;
        CHECK(simulate(&x, 0, 40000, normal).on_ms == 0);
        x = cfg; x.mode = AQN_MODE_OFF;
        CHECK(simulate(&x, 0, 40000, normal).on_ms == 0);
        x = cfg; x.mode = AQN_MODE_DELTA_NATURAL;
        CHECK(simulate(&x, 0, 40000, normal).on_ms == 0);
        x = cfg; x.mode = AQN_MODE_DELTA_PAIR;
        CHECK(simulate(&x, 0, 40000, normal).on_ms == 0);
        x = cfg; x.heater_enabled = 0;
        CHECK(simulate(&x, 0, 40000, normal).on_ms == 0);
    }

    /* cadência do PID: com erro pequeno o duty NÃO satura e depende de o PID rodar uma
     * vez por janela. Água a 29,8 °C (erro 0,2 °C): kp·e = 0,1 e a integral soma
     * ki·e·dt = 0,02 a cada janela; em 40 s o PID roda 4 vezes e o duty é ~0,18. Rodar
     * a cada passo de 1 ms saturaria em 1,0. */
    {
        const scenario_t slight = { 29.8, UINT32_MAX, UINT32_MAX };
        const sim_t a = simulate(&cfg, 0, 40000, slight);
        CHECK_NEAR(a.last.duty, 0.18f, 0.03f);
        const sim_t b = simulate(&cfg, 0u - 15000u, 40000, slight);   /* o PID também atravessa a volta */
        CHECK_NEAR(b.last.duty, a.last.duty, 1e-6f);
        CHECK(b.on_ms == a.on_ms);
    }

    /* tempo mínimo ligado: água a 29,88 °C dá duty ~0,06 (600 ms de 10 s); abaixo de
     * 1 s sobe para o mínimo de 1 s por janela: 4 janelas em 40 s (a primeira já vale) = 4000 ms */
    {
        const scenario_t tiny = { 29.88, UINT32_MAX, UINT32_MAX };
        const sim_t s = simulate(&cfg, 0, 40000, tiny);
        CHECK(s.on_ms >= 3900 && s.on_ms <= 4100);
    }

    /* volta do contador de ms: o mesmo cenário, com a volta no meio, dá exatamente o
     * mesmo tempo ligado */
    {
        const sim_t a = simulate(&cfg, 0, 40000, normal);
        const sim_t b = simulate(&cfg, 0u - 15000u, 40000, normal);
        CHECK(a.on_ms >= 29000);
        CHECK(b.on_ms == a.on_ms);
        CHECK(b.first_on_rel == a.first_on_rel);
        scenario_t sc = normal; sc.bad_from_ms = 25000;
        const sim_t d = simulate(&cfg, 0u - 15000u, 40000, sc);
        CHECK(d.on_just_before_bad && d.off_in_same_step);
    }

    /* ponta a ponta com a medição real: contato intermitente no NTC a partir de 30 s */
    {
        const e2e_res_t r = run_e2e(25.0, 30000, 120000);
        CHECK(r.on_before_bad);                 /* estava aquecendo normalmente */
        CHECK(r.first_bad_ms >= 30000);         /* a fase ruim foi detectada... */
        CHECK(!r.on_after_bad);                 /* ...e o aquecedor nunca mais ligou */
    }
    /* o cenário da revisão: água a 36 °C (acima de Tmax) e contato intermitente: nunca liga */
    {
        const e2e_res_t r = run_e2e(36.0, 30000, 120000);
        CHECK(!r.ever_on);
    }

    /* modo "sempre ligado": o aquecedor fica alto em todo passo, inclusive sem leitura, com água acima de Tmax e com
     * NTC inválido; a temperatura e os flags continuam sendo calculados (só monitora) */
    {
        const aqn_cfg_t cfg = aqn_cfg_default();           /* padrão seguro: tipo M, desabilitado */
        aqn_ctrl_t c;
        aqn_ctrl_init(&c, &cfg);
        c.always_on = true;
        aqn_ctrl_out_t o = aqn_ctrl_step(&c, &(aqn_ctrl_in_t){0}, 0);
        CHECK(o.heater);                                    /* boot, sem leitura: já ligado */
        CHECK(o.duty == 1.0f);
        o = aqn_ctrl_step(&c, &(aqn_ctrl_in_t){0}, 1);
        aqn_ctrl_in_t t = in_temp(36.0);
        o = aqn_ctrl_step(&c, &t, 100);
        CHECK(o.heater);                                    /* acima de Tmax (35 °C): continua ligado */
        CHECK(o.temp_valid && fabsf(o.temp_c - 36.0f) < 0.3f);
        CHECK((o.flags & AQN_FLAG_OVERTEMP) != 0);          /* ...mas o flag informa */
        t = in_temp_bad();
        o = aqn_ctrl_step(&c, &t, 200);
        CHECK(o.heater);                                    /* NTC inválido: continua ligado */
        CHECK(!o.temp_valid && (o.flags & AQN_FLAG_TEMP_SENSOR) != 0);
        o = aqn_ctrl_step(&c, &(aqn_ctrl_in_t){0}, 200000); /* leitura vencida há muito tempo */
        CHECK(o.heater);
    }

    return g_fail != 0;
}
