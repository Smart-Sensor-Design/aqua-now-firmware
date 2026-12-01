### Task 2: Média robusta

**Files:**
- Create: `firmware/components/aquanow_core/include/aqn_stats.h`, `firmware/components/aquanow_core/src/stats.c`
- Test: `firmware/tests/host/test_stats.c`

**Interfaces:**
- Produces: `int aqn_stats_trimmed_mean(const float *v, int n, float *out);` Ignora `NaN`, descarta valores a mais de 2 desvios-padrão (populacional) da média (comparação estrita `>`), devolve a quantidade usada e grava a média em `*out` (`NAN` se nenhuma amostra válida).

- [ ] **Step 1: Write the failing test**

```c
float m;
float a[10] = {1,1,1,1,1,1,1,1,1,100};
CHECK(aqn_stats_trimmed_mean(a, 10, &m) == 9);   CHECK_NEAR(m, 1.0f, 1e-6f);
float b[3] = {NAN, 2.0f, 4.0f};
CHECK(aqn_stats_trimmed_mean(b, 3, &m) == 2);    CHECK_NEAR(m, 3.0f, 1e-6f);
float c[2] = {NAN, NAN};
CHECK(aqn_stats_trimmed_mean(c, 2, &m) == 0);    CHECK(isnan(m));
float d[1] = {5.0f};
CHECK(aqn_stats_trimmed_mean(d, 1, &m) == 1);    CHECK_NEAR(m, 5.0f, 1e-6f);
float e[4] = {2,2,2,2};                          /* desvio zero: nada é descartado */
CHECK(aqn_stats_trimmed_mean(e, 4, &m) == 4);    CHECK_NEAR(m, 2.0f, 1e-6f);
CHECK(aqn_stats_trimmed_mean(a, 0, &m) == 0);    CHECK(isnan(m));
```

- [ ] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_stats` (símbolo indefinido).
- [ ] **Step 3: Implement `aqn_stats_trimmed_mean` em `stats.c`**: duas passagens (média e desvio dos válidos; depois média dos que ficaram dentro de 2σ).
- [ ] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_stats` e `PASS test_board`.
- [ ] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_stats.c
git commit -m "feat(core): média robusta com descarte de valores a mais de 2 desvios"
```

---

