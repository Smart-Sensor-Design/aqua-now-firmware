# Firmware da Estação: Núcleo de Medição e Controle — Plano de Implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Estação ESP32-S3 que mede temperatura (NTC) e pH (PH4502C) de forma exclusiva no tempo e controla o aquecedor (GPIO7) com PID e intertravamentos, com toda a lógica testada no PC.

**Architecture:** A lógica fica em C puro no componente `aquanow_core` (sem ESP-IDF), testado no computador com `cc`. Uma camada fina de hardware em `firmware/station/main` entrega GPIO, ADC e tempo à lógica por callbacks. Este plano não inclui rádio (Fase 2) nem gateway (Fase 3); só os modos de controle "desligado" e "setpoint fixo" são integrados aqui, porque os modos ΔT dependem do beacon.

**Tech Stack:** C11; ESP-IDF 5.4 (instalado em `~/esp/esp-idf`; rodar `. $IDF_PATH/export.sh` antes de `idf.py`); alvo `esp32s3`; `adc_oneshot` + calibração `esp_adc`; NVS; testes de host sem framework (padrão de `~/flow-ultra/tests/host`).

**Spec:** `docs/hardware.md` (pinos, regra de medição), `docs/arquitetura.md` (controle, pH), `docs/escopo.md` (experimento), `CLAUDE.md` (regras fixas). Roadmap geral: `docs/superpowers/plans/2026-11-27-roadmap.md`.

## Global Constraints

- ESP32-S3, ESP-IDF 5.x em C.
- Pinos fixos: pH GPIO2 (ADC1_CH1); NTC GPIO8 (ADC1_CH7); alimentação do NTC ("ESP V") GPIO19; aquecedor ("AQC") GPIO7; RS485 DIR/TX/RX GPIO9/10/11; UART0 GPIO43/44; BOOT GPIO0.
- pH e temperatura **nunca** ligados ao mesmo tempo; o pH lê até 32 amostras.
- NTC 10 kΩ, β 3950, referência 25 °C; leitura de 20 amostras com 5 ms entre elas (valores do Fish Finder, branch `totalmente-funcional`).
- ΔT de 0 a 6 °C em passos de 0,1 °C. Tmax padrão 35 °C. Sensor de temperatura válido de 0 a 50 °C.
- PID com antecipação (taxa de variação da referência e perda estimada proporcional ao ΔT), anti-windup, saída de 0 a 100 %, janela de 10 s, tempo mínimo ligado de 1 s, limite de potência configurável.
- Boot seguro: aquecedor desligado até a primeira leitura válida de temperatura.
- Contingência de referência: mais de 10 min sem referência mantém o último setpoint; mais de 6 h passa ao setpoint fixo de segurança.
- Aceite: o aquecedor desliga em menos de 2 s nos intertravamentos.
- Calibração: temperatura por sonda em 3 pontos (15, 25 e 35 °C), meta ≤ 0,05 °C entre sondas e ±0,1 °C absoluto; pH em 2 ou 3 pontos; aceite do pH da especificação: inclinação entre 92 % e 102 % do nominal e offset dentro de ±30 mV (a redefinir para o PH4502C na bancada).
- Bits de flags de telemetria (numeração da especificação): 1 aquecedor habilitado; 2 falha no sensor de temperatura; 3 falha no pH; 4 sobretemperatura; 6 sem temperatura de referência; 12 modo de contingência ativo.
- Identificadores em inglês com prefixo `aqn_`; comentários e logs em pt-BR.
- Testes de host: um executável por arquivo `test_*.c`, macros `CHECK` e `CHECK_NEAR`, compilados com `cc -std=c11 -Wall -Wextra -Werror`. Todo contador de tempo é `uint32_t` em milissegundos e todo intervalo é calculado por subtração sem sinal.

## Review Focus

