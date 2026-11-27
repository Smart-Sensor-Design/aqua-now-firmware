# Esboço de implementação (zip)

Arquivo: `~/Downloads/aquanow_implementacao.zip` (265 arquivos, datado de 17/11/2026). **Não foi copiado para este repositório.** Pode e deve ser alterado: foi escrito para o hardware antigo (PT1000/MAX31865, ADS1115, SHT40, TC de corrente, boia, SSR).

Análise feita só por leitura (nada foi compilado nem rodado). Os READMEs do esboço afirmam: app com build ok e 8 testes, back-end com 17 testes, firmware com 103 verificações (foram contadas 76 linhas `CHECK(` no teste do firmware, então o número não bate), compilado com ESP-IDF 5.3.2, sem teste em hardware. Os caminhos abaixo são relativos à raiz `aquanow/` do zip.

## Stack

Firmware em C com ESP-IDF 5.2+ (CMake, `idf.py`), não Arduino. Back-end FastAPI + TimescaleDB + Mosquitto em Docker Compose. App React + Capacitor. Pastas: `app/`, `backend/`, `firmware/` (station, gateway, components, test, tools) e `hardware/`.

## Reaproveitável

- Protocolo, frame, criptografia e log em anel: `firmware/components/aquanow_common` e `aquanow_crypto`.
- PID, janela de 10 s, mediana de 5, média robusta e filtro de referência: `control.c`, `heater.c`, `sensors.c`.
- Conta do pH (Nernst), calibração e vencimento: `ph.c` (coeficientes do PH4502C a confirmar).
- Todo o gateway (W5500, DS3231, microSD, MQTT, ESP-NOW): `firmware/gateway`.
- Configuração/NVS (PID, Tmax, calibração). `t_gain` e `t_offset` viram a calibração do NTC.

## Conflita com o hardware novo

- `firmware/station/main/board.h`: pinos antigos (VIN_SENSE 1, TC_SENSE 2, SPI 10–14, I²C 17/18, SSR 38, MAINS_OK 39, boia 40, RS485 15/16/21).
- `drivers.c`: PT1000/MAX31865, ADS1115, SHT40, tensão de bateria, corrente RMS do aquecedor; canais ADC fixos em 0 e 1 (os novos são GPIO2 e GPIO8).
- `sensors.c`: lê pH e temperatura de forma concorrente. Precisa virar medição exclusiva.
- `heater.c` e `control.c`: intertravamentos de corrente, boia e rede elétrica.
- `sdkconfig.defaults` (estação e gateway): console em USB serial/JTAG; o novo é UART0 (GPIO43/44).
- Protocolo v1: campos `temp_internal`, `hum_internal`, `vin_mv`, `heater_ma`, flags de umidade, corrente e rede, e eventos de rede e corrente. `reserved[4]` pode virar OD. Isso se propaga ao gateway (`gw_espnow.c`, `gw.h`, `gw_main.c`), ao back-end (`ingest.py`, `models.py`, `alarms.py`, `queries.py`, `flags.py`, `routers/dados.py`, `routers/admin.py`, `tools/simulador_gateway.py`) e ao app (`api/types.ts`, `api/mock.ts`, `pages/Saude.tsx`, `pages/Tanque.tsx`, `lib/flags.ts`, `lib/format.ts`).
- `firmware/test/test_main.c`: testes de corrente e rede a remover. `firmware/tools/gerar_nvs.py` e `mapa_tanques_exemplo.csv`: coluna `boia`.
- `hardware/`: gerador de netlist, BOM, ligações e README descrevem a revisão A antiga. Obsoleto; regenerar a partir do esquemático novo.
- O app inclui empacotamento Capacitor/Android; o contrato só exige painel web.
