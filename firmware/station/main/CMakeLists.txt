idf_component_register(
    SRCS "main.c" "adc_shared.c" "sensors_hw.c" "heater_hw.c" "cfg_store.c" "control_task.c"
    INCLUDE_DIRS "."
    REQUIRES aquanow_core esp_app_format esp_adc driver nvs_flash esp_timer esp_system)