- NTC aberto ou em curto (ADC em 0 ou 4095) com o aquecedor ligado: o aquecedor desliga no mesmo ciclo e a flag 2 sobe (Tasks 3, 8 e 10).
- Referência ausente ou atrasada: contingência nos limites exatos de 600 s e 21 600 s (Task 8).
- Configuração ausente ou corrompida na NVS: padrões seguros, com aquecedor desabilitado (Task 6).
- Contador de milissegundos dando a volta aos 49,7 dias, e as estações ficam meses ligadas: a medição e a janela de 10 s não podem travar nem inverter (Tasks 5 e 7).
- Reinício (queda, watchdog) com o aquecedor ligado: GPIO7 em nível baixo antes de qualquer outra inicialização e sem religar antes da primeira leitura válida (Tasks 8 e 10).

## Estrutura de arquivos

```
firmware/
  components/aquanow_core/        lógica pura, sem ESP-IDF
    CMakeLists.txt
    include/ aqn_board.h aqn_stats.h aqn_ntc.h aqn_ph.h aqn_meas.h
             aqn_cfg.h aqn_pid.h aqn_window.h aqn_safety.h
    src/     stats.c ntc.c ph.c meas.c cfg.c pid.c window.c safety.c
  tests/host/                     check.h run.sh test_*.c
  station/                        projeto ESP-IDF
    CMakeLists.txt version.txt sdkconfig.defaults sdkconfig.defaults.bench
    main/ main.c adc_shared.[ch] sensors_hw.[ch] heater_hw.[ch]
          cfg_store.[ch] control_task.[ch] Kconfig.projbuild CMakeLists.txt
docs/ensaios/                     resultados de bancada
```

---

### Task 1: Esqueleto, mapa de pinos e runner de testes no host

**Files:**
- Create: `firmware/components/aquanow_core/CMakeLists.txt`, `firmware/components/aquanow_core/include/aqn_board.h`
- Create: `firmware/tests/host/check.h`, `firmware/tests/host/run.sh`, `firmware/tests/host/test_board.c`
- Create: `firmware/station/CMakeLists.txt`, `firmware/station/version.txt`, `firmware/station/sdkconfig.defaults`, `firmware/station/main/CMakeLists.txt`, `firmware/station/main/main.c`

**Interfaces:**
- Produces: `aqn_board.h` com `AQN_PIN_PH_ADC` (2), `AQN_PIN_TEMP_ADC` (8), `AQN_PIN_TEMP_POWER` (19), `AQN_PIN_HEATER` (7), `AQN_PIN_RS485_DIR` (9), `AQN_PIN_RS485_TX` (10), `AQN_PIN_RS485_RX` (11), `AQN_PIN_UART0_TX` (43), `AQN_PIN_UART0_RX` (44), `AQN_PIN_BOOT` (0), `AQN_ADC1_CH_PH` (1), `AQN_ADC1_CH_TEMP` (7).
- Produces: `check.h` com `CHECK(cond)`, `CHECK_NEAR(a, b, tol)` e a variável `g_fail`; cada teste termina com `return g_fail != 0;`.
- Produces: `run.sh` que compila cada `test_*.c` com todos os `../../components/aquanow_core/src/*.c` (o glob vazio não pode quebrar), roda, imprime `PASS <nome>` ou `FALHA <nome>` (erro de compilação conta como falha) e sai com código 1 se algum falhar.

- [x] **Step 1: Write the failing test**

`firmware/tests/host/test_board.c` (inclui `aqn_board.h` e `check.h`):

```c
int main(void) {
    CHECK(AQN_PIN_PH_ADC == 2);      CHECK(AQN_PIN_TEMP_ADC == 8);
    CHECK(AQN_PIN_TEMP_POWER == 19); CHECK(AQN_PIN_HEATER == 7);
    CHECK(AQN_PIN_RS485_DIR == 9);   CHECK(AQN_PIN_RS485_TX == 10);
    CHECK(AQN_PIN_RS485_RX == 11);   CHECK(AQN_PIN_UART0_TX == 43);
    CHECK(AQN_PIN_UART0_RX == 44);   CHECK(AQN_PIN_BOOT == 0);
    CHECK(AQN_ADC1_CH_PH == AQN_PIN_PH_ADC - 1);     /* GPIO1..10 = ADC1_CH0..9 */
    CHECK(AQN_ADC1_CH_TEMP == AQN_PIN_TEMP_ADC - 1);
    return g_fail != 0;
}
```

- [x] **Step 2: Run test to verify it fails**

