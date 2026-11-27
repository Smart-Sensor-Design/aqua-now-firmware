#pragma once

#include "aqn_cfg.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Lê a configuração da NVS (blob "aqn_cfg" no namespace "aquanow"). Ausente,
 * corrompida ou de outra versão: devolve os padrões seguros (aquecedor
 * desabilitado) e ESP_OK. Exige nvs_flash_init() antes. */
esp_err_t cfg_store_load(aqn_cfg_t *out);

esp_err_t cfg_store_save(const aqn_cfg_t *in);

#ifdef __cplusplus
}
#endif
