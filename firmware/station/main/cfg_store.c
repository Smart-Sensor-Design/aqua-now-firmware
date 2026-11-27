#include "cfg_store.h"

#include "nvs.h"

#define CFG_NAMESPACE "aquanow"
#define CFG_KEY       "aqn_cfg"

esp_err_t cfg_store_load(aqn_cfg_t *out)
{
    uint8_t buf[AQN_CFG_BLOB_MAX];
    size_t len = sizeof buf;
    nvs_handle_t h;

    esp_err_t err = nvs_open(CFG_NAMESPACE, NVS_READONLY, &h);
    if (err == ESP_OK) {
        err = nvs_get_blob(h, CFG_KEY, buf, &len);
        nvs_close(h);
    }
    /* Qualquer erro (namespace ou chave ausente, blob maior que o buffer) vira
     * "sem blob": aqn_cfg_load_or_default devolve os padrões seguros. */
    aqn_cfg_load_or_default(err == ESP_OK ? buf : NULL, err == ESP_OK ? len : 0, out);
    return ESP_OK;
}

esp_err_t cfg_store_save(const aqn_cfg_t *in)
{
    uint8_t buf[AQN_CFG_BLOB_MAX];
    const size_t len = aqn_cfg_encode(in, buf, sizeof buf);
    if (len == 0) {
        return ESP_ERR_NO_MEM;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open(CFG_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_blob(h, CFG_KEY, buf, len);
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);
    return err;
}