Run: `firmware/tests/host/run.sh`
Expected: `FALHA test_board` (erro de compilação: `aqn_board.h` não existe) e código de saída 1.

- [x] **Step 3: Implement `aqn_board.h`** com os `#define` acima e um comentário por pino citando o nome do sinal no esquemático ("PO pH", "ESP T", "ESP V", "AQC").

- [x] **Step 4: Run test to verify it passes**

Run: `firmware/tests/host/run.sh`
Expected: `PASS test_board`, código de saída 0.

- [x] **Step 5: Criar o esqueleto ESP-IDF da estação.**
  - `firmware/station/CMakeLists.txt`: copiar o bloco de versão de `~/flow-ultra/CMakeLists.txt:21-61` (`<semver>+g<sha7>[.dirty]` a partir de `version.txt`, limite de 31 caracteres), com `EXTRA_COMPONENT_DIRS` apontando para `../components` e `project(aquanow-station)`.
  - `version.txt`: `0.1.0`.
  - `sdkconfig.defaults`: `CONFIG_IDF_TARGET="esp32s3"`, `CONFIG_ESP_CONSOLE_UART_DEFAULT=y`, `CONFIG_FREERTOS_HZ=1000` (o intervalo de 5 ms entre amostras exige tick de 1 ms), `CONFIG_ESP_TASK_WDT_EN=y`, `CONFIG_ESP_TASK_WDT_PANIC=y`, `CONFIG_ESP_BROWNOUT_DET=y`. Tamanho de flash e partições ficam para a Fase 4.
  - `aquanow_core/CMakeLists.txt`: `SRCS` por `file(GLOB src/*.c)` (vazio nesta task, componente só de cabeçalho) e `INCLUDE_DIRS include`.
  - `main.c`: `app_main` que registra em log `AquaNow estação <versão>` usando `esp_app_get_description()->version`.

- [x] **Step 6: Build**

Run: `. $IDF_PATH/export.sh && cd firmware/station && idf.py set-target esp32s3 && idf.py build`
Expected: `Project build complete` e, no início do log, a linha de versão `0.1.0+g<sha7>` (com `.dirty` se houver alterações não commitadas).

- [x] **Step 7: Commit**

```bash
git add firmware
git commit -m "feat(firmware): esqueleto da estação, mapa de pinos e runner de testes no host"
```

---

### Task 2: Média robusta

**Files:**
- Create: `firmware/components/aquanow_core/include/aqn_stats.h`, `firmware/components/aquanow_core/src/stats.c`
- Test: `firmware/tests/host/test_stats.c`

**Interfaces:**
- Produces: `int aqn_stats_trimmed_mean(const float *v, int n, float *out);` Ignora `NaN`, descarta valores a mais de 2 desvios-padrão (populacional) da média (comparação estrita `>`), devolve a quantidade usada e grava a média em `*out` (`NAN` se nenhuma amostra válida).

- [x] **Step 1: Write the failing test**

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

- [x] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_stats` (símbolo indefinido).
- [x] **Step 3: Implement `aqn_stats_trimmed_mean` em `stats.c`**: duas passagens (média e desvio dos válidos; depois média dos que ficaram dentro de 2σ).
- [x] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_stats` e `PASS test_board`.
- [x] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_stats.c
git commit -m "feat(core): média robusta com descarte de valores a mais de 2 desvios"
```

---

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

- [x] **Step 1: Write the failing test**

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

- [x] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_ntc`.
- [x] **Step 3: Implement `aqn_ntc_cal_default`, `aqn_ntc_raw_to_celsius` e `aqn_ntc_fit_linear` em `ntc.c`.** Fonte da fórmula: `git -C ~/SmartSensorDesign/fish-finder-esp-idf show origin/totalmente-funcional:main/temperature_monitor.c`.
- [x] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_ntc` e os anteriores.
- [x] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_ntc.c
git commit -m "feat(core): conversão do NTC (fórmula do Fish Finder) e calibração linear por sonda"
```

---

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

- [x] **Step 1: Write the failing test**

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

