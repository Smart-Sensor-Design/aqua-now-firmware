#include "aqn_board.h"
#include "check.h"

int main(void) {
    CHECK(AQN_PIN_PH_ADC == 2);      CHECK(AQN_PIN_TEMP_ADC == 8);
    CHECK(AQN_PIN_TEMP_POWER == 19); CHECK(AQN_PIN_HEATER == 7);
    CHECK(AQN_PIN_RS485_DIR == 9);   CHECK(AQN_PIN_RS485_TX == 10);
    CHECK(AQN_PIN_RS485_RX == 11);   CHECK(AQN_PIN_UART0_TX == 43);
    CHECK(AQN_PIN_UART0_RX == 44);   CHECK(AQN_PIN_BOOT == 0);
    CHECK(AQN_ADC1_CH_PH == AQN_PIN_PH_ADC - 1);     /* GPIO1..10 = ADC1_CH0..9 */
    CHECK(AQN_ADC1_CH_TEMP == AQN_PIN_TEMP_ADC - 1);
    CHECK(AQN_PIN_TEMP_REF_ADC == 3);                 /* "ESP T−": Vcc/2 do R12/R13 (modificação de 30/11/2026) */
    CHECK(AQN_ADC1_CH_TEMP_REF == AQN_PIN_TEMP_REF_ADC - 1);
    return g_fail != 0;
}
