#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Janela de acionamento do aquecedor: o duty do PID vira "ligado por on_ms de
 * cada window_ms" (janela de 10 s, tempo mínimo ligado de 1 s).
 *
 * Todo contador é uint32_t em ms e todo intervalo é uma subtração sem sinal, então
 * a volta do contador (49,7 dias) não inverte a janela. */

/* duty NaN ou <= 0 dá 0; >= 1 dá window_ms; senão duty·window_ms arredondado ao ms
 * mais próximo. Um tempo menor que min_on_ms vira 0 se for menor que
 * min_on_ms / 2 e min_on_ms caso contrário. */
uint32_t aqn_window_on_ms(float duty, uint32_t window_ms, uint32_t min_on_ms);

typedef struct {
    uint32_t t0_ms, window_ms, on_ms, next_on_ms;
    bool started;
} aqn_window_t;

void aqn_window_init(aqn_window_t *w, uint32_t window_ms);

/* Vale a partir da PRÓXIMA janela (a janela em curso não muda no meio). */
void aqn_window_set_on(aqn_window_t *w, uint32_t on_ms);

/* Devolve o nível do SSR/MOSFET: verdadeiro enquanto now - t0 < on_ms. A janela só começa
 * na primeira chamada DEPOIS de haver um tempo ligado maior que zero (set_on): o primeiro duty
 * vale na hora, em vez de esperar o fim de uma janela vazia; antes disso devolve falso.
 * allowed == false devolve falso na mesma chamada
 * (intertravamentos nunca esperam o fim da janela). */
bool aqn_window_level(aqn_window_t *w, uint32_t now_ms, bool allowed);

#ifdef __cplusplus
}
#endif
