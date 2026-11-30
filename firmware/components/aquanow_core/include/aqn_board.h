#pragma once
/* Mapa de pinos fixo da estação (ESP32-S3), do esquemático
 * docs/referencias/esquematico-esp32s3.pdf (folha /Sensores/ESP32-S3/).
 * Estes pinos não mudam: o firmware se adapta a eles. Ver docs/hardware.md. */

/* Entradas analógicas: todas em ADC1 (GPIO1..10 = ADC1_CH0..CH9), que funciona
 * com ESP-NOW ligado. */
#define AQN_PIN_PH_ADC       2   /* "PO pH": saída analógica do PH4502C */
#define AQN_PIN_TEMP_ADC     8   /* "ESP T+": nó R11 (10 kΩ do GPIO19) + NTC ao GND */
#define AQN_PIN_TEMP_REF_ADC 3   /* "ESP T−": Vcc/2 do R12/R13, mede o Vcc do GPIO19 (modificação de 30/11/2026) */
#define AQN_ADC1_CH_PH       1   /* canal ADC1 do GPIO2 */
#define AQN_ADC1_CH_TEMP     7   /* canal ADC1 do GPIO8 */
#define AQN_ADC1_CH_TEMP_REF 2   /* canal ADC1 do GPIO3 */

/* Saídas */
#define AQN_PIN_TEMP_POWER  19   /* "ESP V": 3,3 V que alimenta o NTC (também é o D- da USB do S3) */
#define AQN_PIN_HEATER       7   /* "AQC": gate do AO3400 que liga o aquecedor */

/* RS485 reservado para o sensor de OD (não implementado) */
#define AQN_PIN_RS485_DIR    9
#define AQN_PIN_RS485_TX    10
#define AQN_PIN_RS485_RX    11

/* Console e boot */
#define AQN_PIN_UART0_TX    43   /* TXD0 */
#define AQN_PIN_UART0_RX    44   /* RXD0 */
#define AQN_PIN_BOOT         0