- [x] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_ph`.
- [x] **Step 3: Implement as três funções em `ph.c`.**
- [x] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_ph` e os anteriores.
- [x] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_ph.c
git commit -m "feat(core): conversão do pH em volts com compensação de temperatura e critério de aceite"
```

---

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

- [x] **Step 1: Write the failing test** — harness com hardware falso (`fake_t`: nível de `power`, `now`, instantes `t_off`/`t_on` da última troca, contadores de leituras por estado de `power`, menor tempo decorrido desde a troca em cada leitura, flag `temp_adc_fails`, nível de `power` no primeiro evento). `read_ph_raw` devolve 1800, `read_temp_raw` devolve 1818,4. Laço `for (t = t0; ...; t++) { fake.now = t; out = aqn_meas_step(&m, t); }` com passos de 1 ms.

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

- [x] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_meas`.
- [x] **Step 3: Implement `aqn_meas_cfg_default`, `aqn_meas_init`, `aqn_meas_step`, `aqn_meas_abort` em `meas.c`**, usando as amostras num buffer fixo de `float[32]` dentro de `aqn_meas_t` e `aqn_stats_trimmed_mean` para a média; todo intervalo por subtração sem sinal.
- [x] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_meas` e os anteriores.
- [x] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_meas.c
git commit -m "feat(core): máquina de estados de medição exclusiva entre pH e temperatura"
```

---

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

- [x] **Step 1: Write the failing test**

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

- [x] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_cfg`.
- [x] **Step 3: Implement as funções de `aqn_cfg.h` em `cfg.c`.** O CRC-32 é o mesmo algoritmo de `flow_crc32_ieee` em `~/flow-ultra/main/flow_packet.h:98-112` (polinômio refletido 0xEDB88320, inicial 0xFFFFFFFF, complemento no final).
- [x] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_cfg` e os anteriores.
- [x] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_cfg.c
git commit -m "feat(core): configuração com CRC, padrões seguros e validação do ΔT"
```

---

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

- [x] **Step 1: Write the failing tests**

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

- [x] **Step 2: Run tests to verify they fail** — `firmware/tests/host/run.sh`; Expected: `FALHA test_pid` e `FALHA test_window`.
- [x] **Step 3: Implement `aqn_pid_init`, `aqn_pid_reset`, `aqn_pid_step` em `pid.c` e `aqn_window_on_ms`, `aqn_window_init`, `aqn_window_set_on`, `aqn_window_level` em `window.c`.** Para a integral, integrar `ki·e·dt` e travar em `[0, duty_max]` (integração condicional).
- [x] **Step 4: Run tests to verify they pass** — `firmware/tests/host/run.sh`; Expected: `PASS test_pid` e `PASS test_window`, com os anteriores.
- [x] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_pid.c firmware/tests/host/test_window.c
git commit -m "feat(core): PID com antecipação e janela de 10 s com tempo mínimo ligado"
```

---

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

- [x] **Step 1: Write the failing test**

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

- [x] **Step 2: Run test to verify it fails** — `firmware/tests/host/run.sh`; Expected: `FALHA test_safety`.
- [x] **Step 3: Implement as funções de `aqn_safety.h` em `safety.c`.**
- [x] **Step 4: Run test to verify it passes** — `firmware/tests/host/run.sh`; Expected: `PASS test_safety` e os anteriores (9 testes `PASS`: board, stats, ntc, ph, meas, cfg, pid, window, safety).
- [x] **Step 5: Commit**

```bash
git add firmware/components/aquanow_core firmware/tests/host/test_safety.c
git commit -m "feat(core): intertravamentos, boot seguro e contingência da referência"
```

---

### Task 9: Camada de hardware ESP-IDF

**Files:**
- Create: `firmware/station/main/adc_shared.c`, `adc_shared.h`, `sensors_hw.c`, `sensors_hw.h`, `heater_hw.c`, `heater_hw.h`, `cfg_store.c`, `cfg_store.h`
- Modify: `firmware/station/main/CMakeLists.txt` (REQUIRES `aquanow_core`, `esp_adc`, `driver`, `nvs_flash`, `esp_timer`)

