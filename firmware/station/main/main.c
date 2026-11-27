#include "aqn_board.h"
#include "aqn_cfg.h"
#include "cfg_store.h"
#include "control_task.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "heater_hw.h"
#include "nvs_flash.h"
#include "sensors_hw.h"

static const char *TAG = "aquanow";

void app_main(void)
{
    /* PRIMEIRA ação: o aquecedor em nível baixo, antes da NVS e de qualquer outra
     * inicialização (o boot seguro depende disso). */
    heater_hw_init_safe();

    ESP_LOGI(TAG, "AquaNow estação %s", esp_app_get_description()->version);

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS indisponível (%s): sigo com os padrões seguros", esp_err_to_name(err));
    }

    aqn_cfg_t cfg;
#if CONFIG_AQN_BENCH_MODE
    cfg = aqn_cfg_default();
    cfg.type = AQN_TYPE_C;
    cfg.mode = AQN_MODE_FIXED;
    cfg.heater_enabled = 1;
    cfg.fixed_setpoint_x10 = CONFIG_AQN_BENCH_SETPOINT_X10;
    cfg.tmax_x10 = CONFIG_AQN_BENCH_TMAX_X10;
    ESP_LOGW(TAG, "MODO DE BANCADA: setpoint %.1f °C, Tmax %.1f °C (use só LED ou carga fictícia)",
             cfg.fixed_setpoint_x10 / 10.0, cfg.tmax_x10 / 10.0);
#else
    cfg_store_load(&cfg);   /* ausente ou corrompida: padrões seguros, aquecedor desabilitado */
#endif

    if (sensors_hw_init() != ESP_OK) {
        ESP_LOGE(TAG, "falha ao iniciar os sensores: sem medição o aquecedor fica desligado");
        return;   /* GPIO7 já está em nível baixo */
    }

    control_task_start(&cfg);
}
