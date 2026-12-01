### Task 6: Configuração persistente

**Files:**
- Create: `firmware/components/aquanow_core/include/aqn_cfg.h`, `firmware/components/aquanow_core/src/cfg.c`
- Test: `firmware/tests/host/test_cfg.c`

**Interfaces:**
- Consumes: `aqn_ntc_cal_t` (Task 3) e `aqn_ph_cal_t` (Task 4).
- Produces:
  ```c
  #define AQN_CFG_VERSION 1
  typedef enum { AQN_TYPE_M = 0, AQN_TYPE_C = 1 } aqn_station_type_t;
  typedef enum { AQN_MODE_OFF = 0, AQN_MODE_FIXED = 1,
                 AQN_MODE_DELTA_NATURAL = 2, AQN_MODE_DELTA_PAIR = 3 } aqn_ctrl_mode_t;
  typedef struct {
      uint8_t tank_id;               /* 1..42; 0 = não configurado */
      uint8_t type, mode, heater_enabled;
      int16_t delta_t_x10;           /* 0..60; padrão 30 */
      int16_t fixed_setpoint_x10;    /* padrão 250 */
      int16_t safe_setpoint_x10;     /* contingência > 6 h; padrão 200 (a definir com o Nupélia) */
      int16_t tmax_x10;              /* padrão 350 */
      float   pid_kp, pid_ki, pid_kd;/* provisórios: 0.5, 0.01, 0.0 até o ensaio em degrau */
      aqn_ntc_cal_t ntc;  aqn_ph_cal_t ph;
  } aqn_cfg_t;
  #define AQN_CFG_BLOB_MAX 128
  typedef enum { AQN_CFG_OK = 0, AQN_CFG_ERR_SIZE, AQN_CFG_ERR_CRC, AQN_CFG_ERR_VERSION } aqn_cfg_err_t;
  uint32_t       aqn_crc32(const void *data, size_t len);            /* CRC-32 IEEE, como em flow_packet.h */
  aqn_cfg_t      aqn_cfg_default(void);
  size_t         aqn_cfg_encode(const aqn_cfg_t *c, uint8_t *buf, size_t cap);   /* 0 se cap insuficiente */
  aqn_cfg_err_t  aqn_cfg_decode(const uint8_t *buf, size_t len, aqn_cfg_t *out);
  bool           aqn_cfg_load_or_default(const uint8_t *buf, size_t len, aqn_cfg_t *out);
  bool           aqn_cfg_set_delta_t(aqn_cfg_t *c, float delta_c);
  ```
- Blob: 4 bytes de cabeçalho (magic `0xA5C0` little-endian, versão, reservado) + estrutura empacotada + CRC-32 de tudo que vem antes, em 4 bytes little-endian. `aqn_cfg_set_delta_t` só aceita valores de 0 a 6 em múltiplos de 0,1 (tolerância de 0,01 sobre o valor × 10); em caso de rejeição não altera a configuração.

- [ ] **Step 1: Write the failing test**

```c
aqn_cfg_t d = aqn_cfg_default();
CHECK(d.heater_enabled == 0 && d.mode == AQN_MODE_OFF);
CHECK(d.tmax_x10 == 350 && d.delta_t_x10 == 30);
CHECK(d.fixed_setpoint_x10 == 250 && d.safe_setpoint_x10 == 200);
uint8_t buf[AQN_CFG_BLOB_MAX];  size_t n = aqn_cfg_encode(&d, buf, sizeof buf);
CHECK(n > 0 && n <= AQN_CFG_BLOB_MAX);
aqn_cfg_t out;  CHECK(aqn_cfg_decode(buf, n, &out) == AQN_CFG_OK);
CHECK(memcmp(&out, &d, sizeof d) == 0);
CHECK(aqn_cfg_encode(&d, buf, 8) == 0);
CHECK(aqn_cfg_decode(buf, n - 1, &out) == AQN_CFG_ERR_SIZE);
buf[10] ^= 0x01;  CHECK(aqn_cfg_decode(buf, n, &out) == AQN_CFG_ERR_CRC);
buf[10] ^= 0x01;
buf[2] = 99;                                   /* versão errada com CRC válido */
uint32_t crc = aqn_crc32(buf, n - 4);  memcpy(buf + n - 4, &crc, 4);
CHECK(aqn_cfg_decode(buf, n, &out) == AQN_CFG_ERR_VERSION);
/* corrompido: cai nos padrões seguros */
aqn_cfg_t x = aqn_cfg_default();  x.heater_enabled = 1;  x.tmax_x10 = 400;
aqn_cfg_encode(&x, buf, sizeof buf);  buf[10] ^= 0x01;
CHECK(!aqn_cfg_load_or_default(buf, n, &out));
CHECK(out.heater_enabled == 0 && out.tmax_x10 == 350);
/* ΔT */
aqn_cfg_t c = aqn_cfg_default();
CHECK(aqn_cfg_set_delta_t(&c, 3.0f) && c.delta_t_x10 == 30);
CHECK(aqn_cfg_set_delta_t(&c, 0.0f) && c.delta_t_x10 == 0);
CHECK(aqn_cfg_set_delta_t(&c, 6.0f) && c.delta_t_x10 == 60);
CHECK(aqn_cfg_set_delta_t(&c, 0.1f) && c.delta_t_x10 == 1);
CHECK(!aqn_cfg_set_delta_t(&c, 6.1f) && c.delta_t_x10 == 1);
CHECK(!aqn_cfg_set_delta_t(&c, -0.1f));
CHECK(!aqn_cfg_set_delta_t(&c, 3.04f));
CHECK(!aqn_cfg_set_delta_t(&c, NAN));
CHECK(c.delta_t_x10 == 1);
```

- [ ] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_cfg`.
- [ ] **Step 3: Implement as funções de `aqn_cfg.h` em `cfg.c`.** O CRC-32 é o mesmo algoritmo de `flow_crc32_ieee` em `~/flow-ultra/main/flow_packet.h:98-112` (polinômio refletido 0xEDB88320, inicial 0xFFFFFFFF, complemento no final).
- [ ] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_cfg` e os anteriores.
- [ ] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_cfg.c
git commit -m "feat(core): configuração com CRC, padrões seguros e validação do ΔT"
```

---

