#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* GPIO7 ("AQC", gate do AO3400) como saída já em nível BAIXO. Tem que ser a
 * PRIMEIRA ação de app_main, antes da NVS e de qualquer outra inicialização.
 * Antes desta chamada o pino flutua (reset e bootloader): o pull-down no gate
 * precisa existir no hardware (pendência em docs/pendencias.md). */
void heater_hw_init_safe(void);

void heater_hw_set(bool on);

#ifdef __cplusplus
}
#endif