**Interfaces:**
- Consumes: `aqn_board.h` (Task 1), `aqn_meas_hw_t` (Task 5), `aqn_cfg_t`, `aqn_cfg_load_or_default`, `aqn_cfg_encode` (Task 6).
- Produces:
  ```c
  /* adc_shared.h: o adc_oneshot permite um handle por unidade, e pH e NTC estão no ADC1 */
  esp_err_t adc_shared_acquire_unit(adc_unit_t unit, adc_oneshot_unit_handle_t *out);
  /* sensors_hw.h */
  esp_err_t            sensors_hw_init(void);      /* GPIO19 como saída em nível baixo; ADC1 CH1 e CH7, 12 bits, 12 dB */
  const aqn_meas_hw_t *sensors_hw_meas(void);
  bool                 sensors_hw_ph_volts(float counts, float *volts);  /* false sem calibração de fábrica do ADC */
  /* heater_hw.h */
  void heater_hw_init_safe(void);                  /* GPIO7 saída em nível baixo: PRIMEIRA ação de app_main */
  void heater_hw_set(bool on);
  /* cfg_store.h */
  esp_err_t cfg_store_load(aqn_cfg_t *out);        /* NVS, blob "aqn_cfg"; decodifica ou usa padrões seguros */
  esp_err_t cfg_store_save(const aqn_cfg_t *in);
  ```

- [x] **Step 1: Implement `adc_shared`** adaptando `git -C ~/SmartSensorDesign/fish-finder-esp-idf show origin/totalmente-funcional:main/adc_shared.c` (um handle por unidade, criado na primeira chamada; só chamar durante a inicialização, antes das tarefas).
- [x] **Step 2: Implement `sensors_hw`.** Uma amostra por chamada de `read_ph_raw` e `read_temp_raw` (contagem bruta 0–4095); `temp_power` aciona o GPIO19; `sensors_hw_ph_volts` usa a calibração `curve fitting` da IDF para ADC1 a 12 dB e devolve falso se a eFuse não trouxer calibração (a estação então marca falha de pH, flag 3). Contagens brutas no NTC, como no Fish Finder.
- [x] **Step 3: Implement `heater_hw` e `cfg_store`.** `heater_hw_init_safe` configura o GPIO7 como saída já em nível baixo; `cfg_store_load` usa `aqn_cfg_load_or_default` e nunca devolve erro por blob corrompido (devolve os padrões).
- [x] **Step 4: Build**

Run: `. $IDF_PATH/export.sh && cd firmware/station && idf.py build`
Expected: `Project build complete`, sem avisos novos nos arquivos de `main/`.

- [ ] **Step 5: Verificação em bancada (placa ligada, NTC e módulo de pH conectados).** Gravar uma versão de teste que chama `sensors_hw_init`, depois `aqn_meas_step` em laço e registra cada evento. Conferir:
  - O log mostra eventos `PH` (32 amostras) e `TEMP` (20 amostras) alternados.
  - Com analisador lógico ou osciloscópio, o GPIO19 fica em nível baixo durante as amostras de pH e em nível alto durante as de temperatura.
  - Com o NTC em água a uma temperatura conhecida, `aqn_ntc_raw_to_celsius` indica essa temperatura com erro de até 1 °C (antes da calibração por sonda).
  - Aquecendo o NTC com a mão, a contagem **diminui** (confirma a topologia assumida na Task 3; se aumentar, parar e abrir a pendência de topologia do roadmap).
- [x] **Step 6: Commit**

```bash
git add firmware/station
git commit -m "feat(station): camada de hardware com ADC compartilhado, sensores, aquecedor e NVS"
```

---

### Task 10: Tarefa de controle e integração em `app_main`

**Files:**
- Create: `firmware/station/main/control_task.c`, `control_task.h`, `Kconfig.projbuild`, `firmware/station/sdkconfig.defaults.bench`
- Modify: `firmware/station/main/main.c`, `firmware/station/main/CMakeLists.txt`

**Interfaces:**
- Consumes: Tasks 2–9.
- Produces:
  ```c
  typedef struct {
      float temp_c; bool temp_valid; float ph; bool ph_valid;
      float setpoint_c; float duty; bool heater_on; uint32_t flags;
  } aqn_state_t;
  void control_task_start(const aqn_cfg_t *cfg);   /* cria a tarefa; passo de 1 ms; janela de 10 s */
  aqn_state_t control_task_get_state(void);
  ```
