#include "heater_hw.h"

#include "aqn_board.h"
#include "driver/gpio.h"

void heater_hw_init_safe(void)
{
    /* Registrador em baixo ANTES de o pino virar saída: sem pulso espúrio. */
    gpio_set_level(AQN_PIN_HEATER, 0);
    const gpio_config_t io = {
        .pin_bit_mask = 1ULL << AQN_PIN_HEATER,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(AQN_PIN_HEATER, 0);
}

void heater_hw_set(bool on)
{
    gpio_set_level(AQN_PIN_HEATER, on ? 1 : 0);
}
