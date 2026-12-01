### Task 8: Intertravamentos, boot seguro e contingência de referência

**Files:**
- Create: `firmware/components/aquanow_core/include/aqn_safety.h`, `firmware/components/aquanow_core/src/safety.c`
- Test: `firmware/tests/host/test_safety.c`

**Interfaces:**
- Produces:
  ```c
  #define AQN_FLAG_HEATER_ENABLED (1u << 1)
  #define AQN_FLAG_TEMP_SENSOR    (1u << 2)
  #define AQN_FLAG_PH_SENSOR      (1u << 3)
  #define AQN_FLAG_OVERTEMP       (1u << 4)
  #define AQN_FLAG_NO_REFERENCE   (1u << 6)
  #define AQN_FLAG_CONTINGENCY    (1u << 12)
  typedef struct {
      bool temp_valid; float temp_c; float tmax_c;
      bool heater_enabled; bool had_valid_reading;
  } aqn_safety_in_t;
  typedef struct { bool heater_allowed; uint32_t flags; } aqn_safety_out_t;
  aqn_safety_out_t aqn_safety_eval(const aqn_safety_in_t *in);
  typedef enum { AQN_REF_NORMAL, AQN_REF_HOLD, AQN_REF_SAFE } aqn_ref_state_t;
  aqn_ref_state_t aqn_ref_state(uint32_t age_s);
  uint32_t        aqn_ref_flags(aqn_ref_state_t st);
  float           aqn_setpoint_select(aqn_ref_state_t st, float live_c, float last_c, float safe_c);
  ```
- `aqn_safety_eval`: `heater_allowed` só se `heater_enabled && had_valid_reading && temp_valid`, `temp_c` não for `NaN`, esteja entre 0 e 50 °C (inclusive) e `temp_c <= tmax_c` (T igual a Tmax ainda é permitido; só `T > Tmax` desliga). Flags: `HEATER_ENABLED` espelha a entrada; `TEMP_SENSOR` se `!temp_valid`, `temp_c` for `NaN` ou fora de 0–50 °C; `OVERTEMP` se `temp_c > tmax_c`.
- `aqn_ref_state`: idade até 600 s é `NORMAL`; até 21 600 s é `HOLD`; acima disso `SAFE`. `aqn_ref_flags`: `HOLD` dá `NO_REFERENCE`; `SAFE` dá `NO_REFERENCE | CONTINGENCY`; `NORMAL` dá 0. `aqn_setpoint_select`: `NORMAL` usa `live_c`, `HOLD` usa `last_c`, `SAFE` usa `safe_c`.

- [ ] **Step 1: Write the failing test**

```c
aqn_safety_in_t in = { .temp_valid = true, .temp_c = 30.0f, .tmax_c = 35.0f,
                       .heater_enabled = true, .had_valid_reading = true };
aqn_safety_out_t o = aqn_safety_eval(&in);
CHECK(o.heater_allowed && o.flags == AQN_FLAG_HEATER_ENABLED);
in.temp_c = 35.0f;  CHECK(aqn_safety_eval(&in).heater_allowed);              /* igual a Tmax */
in.temp_c = 35.1f;  o = aqn_safety_eval(&in);
CHECK(!o.heater_allowed && (o.flags & AQN_FLAG_OVERTEMP));
in.temp_c = 30.0f;  in.temp_valid = false;  o = aqn_safety_eval(&in);        /* ADC aberto/curto */
CHECK(!o.heater_allowed && (o.flags & AQN_FLAG_TEMP_SENSOR));
in.temp_valid = true;  in.tmax_c = 60.0f;
in.temp_c = 50.0f;  CHECK(aqn_safety_eval(&in).heater_allowed);
in.temp_c = 50.1f;  o = aqn_safety_eval(&in);
CHECK(!o.heater_allowed && (o.flags & AQN_FLAG_TEMP_SENSOR) && !(o.flags & AQN_FLAG_OVERTEMP));
in.temp_c = -0.1f;  CHECK(!aqn_safety_eval(&in).heater_allowed);
in.temp_c = 0.0f;   CHECK(aqn_safety_eval(&in).heater_allowed);
in.temp_c = NAN;    o = aqn_safety_eval(&in);
CHECK(!o.heater_allowed && (o.flags & AQN_FLAG_TEMP_SENSOR));
in.temp_c = 30.0f;  in.had_valid_reading = false;                             /* boot seguro */
CHECK(!aqn_safety_eval(&in).heater_allowed);
in.had_valid_reading = true;  in.heater_enabled = false;  o = aqn_safety_eval(&in);
CHECK(!o.heater_allowed && !(o.flags & AQN_FLAG_HEATER_ENABLED));
/* contingência da referência */
CHECK(aqn_ref_state(0) == AQN_REF_NORMAL);      CHECK(aqn_ref_state(600) == AQN_REF_NORMAL);
CHECK(aqn_ref_state(601) == AQN_REF_HOLD);      CHECK(aqn_ref_state(21600) == AQN_REF_HOLD);
CHECK(aqn_ref_state(21601) == AQN_REF_SAFE);
CHECK(aqn_ref_flags(AQN_REF_NORMAL) == 0);
CHECK(aqn_ref_flags(AQN_REF_HOLD) == AQN_FLAG_NO_REFERENCE);
CHECK(aqn_ref_flags(AQN_REF_SAFE) == (AQN_FLAG_NO_REFERENCE | AQN_FLAG_CONTINGENCY));
CHECK_NEAR(aqn_setpoint_select(AQN_REF_NORMAL, 28.0f, 27.0f, 20.0f), 28.0f, 1e-6f);
CHECK_NEAR(aqn_setpoint_select(AQN_REF_HOLD,   28.0f, 27.0f, 20.0f), 27.0f, 1e-6f);
CHECK_NEAR(aqn_setpoint_select(AQN_REF_SAFE,   28.0f, 27.0f, 20.0f), 20.0f, 1e-6f);
```

- [ ] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_safety`.
- [ ] **Step 3: Implement as funções de `aqn_safety.h` em `safety.c`.**
- [ ] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_safety` e os anteriores (9 testes `PASS`: board, stats, ntc, ph, meas, cfg, pid, window, safety).
- [ ] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_safety.c
git commit -m "feat(core): intertravamentos, boot seguro e contingência da referência"
```

---

