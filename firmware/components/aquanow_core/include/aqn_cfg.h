#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "aqn_ntc.h"
#include "aqn_ph.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Configuração persistente da estação (vai para a NVS como um blob).
 *
 * Princípio: configuração ausente, corrompida ou de outra versão NUNCA vira um
 * valor lido às cegas. Cai nos padrões seguros, com o aquecedor DESABILITADO. */

#define AQN_CFG_VERSION 2   /* 2: calibração do NTC por tensão (vcc_v, R11 = 10 kΩ), 30/11/2026 */

typedef enum { AQN_TYPE_M = 0, AQN_TYPE_C = 1 } aqn_station_type_t;

typedef enum {
    AQN_MODE_OFF = 0,
    AQN_MODE_FIXED = 1,
    AQN_MODE_DELTA_NATURAL = 2,
    AQN_MODE_DELTA_PAIR = 3,
} aqn_ctrl_mode_t;

typedef struct {
    uint8_t tank_id;               /* 1..42; 0 = não configurado */
    uint8_t type;                  /* aqn_station_type_t; padrão M */
    uint8_t mode;                  /* aqn_ctrl_mode_t; padrão OFF */
    uint8_t heater_enabled;        /* padrão 0 */
    int16_t delta_t_x10;           /* 0..60 (décimos de °C); padrão 30 */
    int16_t fixed_setpoint_x10;    /* padrão 250 */
    int16_t safe_setpoint_x10;     /* contingência > 6 h sem referência; padrão 200 (a definir com o Nupélia) */
    int16_t tmax_x10;              /* padrão 350 */
    float   pid_kp, pid_ki, pid_kd;/* provisórios (0.5, 0.01, 0.0) até o ensaio em degrau */
    aqn_ntc_cal_t ntc;
    aqn_ph_cal_t ph;
} aqn_cfg_t;

#define AQN_CFG_BLOB_MAX 128

typedef enum {
    AQN_CFG_OK = 0,
    AQN_CFG_ERR_SIZE,
    AQN_CFG_ERR_CRC,
    AQN_CFG_ERR_VERSION,   /* versão desconhecida ou formato que não é este */
} aqn_cfg_err_t;

/* CRC-32 IEEE (polinômio refletido 0xEDB88320, inicial e final 0xFFFFFFFF), o
 * mesmo de flow_crc32_ieee do Flow Ultra. "123456789" dá 0xCBF43926. */
uint32_t aqn_crc32(const void *data, size_t len);

aqn_cfg_t aqn_cfg_default(void);

/* Blob: 4 bytes de cabeçalho (magic 0xA5C0 em little-endian, versão, reservado),
 * a estrutura, e o CRC-32 de tudo o que vem antes, em 4 bytes little-endian.
 * Devolve o tamanho, ou 0 se cap não comporta. */
size_t aqn_cfg_encode(const aqn_cfg_t *c, uint8_t *buf, size_t cap);

aqn_cfg_err_t aqn_cfg_decode(const uint8_t *buf, size_t len, aqn_cfg_t *out);

/* Decodifica ou, em qualquer erro (inclusive buf == NULL), grava os padrões em
 * *out. Devolve true só se carregou um blob íntegro. */
bool aqn_cfg_load_or_default(const uint8_t *buf, size_t len, aqn_cfg_t *out);

/* ΔT de 0 a 6 °C, só em múltiplos de 0,1 °C. Em caso de rejeição não altera c. */
bool aqn_cfg_set_delta_t(aqn_cfg_t *c, float delta_c);

#ifdef __cplusplus
}
#endif
