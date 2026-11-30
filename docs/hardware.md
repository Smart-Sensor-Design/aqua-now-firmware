# Hardware da estação

Fonte: esquemático `docs/referencias/esquematico-esp32s3.pdf` (KiCad 10, folha `/Sensores/ESP32-S3/`, Id 4/8, módulo ESP32-S3-WROOM-1) e decisões do responsável. **Esta é a fonte mais autorizada do projeto.** O esquemático tem 8 folhas e só esta foi recebida.

## Mapa de pinos (fixo)

| Sinal | GPIO | Função |
|---|---|---|
| PO pH | 2 | Leitura analógica (ADC1_CH1) do módulo PH4502C |
| ESP T+ | 8 | Leitura analógica (ADC1_CH7) do NTC 10k: divisor R11 10 kΩ (do GPIO19) + NTC ao GND (folha 6 modificada em 30/11/2026) |
| ESP T− | 3 | Leitura analógica (ADC1_CH2) do Vcc/2 do R12/R13: o firmware mede o Vcc do GPIO19 = 2·V(T−) (modificação de 30/11/2026) |
| ESP V | 19 | Saída 3,3 V que alimenta o sensor de temperatura (é o pino USB D− do S3) |
| AQC | 7 | Saída 3,3 V para o gate do AO3400, que liga/desliga o aquecedor |
| RS485 DIR / TX / RX | 9 / 10 / 11 | Reservado para o sensor de OD (mesmo MAX da placa dos Hidrômetros). Não implementar ainda |
| BOOT | 0 | Botão de boot |
| UART0 TX / RX | 43 / 44 | Console e gravação (TXD0 / RXD0) |
| EN | n/a | Reset: pull-up 10 kΩ, capacitores 1 µF e 100 nF, chave SW1 |

- Os demais GPIOs estão sem conexão nesta folha. Os pinos de strapping 3, 45 e 46 não são usados.
- Os três pinos analógicos estão em ADC1, que funciona com ESP-NOW/Wi-Fi ligado.
- Alimentação do módulo: 3,3 V com 22 µF e 100 nF de desacoplamento.

## Sensores e atuador

- **pH:** módulo PH4502C, saída analógica em GPIO2. Sem isolação galvânica.
- **Temperatura:** NTC 10k 3950 (Beta), o mesmo sensor do projeto Fish Finder. Alimentado por GPIO19 e lido em GPIO8. Desde a modificação de 30/11/2026 o GPIO8 lê o divisor R11 (10 kΩ) + NTC; R12/R13 formam o Vcc/2 do "ESP T−", lido no GPIO3.
- **Aquecedor:** GPIO7 aciona o AO3400, que liga o aquecedor (on/off direto).
- **OD:** fora do escopo por enquanto.

## Regra de medição (crítica)

pH e temperatura **nunca** ficam ligados ao mesmo tempo. A água aterra os dois, e a temperatura interfere na leitura do pH.

Ciclo: o pH lê até 32 amostras e desliga; liga a temperatura e lê; desliga; repete.

Consequência: o firmware precisa de uma máquina de estados exclusiva de medição (pH ↔ temperatura). A tarefa de sensores da especificação inicial (temperatura a cada 1 s e pH a cada 2 s, em paralelo) não serve como estava.

**Como o firmware implementa a exclusão** (leitura da nota do responsável; só o GPIO19 é alimentação chaveável no esquemático): o PH4502C fica sempre alimentado e só o NTC é chaveado, pelo GPIO19 (ESP V). Ciclo:

1. GPIO19 em nível baixo (NTC sem tensão) → espera de assentamento → pH: até 32 amostras no GPIO2.
2. GPIO19 em nível alto → espera de assentamento → temperatura: amostras no GPIO8.
3. GPIO19 em nível baixo de novo e repete.

O pH é lido enquanto o NTC está sem tensão, porque a corrente do NTC passa pela água e desloca a leitura do eletrodo. Os tempos de assentamento depois de cada troca precisam ser medidos em bancada.

## O que mudou frente à especificação inicial

| Item | Especificação inicial | Agora |
|---|---|---|
| pH | LMP91200 + ADS1115 + ISO1540 (isolado) | PH4502C analógico em GPIO2 |
| Temperatura | PT1000 + MAX31865 (SPI) | NTC 10k Beta, ponte Wheatstone, ADC |
| Aquecedor | MOSFET → SSR 25 A, TC de corrente, boia | GPIO7 → AO3400 |
| Medição de pH e T | Concorrente | Exclusiva no tempo |
| Pinos | Tabela própria (SPI, I²C, VIN_SENSE etc.) | Mapa acima. A tabela antiga não vale |
| Antena | WROOM-1U (U.FL externa) | Esquemático diz WROOM-1 (antena PCB) |

Não aparecem nesta folha (podem estar em outras): SPI/MAX31865, I²C (SHT40, ADS1115), VIN_SENSE, TC de corrente, boia, MAINS_OK (PC817) e LED WS2812. Os intertravamentos da especificação que dependiam desses sinais (corrente, boia, falta de rede) ficam sem hardware até confirmar.

## Implicação de precisão

A meta da especificação era ≤0,05 °C entre sondas e ±0,2 °C no controle, pensada para PT1000. Com NTC lido no ADC do ESP32, isso depende de calibração por sensor (3 pontos em banho comum) e sobreamostragem. Validar com ensaio antes de prometer o ±0,2 °C.

## Pontos em aberto de hardware

1. ~~Como o módulo PH4502C é desligado?~~ Resolvido pela nota do responsável: ele fica sempre alimentado e só o NTC é chaveado (GPIO19). Falta medir os tempos de assentamento em bancada.
2. GPIO19 é o pino USB D− do S3. Como saída, a USB nativa deixa de funcionar e a gravação/console ficam só pela UART0. Confirmar no firmware.
3. O que está nas outras 7 folhas do esquemático (alimentação, nobreak, aquecedor, conectores)?
4. WROOM-1 ou WROOM-1U (antena)?
