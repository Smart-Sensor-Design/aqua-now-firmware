### Task 5: Máquina de estados de medição exclusiva

**Files:**
- Create: `firmware/components/aquanow_core/include/aqn_meas.h`, `firmware/components/aquanow_core/src/meas.c`
- Test: `firmware/tests/host/test_meas.c`

**Interfaces:**
- Consumes: `aqn_stats_trimmed_mean` (Task 2).
- Produces:
  ```c
  typedef struct {
      void (*temp_power)(bool on, void *ctx);          /* GPIO19 */
      bool (*read_ph_raw)(float *counts, void *ctx);   /* false = erro do ADC */
      bool (*read_temp_raw)(float *counts, void *ctx);
      void *ctx;
  } aqn_meas_hw_t;
  typedef struct {
      uint16_t ph_samples;      /* 32 */
      uint16_t temp_samples;    /* 20 */
      uint32_t sample_gap_ms;   /* 5 */
      uint32_t ph_settle_ms;    /* 200, provisório: medir na Task 11 */
      uint32_t temp_settle_ms;  /* 100, provisório: medir na Task 11 */
      uint32_t idle_ms;         /* 1000 */
  } aqn_meas_cfg_t;
  typedef enum { AQN_MEAS_EV_NONE, AQN_MEAS_EV_PH, AQN_MEAS_EV_TEMP } aqn_meas_ev_t;
  typedef struct {
      aqn_meas_ev_t ev; float mean_counts; int used; int requested; bool valid;
  } aqn_meas_out_t;
  typedef struct aqn_meas aqn_meas_t;   /* definição completa no cabeçalho, para alocar na pilha */
  aqn_meas_cfg_t aqn_meas_cfg_default(void);
  void           aqn_meas_init(aqn_meas_t *m, const aqn_meas_cfg_t *cfg, const aqn_meas_hw_t *hw);
  aqn_meas_out_t aqn_meas_step(aqn_meas_t *m, uint32_t now_ms);
  void           aqn_meas_abort(aqn_meas_t *m);
  ```
- Comportamento: ciclo `PH_SETTLE → PH_SAMPLING → TEMP_SETTLE → TEMP_SAMPLING → IDLE`. `aqn_meas_init` chama `temp_power(false)` antes de qualquer outra coisa. O pH só é amostrado com `temp_power` em nível baixo e depois de `ph_settle_ms` desde a última chamada `temp_power(false)` (na primeira rodada, desde o primeiro `step`); a temperatura só com `temp_power` em nível alto e depois de `temp_settle_ms`. Cada `step` faz no máximo uma ação (uma amostra, uma troca de estado) e devolve `AQN_MEAS_EV_NONE` até uma fase fechar. Ao fechar a fase de temperatura, `temp_power(false)` é chamado antes de devolver o evento. `valid` é verdadeiro quando `used >= requested / 2`. Falha do ADC em todas as amostras gera um evento inválido (`used = 0`, `mean_counts = NAN`) e o ciclo continua. `aqn_meas_abort` chama `temp_power(false)` e volta a IDLE.

- [ ] **Step 1: Write the failing test** — harness com hardware falso (`fake_t`: nível de `power`, `now`, instantes `t_off`/`t_on` da última troca, contadores de leituras por estado de `power`, menor tempo decorrido desde a troca em cada leitura, flag `temp_adc_fails`, nível de `power` no primeiro evento). `read_ph_raw` devolve 1800, `read_temp_raw` devolve 1818,4. Laço `for (t = t0; ...; t++) { fake.now = t; out = aqn_meas_step(&m, t); }` com passos de 1 ms.

```c
/* test_never_both_active */
CHECK(f.ph_reads > 0 && f.temp_reads > 0);
CHECK(f.ph_reads_power_on == 0);        /* pH nunca com o NTC energizado */
CHECK(f.temp_reads_power_off == 0);     /* temperatura só com o NTC energizado */
/* test_sample_counts */
CHECK(first_ph.requested == 32 && first_ph.used == 32 && first_ph.valid);
CHECK(first_temp.requested == 20 && first_temp.used == 20 && first_temp.valid);
CHECK_NEAR(first_ph.mean_counts, 1800.0f, 1e-3f);
/* test_settling_respected (cfg: ph_settle_ms = 200, temp_settle_ms = 100) */
CHECK(f.min_ph_elapsed >= 200);  CHECK(f.min_temp_elapsed >= 100);
/* test_init_powers_off_first */
CHECK(f.first_power_event_logged && f.first_power_level == false);
/* test_adc_failure_invalid: read_temp_raw sempre falha */
CHECK(!first_temp.valid && first_temp.used == 0 && isnan(first_temp.mean_counts));
CHECK(ph_outputs_after_failure >= 1);   /* o ciclo não trava */
/* test_abort_powers_off: passos até f.power == true, depois aqn_meas_abort */
CHECK(f.power == false);
/* test_millis_wrap: t0 = 0xFFFFFF00u, 5000 passos (o contador dá a volta) */
CHECK(ph_outputs >= 3 && temp_outputs >= 3);
CHECK(f.min_ph_elapsed >= 200 && f.min_ph_elapsed < 100000);
```

- [ ] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_meas`.
- [ ] **Step 3: Implement `aqn_meas_cfg_default`, `aqn_meas_init`, `aqn_meas_step`, `aqn_meas_abort` em `meas.c`**, usando as amostras num buffer fixo de `float[32]` dentro de `aqn_meas_t` e `aqn_stats_trimmed_mean` para a média; todo intervalo por subtração sem sinal.
- [ ] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_meas` e os anteriores.
- [ ] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_meas.c
git commit -m "feat(core): máquina de estados de medição exclusiva entre pH e temperatura"
```

---