- `Kconfig.projbuild`: `AQN_BENCH_MODE` (bool), `AQN_BENCH_SETPOINT_X10` (int), `AQN_BENCH_TMAX_X10` (int). Com `AQN_BENCH_MODE`, a configuração vem do Kconfig (modo `AQN_MODE_FIXED`, aquecedor habilitado) em vez da NVS, para o ensaio ser determinístico. `sdkconfig.defaults.bench` liga o modo bancada.
- Ordem de `app_main`: `heater_hw_init_safe()` **antes de tudo**, depois NVS, `cfg_store_load`, `sensors_hw_init`, `control_task_start`.
- A tarefa de controle chama `aqn_meas_step` a cada 1 ms. No evento `TEMP`: converte com `aqn_ntc_raw_to_celsius`, atualiza `had_valid_reading` na primeira leitura válida. No evento `PH`: converte contagens em volts e em pH com a temperatura mais recente; se o evento for inválido ou `sensors_hw_ph_volts` falhar, `ph_valid = false` e a flag `AQN_FLAG_PH_SENSOR` sobe (o aquecedor não depende do pH). A cada início de janela de 10 s: seleciona o setpoint (nesta fase só `OFF` e `FIXED`; `FIXED` usa `fixed_setpoint_x10`), roda o PID com `ref_rate = 0` e `delta_t = 0`, converte em tempo ligado com `aqn_window_on_ms` (janela 10 000 ms, mínimo 1000 ms). A cada passo de 1 ms: `aqn_safety_eval` e `aqn_window_level` decidem `heater_hw_set`, e nenhuma condição de `aqn_safety_eval` pode ser atrasada para a próxima janela.

- [x] **Step 1: Implement `control_task` e o `app_main` na ordem acima**, com um log por ciclo de pH/temperatura (`T=..., pH=..., sp=..., duty=..., flags=0x...`).
- [x] **Step 2: Build**

Run: `. $IDF_PATH/export.sh && cd firmware/station && idf.py build` e, para a bancada, `idf.py -B build-bench -D SDKCONFIG=build-bench/sdkconfig -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.defaults.bench" build` (o `SDKCONFIG_DEFAULTS` só vale quando ainda não existe um `sdkconfig`, por isso o diretório e o `sdkconfig` separados).
Expected: os dois compilam (`Project build complete`) e `CONFIG_AQN_BENCH_MODE=y` aparece só em `build-bench/sdkconfig`.

> **Acréscimo feito na execução:** `aqn_temp_is_fresh` e `AQN_TEMP_MAX_AGE_MS` (5000 ms) em `aqn_safety`, com testes. Uma leitura de temperatura mais velha que 5 s (medição travada) conta como inválida e desliga o aquecedor; sem isso a última temperatura manteria o aquecedor ligado.
>
> **Acréscimos da revisão final** (detalhes no ledger da execução):
> - `aqn_meas` invalida a fase com **qualquer** amostra no trilho do ADC (`<= 0` ou `>= 4095`), no pH e na temperatura, e na temperatura também com espalhamento (`max − min`) acima de `AQN_MEAS_MAX_TEMP_SPREAD_COUNTS` (100, provisório). A média robusta de 2σ sozinha deixava um contato intermitente no NTC virar uma temperatura falsa "válida". A saída expõe `min_counts`, `max_counts` e `rail_samples`.
> - A lógica da tarefa de controle foi extraída para `aqn_ctrl` (núcleo, testada em `test_ctrl`); `control_task.c` ficou uma cola fina.
> - A tarefa de controle se inscreve no watchdog de tarefas (`esp_task_wdt_add` e `esp_task_wdt_reset`).

