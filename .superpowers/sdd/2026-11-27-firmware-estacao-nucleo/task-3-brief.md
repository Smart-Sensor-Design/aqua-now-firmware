### Task 3: Conversão do NTC e calibração por sonda

**Files:**
- Create: `firmware/components/aquanow_core/include/aqn_ntc.h`, `firmware/components/aquanow_core/src/ntc.c`
- Test: `firmware/tests/host/test_ntc.c`

**Interfaces:**
- Produces:
  ```c
  typedef struct {
      float series_ohm;  /* resistor efetivo; padrão 12520.0f (Fish Finder, commit 6bd6ec2) */
      float r0_ohm;      /* 10000.0f */
      float t0_c;        /* 25.0f */
      float beta;        /* 3950.0f */
      float gain;        /* correção por sonda: T = gain * T_beta + offset_c; padrão 1.0f */
      float offset_c;    /* padrão 0.0f */
  } aqn_ntc_cal_t;
  aqn_ntc_cal_t aqn_ntc_cal_default(void);
  float aqn_ntc_raw_to_celsius(float adc_avg, const aqn_ntc_cal_t *cal);
  int   aqn_ntc_fit_linear(const float *t_meas, const float *t_ref, int n, float *gain, float *offset_c);
  ```
- `aqn_ntc_raw_to_celsius` reproduz a fórmula de `temperature_monitor.c` do Fish Finder: `R = series_ohm / (4095 / adc_avg - 1)`, equação Beta, depois `gain` e `offset_c`; devolve `NAN` se `adc_avg <= 0` ou `>= 4095`. **Atenção:** essa fórmula equivale a NTC no lado do GND e resistor em série no 3,3 V (então temperatura maior dá contagem **menor**), embora o comentário do código do Fish Finder diga o contrário. A topologia real da placa AquaNow vem das folhas restantes do esquemático (Fase 0) e o teste abaixo fixa o comportamento atual para que uma mudança falhe de forma visível.
- `aqn_ntc_fit_linear` ajusta `t_ref ≈ gain * t_meas + offset_c` por mínimos quadrados; devolve 0, ou -1 se `n < 2` ou se as medidas não variam.

- [ ] **Step 1: Write the failing test**

```c
aqn_ntc_cal_t c = aqn_ntc_cal_default();
CHECK_NEAR(c.series_ohm, 12520.0f, 0.1f); CHECK_NEAR(c.beta, 3950.0f, 0.1f);
CHECK_NEAR(c.r0_ohm, 10000.0f, 0.1f);     CHECK_NEAR(c.t0_c, 25.0f, 0.01f);
CHECK_NEAR(c.gain, 1.0f, 1e-6f);          CHECK_NEAR(c.offset_c, 0.0f, 1e-6f);
/* NTC = 10 kΩ => 25 °C; contagem = 4095 * 10000 / (10000 + 12520) = 1818.4 */
CHECK_NEAR(aqn_ntc_raw_to_celsius(1818.4f, &c), 25.0f, 0.05f);
/* mais quente => contagem menor (NTC no lado do GND) */
CHECK_NEAR(aqn_ntc_raw_to_celsius(1500.0f, &c), 32.46f, 0.15f);
CHECK(aqn_ntc_raw_to_celsius(1500.0f, &c) > aqn_ntc_raw_to_celsius(1818.4f, &c));
CHECK(isnan(aqn_ntc_raw_to_celsius(0.0f, &c)));    /* em curto ao GND */
CHECK(isnan(aqn_ntc_raw_to_celsius(4095.0f, &c))); /* aberto */
CHECK(isnan(aqn_ntc_raw_to_celsius(-1.0f, &c)));
c.offset_c = 0.3f;  CHECK_NEAR(aqn_ntc_raw_to_celsius(1818.4f, &c), 25.3f, 0.05f);
c.offset_c = 0.0f;  c.gain = 1.01f;
CHECK_NEAR(aqn_ntc_raw_to_celsius(1818.4f, &c), 25.25f, 0.05f);
/* ajuste: medido = 1,01 * ref + 0,2 */
float ref[3] = {15, 25, 35}, meas[3] = {15.35f, 25.45f, 35.55f}, g, o;
CHECK(aqn_ntc_fit_linear(meas, ref, 3, &g, &o) == 0);
CHECK_NEAR(g, 0.990099f, 1e-4f);  CHECK_NEAR(o, -0.198020f, 1e-4f);
CHECK(aqn_ntc_fit_linear(meas, ref, 1, &g, &o) == -1);
float same[3] = {20, 20, 20};
CHECK(aqn_ntc_fit_linear(same, ref, 3, &g, &o) == -1);
```

- [ ] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_ntc`.
- [ ] **Step 3: Implement `aqn_ntc_cal_default`, `aqn_ntc_raw_to_celsius` e `aqn_ntc_fit_linear` em `ntc.c`.** Fonte da fórmula: `git -C ~/SmartSensorDesign/fish-finder-esp-idf show origin/totalmente-funcional:main/temperature_monitor.c`.
- [ ] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_ntc` e os anteriores.
- [ ] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_ntc.c
git commit -m "feat(core): conversão do NTC (fórmula do Fish Finder) e calibração linear por sonda"
```

---

