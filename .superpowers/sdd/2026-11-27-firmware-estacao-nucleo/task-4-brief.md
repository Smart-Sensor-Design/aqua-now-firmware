### Task 4: Conversão do pH e calibração em volts

**Files:**
- Create: `firmware/components/aquanow_core/include/aqn_ph.h`, `firmware/components/aquanow_core/src/ph.c`
- Test: `firmware/tests/host/test_ph.c`

**Interfaces:**
- Produces:
  ```c
  typedef struct { float ph; float volts; } aqn_ph_point_t;
  typedef struct {
      float v7;         /* tensão do módulo em pH 7 (V) */
      float slope_v_ph; /* V por unidade de pH, medida a t_cal_c (negativa) */
      float t_cal_c;    /* temperatura da água na calibração */
  } aqn_ph_cal_t;
  int   aqn_ph_cal_fit(const aqn_ph_point_t *pts, int n, float t_cal_c, aqn_ph_cal_t *out);
  float aqn_ph_from_volts(float volts, float temp_c, const aqn_ph_cal_t *cal);
  bool  aqn_ph_cal_accept(const aqn_ph_cal_t *cal, float nominal_slope_v_ph,
                          float nominal_v7, float v7_tol_v);
  ```
- `aqn_ph_cal_fit`: mínimos quadrados de `V = a + b·pH`; `v7 = a + 7b`, `slope = b`; devolve -1 se `n < 2` ou se todos os pH forem iguais.
- `aqn_ph_from_volts`: `pH = 7 + (V − v7) / (slope · (T + 273,15) / (t_cal_c + 273,15))`; o pH 7 não depende da temperatura; devolve `NAN` se `volts` for `NaN`.
- `aqn_ph_cal_accept`: `|slope| / |nominal|` entre 0,92 e 1,02 **e** `|v7 − nominal_v7| ≤ v7_tol_v`. Os critérios da especificação (92–102 % e ±30 mV) pressupunham frente de pH de ganho conhecido; os valores nominais do PH4502C vêm da bancada (Task 11) e os números do teste são só fixtures da conta.

- [ ] **Step 1: Write the failing test**

```c
aqn_ph_point_t p2[2] = {{7.0f, 2.500f}, {4.0f, 3.040f}};
aqn_ph_cal_t c;
CHECK(aqn_ph_cal_fit(p2, 2, 25.0f, &c) == 0);
CHECK_NEAR(c.v7, 2.500f, 1e-4f);  CHECK_NEAR(c.slope_v_ph, -0.180f, 1e-4f);
CHECK_NEAR(aqn_ph_from_volts(2.8f, 25.0f, &c), 5.3333f, 0.002f);
CHECK_NEAR(aqn_ph_from_volts(2.8f, 35.0f, &c), 5.3875f, 0.003f); /* inclinação * 308,15/298,15 */
CHECK_NEAR(aqn_ph_from_volts(2.5f, 35.0f, &c), 7.0f, 1e-3f);     /* pH 7 não muda com a temperatura */
CHECK(isnan(aqn_ph_from_volts(NAN, 25.0f, &c)));
aqn_ph_point_t p3[3] = {{7, 2.500f}, {4, 3.040f}, {10, 1.960f}}; /* colineares */
CHECK(aqn_ph_cal_fit(p3, 3, 25.0f, &c) == 0);
CHECK_NEAR(c.slope_v_ph, -0.180f, 1e-4f);  CHECK_NEAR(c.v7, 2.500f, 1e-4f);
CHECK(aqn_ph_cal_fit(p2, 1, 25.0f, &c) == -1);
aqn_ph_point_t dup[2] = {{7, 2.5f}, {7, 2.6f}};
CHECK(aqn_ph_cal_fit(dup, 2, 25.0f, &c) == -1);
aqn_ph_cal_t k = {2.500f, -0.180f, 25.0f};
CHECK(aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));
k.slope_v_ph = -0.166f; CHECK(aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));   /* 92,2 % */
k.slope_v_ph = -0.160f; CHECK(!aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));  /* 88,9 % */
k.slope_v_ph = -0.183f; CHECK(aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));   /* 101,7 % */
k.slope_v_ph = -0.186f; CHECK(!aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));  /* 103,3 % */
k.slope_v_ph = -0.180f; k.v7 = 2.54f;
CHECK(!aqn_ph_cal_accept(&k, -0.180f, 2.5f, 0.03f));                          /* offset de 40 mV */
```

- [ ] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_ph`.
- [ ] **Step 3: Implement as três funções em `ph.c`.**
- [ ] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_ph` e os anteriores.
- [ ] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_ph.c
git commit -m "feat(core): conversão do pH em volts com compensação de temperatura e critério de aceite"
```

---

