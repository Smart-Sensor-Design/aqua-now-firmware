### Task 1: Esqueleto, mapa de pinos e runner de testes no host

**Files:**
- Create: `firmware/components/aquanow_core/CMakeLists.txt`, `firmware/components/aquanow_core/include/aqn_board.h`
- Create: `firmware/tests/host/check.h`, `firmware/tests/host/run.sh`, `firmware/tests/host/test_board.c`
- Create: `firmware/station/CMakeLists.txt`, `firmware/station/version.txt`, `firmware/station/sdkconfig.defaults`, `firmware/station/main/CMakeLists.txt`, `firmware/station/main/main.c`

**Interfaces:**
- Produces: `aqn_board.h` com `AQN_PIN_PH_ADC` (2), `AQN_PIN_TEMP_ADC` (8), `AQN_PIN_TEMP_POWER` (19), `AQN_PIN_HEATER` (7), `AQN_PIN_RS485_DIR` (9), `AQN_PIN_RS485_TX` (10), `AQN_PIN_RS485_RX` (11), `AQN_PIN_UART0_TX` (43), `AQN_PIN_UART0_RX` (44), `AQN_PIN_BOOT` (0), `AQN_ADC1_CH_PH` (1), `AQN_ADC1_CH_TEMP` (7).
- Produces: `check.h` com `CHECK(cond)`, `CHECK_NEAR(a, b, tol)` e a variável `g_fail`; cada teste termina com `return g_fail != 0;`.
- Produces: `run.sh` que compila cada `test_*.c` com todos os `../../components/aquanow_core/src/*.c` (o glob vazio não pode quebrar), roda, imprime `PASS <nome>` ou `FALHA <nome>` (erro de compilação conta como falha) e sai com código 1 se algum falhar.

- [ ] **Step 1: Write the failing test**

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

- [ ] **Step 2: Run test to verify it fails**

Run: `firmware/tests/host/run.sh`
Expected: `FALHA test_board` (erro de compilação: `aqn_board.h` não existe) e código de saída 1.

- [ ] **Step 3: Implement `aqn_board.h`** com os `#define` acima e um comentário por pino citando o nome do sinal no esquemático ("PO pH", "ESP T", "ESP V", "AQC").

- [ ] **Step 4: Run test to verify it passes**

Run: `firmware/tests/host/run.sh`
Expected: `PASS test_board`, código de saída 0.

- [ ] **Step 5: Criar o esqueleto ESP-IDF da estação.**
  - `firmware/station/CMakeLists.txt`: copiar o bloco de versão de `~/flow-ultra/CMakeLists.txt:21-61` (`<semver>+g<sha7>[.dirty]` a partir de `version.txt`, limite de 31 caracteres), com `EXTRA_COMPONENT_DIRS` apontando para `../components` e `project(aquanow-station)`.
  - `version.txt`: `0.1.0`.
  - `sdkconfig.defaults`: `CONFIG_IDF_TARGET="esp32s3"`, `CONFIG_ESP_CONSOLE_UART_DEFAULT=y`, `CONFIG_FREERTOS_HZ=1000` (o intervalo de 5 ms entre amostras exige tick de 1 ms), `CONFIG_ESP_TASK_WDT_EN=y`, `CONFIG_ESP_TASK_WDT_PANIC=y`, `CONFIG_ESP_BROWNOUT_DET=y`. Tamanho de flash e partições ficam para a Fase 4.
  - `aquanow_core/CMakeLists.txt`: `SRCS` por `file(GLOB src/*.c)` (vazio nesta task, componente só de cabeçalho) e `INCLUDE_DIRS include`.
  - `main.c`: `app_main` que registra em log `AquaNow estação <versão>` usando `esp_app_get_description()->version`.

- [ ] **Step 6: Build**

Run: `. $IDF_PATH/export.sh && cd firmware/station && idf.py set-target esp32s3 && idf.py build`
Expected: `Project build complete` e, no início do log, a linha de versão `0.1.0+g<sha7>` (com `.dirty` se houver alterações não commitadas).

- [ ] **Step 7: Commit**

```bash
git add firmware
git commit -m "feat(firmware): esqueleto da estação, mapa de pinos e runner de testes no host"
```

---

