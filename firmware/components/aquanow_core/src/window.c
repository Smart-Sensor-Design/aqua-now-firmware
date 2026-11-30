#include "aqn_window.h"

#include <math.h>
#include <string.h>

uint32_t aqn_window_on_ms(float duty, uint32_t window_ms, uint32_t min_on_ms)
{
    if (isnan(duty) || duty <= 0.0f) {
        return 0;
    }
    if (duty >= 1.0f) {
        return window_ms;
    }
    const uint32_t on = (uint32_t)lroundf(duty * (float)window_ms);
    if (on < min_on_ms) {
        return (on * 2u < min_on_ms) ? 0u : min_on_ms;
    }
    return on;
}

void aqn_window_init(aqn_window_t *w, uint32_t window_ms)
{
    memset(w, 0, sizeof *w);
    w->window_ms = window_ms;
}

void aqn_window_set_on(aqn_window_t *w, uint32_t on_ms)
{
    w->next_on_ms = on_ms;
}

bool aqn_window_level(aqn_window_t *w, uint32_t now_ms, bool allowed)
{
    if (w->window_ms == 0) {
        return false;   /* janela inválida: aquecedor desligado, e sem divisão por zero */
    }
    if (!w->started) {
        if (w->next_on_ms == 0) {
            return false;   /* ainda não há tempo ligado para executar: não queima uma janela de 10 s à toa */
        }
        w->started = true;
        w->t0_ms = now_ms;
        w->on_ms = w->next_on_ms;
    }
    uint32_t elapsed = now_ms - w->t0_ms;
    if (elapsed >= w->window_ms) {
        /* Nova janela (ou mais de uma, se ficamos sem chamar): realinha t0. */
        w->t0_ms += (elapsed / w->window_ms) * w->window_ms;
        w->on_ms = w->next_on_ms;
        elapsed = now_ms - w->t0_ms;
    }
    return allowed && elapsed < w->on_ms;
}
