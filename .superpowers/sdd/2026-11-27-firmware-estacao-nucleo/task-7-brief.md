### Task 7: PID com antecipação e janela de 10 s

**Files:**
- Create: `firmware/components/aquanow_core/include/aqn_pid.h`, `.../src/pid.c`, `.../include/aqn_window.h`, `.../src/window.c`
- Test: `firmware/tests/host/test_pid.c`, `firmware/tests/host/test_window.c`

**Interfaces:**
- Produces:
  ```c
  typedef struct { float kp, ki, kd, i_term, prev_err, duty_max, ff_loss_per_c, ff_rate_gain; bool has_prev; } aqn_pid_t;
  void  aqn_pid_init(aqn_pid_t *p, float kp, float ki, float kd,
                     float duty_max, float ff_loss_per_c, float ff_rate_gain);
  void  aqn_pid_reset(aqn_pid_t *p);
  /* duty entre 0 e duty_max. ref_rate em °C/min; delta_t_c em °C; dt_s em segundos. */
  float aqn_pid_step(aqn_pid_t *p, float setpoint_c, float meas_c,
                     float ref_rate_c_per_min, float delta_t_c, float dt_s);

  uint32_t aqn_window_on_ms(float duty, uint32_t window_ms, uint32_t min_on_ms);
  typedef struct { uint32_t t0_ms, window_ms, on_ms, next_on_ms; bool started; } aqn_window_t;
  void aqn_window_init(aqn_window_t *w, uint32_t window_ms);
  void aqn_window_set_on(aqn_window_t *w, uint32_t on_ms);       /* vale a partir da próxima janela */
  bool aqn_window_level(aqn_window_t *w, uint32_t now_ms, bool allowed);
  ```
- Saída do PID: `duty = clamp(kp·e + I + kd·de/dt + ff_rate_gain·ref_rate + ff_loss_per_c·delta_t, 0, duty_max)`, com `e = setpoint − meas`. A integral é limitada a `[0, duty_max]` (anti-windup). Sem termo derivativo no primeiro passo.
- `aqn_window_on_ms`: `duty` `NaN` ou ≤ 0 dá 0; ≥ 1 dá `window_ms`; senão `duty · window_ms` arredondado ao milissegundo mais próximo, e um tempo menor que `min_on_ms` vira 0 se for menor que `min_on_ms / 2` e `min_on_ms` caso contrário.
- `aqn_window_level`: a primeira chamada inicia a janela; dentro da janela devolve verdadeiro enquanto `now − t0 < on_ms`; ao completar `window_ms` começa outra janela com o `on_ms` pendente; `allowed == false` devolve falso na mesma chamada.

- [ ] **Step 1: Write the failing tests**

`test_pid.c`:
```c
aqn_pid_t p;
aqn_pid_init(&p, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
CHECK_NEAR(aqn_pid_step(&p, 25, 25, 0, 0, 10), 0.0f, 1e-6f);   /* erro zero */
CHECK_NEAR(aqn_pid_step(&p, 26, 25, 0, 0, 10), 0.5f, 1e-6f);   /* kp · 1 °C */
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
CHECK_NEAR(aqn_pid_step(&p, 25, 25, 0.1f, 0, 10), 0.2f, 1e-4f);   /* taxa da referência */
CHECK_NEAR(aqn_pid_step(&p, 25, 25, 0.0f, 3.0f, 10), 0.15f, 1e-4f); /* perda ∝ ΔT */
CHECK_NEAR(aqn_pid_step(&p, 25, 25, -0.1f, 0, 10), 0.0f, 1e-6f);    /* referência esfriando: não vira negativo */
```

`test_window.c`:
```c
CHECK(aqn_window_on_ms(0.0f, 10000, 1000) == 0);
CHECK(aqn_window_on_ms(0.04f, 10000, 1000) == 0);      /* 400 ms < 500 */
CHECK(aqn_window_on_ms(0.06f, 10000, 1000) == 1000);   /* 600 ms sobe para o mínimo */
CHECK(aqn_window_on_ms(0.5f, 10000, 1000) == 5000);
CHECK(aqn_window_on_ms(0.97f, 10000, 1000) == 9700);
CHECK(aqn_window_on_ms(1.0f, 10000, 1000) == 10000);
CHECK(aqn_window_on_ms(1.5f, 10000, 1000) == 10000);
CHECK(aqn_window_on_ms(-0.2f, 10000, 1000) == 0);
CHECK(aqn_window_on_ms(NAN, 10000, 1000) == 0);
aqn_window_t w;  aqn_window_init(&w, 10000);  aqn_window_set_on(&w, 3000);
CHECK(aqn_window_level(&w, 0, true));      CHECK(aqn_window_level(&w, 2999, true));
CHECK(!aqn_window_level(&w, 3000, true));  CHECK(!aqn_window_level(&w, 9999, true));
aqn_window_set_on(&w, 5000);               /* só vale na próxima janela */
CHECK(aqn_window_level(&w, 10000, true));  CHECK(aqn_window_level(&w, 14999, true));
CHECK(!aqn_window_level(&w, 15000, true));
CHECK(!aqn_window_level(&w, 10500, false));        /* não permitido: desliga na hora */
aqn_window_init(&w, 10000);  aqn_window_set_on(&w, 3000);
CHECK(aqn_window_level(&w, 0, true));
aqn_window_set_on(&w, 8000);               /* mudança no meio da janela */
CHECK(!aqn_window_level(&w, 3000, true));  /* a janela atual continua com 3000 ms */
/* volta do contador de ms */
aqn_window_init(&w, 10000);  aqn_window_set_on(&w, 3000);
uint32_t t0 = 0xFFFFF000u;
CHECK(aqn_window_level(&w, t0, true));
CHECK(aqn_window_level(&w, t0 + 2999u, true));     /* cruza o zero do contador */
CHECK(!aqn_window_level(&w, t0 + 3000u, true));
```

- [ ] **Step 2: Run tests to verify they fail** — `firmware/tests/host/run.sh`; Expected: `FALHA test_pid` e `FALHA test_window`.
- [ ] **Step 3: Implement `aqn_pid_init`, `aqn_pid_reset`, `aqn_pid_step` em `pid.c` e `aqn_window_on_ms`, `aqn_window_init`, `aqn_window_set_on`, `aqn_window_level` em `window.c`.** Para a integral, integrar `ki·e·dt` e travar em `[0, duty_max]` (integração condicional).
- [ ] **Step 4: Run tests to verify they pass** — `firmware/tests/host/run.sh`; Expected: `PASS test_pid` e `PASS test_window`, com os anteriores.
- [ ] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_pid.c firmware/tests/host/test_window.c
git commit -m "feat(core): PID com antecipação e janela de 10 s com tempo mínimo ligado"
```

---