- [ ] **Step 3: Verificação em bancada com o aquecedor trocado por LED ou carga fictícia no AO3400** (nunca com o aquecedor real nem com 220 V). Criar a bancada com setpoint 2 °C acima da água. Conferir:
  - Boot: com o NTC desconectado, GPIO7 permanece em nível baixo desde o reset (multímetro) e o log mostra `TEMP_SENSOR` (flag 2).
  - Com o NTC conectado, o aquecedor só liga depois da primeira leitura válida e o duty de cada janela de 10 s aparece no log.
  - Sobretemperatura: reduzir `AQN_BENCH_TMAX_X10` para abaixo da temperatura da água e regravar; o GPIO7 vai a nível baixo em menos de 2 s a partir da leitura e a flag 4 aparece.
  - NTC desconectado durante a operação (aquecedor ligado): GPIO7 vai a nível baixo em menos de 2 s e a flag 2 aparece.
  - Reinício forçado (botão EN) com o aquecedor ligado: GPIO7 em nível baixo logo após o reset e sem religar antes da primeira leitura válida.
  - NTC com mau contato (soltar e reconectar o conector várias vezes, ou encostar e afastar o fio) com o aquecedor ligado: o log mostra `rail=` diferente de zero, a leitura sai `INVALIDA`, o GPIO7 vai a nível baixo em menos de 2 s e a flag 2 aparece; o aquecedor não volta a ligar enquanto o contato falhar.
  - Tarefa de controle travada (acrescentar temporariamente um laço infinito dentro de `control_loop`): o watchdog de tarefas reinicia a estação em cerca de 5 s e o GPIO7 volta ao nível baixo do reset.
- [x] **Step 4: Commit**

```bash
git add firmware/station
git commit -m "feat(station): tarefa de controle com PID, intertravamentos e modo de bancada"
```

---

### Task 11: Ensaio de bancada da estação e registro

**Files:**
- Create: `docs/ensaios/AAAA-MM-DD-estacao-bancada.md`
- Modify: `firmware/components/aquanow_core/src/meas.c` (valores de `aqn_meas_cfg_default`), `firmware/tests/host/test_meas.c` (assert dos valores padrão), `docs/pendencias.md`

**Interfaces:**
- Consumes: estação da Task 10 e as funções de calibração das Tasks 3 e 4.

- [ ] **Step 1: Calibrar as sondas de temperatura.** Com todas as sondas disponíveis no mesmo banho e um termômetro de referência, registrar a contagem média de cada estação a 15, 25 e 35 °C. Para cada estação, `aqn_ntc_fit_linear` gera `gain` e `offset_c`. Gravar na NVS por `cfg_store_save` e registrar no ensaio. Registrar também o espalhamento típico (`max_counts − min_counts` no log) das 20 amostras com o NTC parado e ajustar `AQN_MEAS_MAX_TEMP_SPREAD_COUNTS` (hoje 100, provisório) para cerca de 3 vezes esse valor.
- [ ] **Step 2: Verificar a meta.** Repetir a medição com a calibração aplicada. Passa se a diferença entre sondas for ≤ 0,05 °C e o erro absoluto ≤ 0,1 °C. Se não passar, **não alterar a meta**: registrar os números e abrir uma decisão em `docs/pendencias.md` (por exemplo, calibração com mais pontos, ADC externo ou troca do sensor) para o responsável decidir.
- [ ] **Step 3: Calibrar o pH e fixar os nominais.** Tampões 7 e 4 (e 10 se for 3 pontos) com `aqn_ph_cal_fit`; registrar `v7` e `slope_v_ph` de cada módulo e definir `nominal_slope_v_ph`, `nominal_v7` e `v7_tol_v` de `aqn_ph_cal_accept`. Registrar também a faixa de tensão do PO e confirmar que não passa de 3,3 V na faixa de pH do experimento.
- [ ] **Step 4: Medir os tempos de assentamento.** Com o eletrodo no tampão, gravar contagens de pH em função do tempo depois que o GPIO19 vai a nível baixo (e a temperatura depois que vai a nível alto). Definir `ph_settle_ms` e `temp_settle_ms` como o tempo em que a leitura entra e permanece a 1 contagem do valor final, com folga de 50 %.
- [ ] **Step 5: Aplicar os valores medidos.** Atualizar `aqn_meas_cfg_default` com os tempos medidos, ajustar o teste de padrões em `test_meas.c` (`ph_samples == 32`, `temp_samples == 20` e os novos tempos), rodar `firmware/tests/host/run.sh` (Expected: todos `PASS`).
- [ ] **Step 6: Commit**

```bash
git add docs/ensaios docs/pendencias.md firmware
git commit -m "feat(station): calibração e tempos de assentamento medidos em bancada"
```
