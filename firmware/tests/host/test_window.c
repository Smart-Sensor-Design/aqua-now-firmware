#include "aqn_window.h"
#include "check.h"

#include <stdint.h>

int main(void) {
    /* duty -> tempo ligado na janela, com tempo mínimo de 1 s */
    CHECK(aqn_window_on_ms(0.0f, 10000, 1000) == 0);
    CHECK(aqn_window_on_ms(0.04f, 10000, 1000) == 0);      /* 400 ms < 500 */
    CHECK(aqn_window_on_ms(0.06f, 10000, 1000) == 1000);   /* 600 ms sobe para o mínimo */
    CHECK(aqn_window_on_ms(0.5f, 10000, 1000) == 5000);
    CHECK(aqn_window_on_ms(0.97f, 10000, 1000) == 9700);
    CHECK(aqn_window_on_ms(1.0f, 10000, 1000) == 10000);
    CHECK(aqn_window_on_ms(1.5f, 10000, 1000) == 10000);
    CHECK(aqn_window_on_ms(-0.2f, 10000, 1000) == 0);
    CHECK(aqn_window_on_ms(NAN, 10000, 1000) == 0);

    aqn_window_t w;
    aqn_window_init(&w, 10000);
    aqn_window_set_on(&w, 3000);
    CHECK(aqn_window_level(&w, 0, true));
    CHECK(aqn_window_level(&w, 2999, true));
    CHECK(!aqn_window_level(&w, 3000, true));
    CHECK(!aqn_window_level(&w, 9999, true));
    aqn_window_set_on(&w, 5000);                           /* só vale na próxima janela */
    CHECK(aqn_window_level(&w, 10000, true));
    CHECK(aqn_window_level(&w, 14999, true));
    CHECK(!aqn_window_level(&w, 15000, true));
    CHECK(!aqn_window_level(&w, 10500, false));            /* não permitido: desliga na hora */

    aqn_window_init(&w, 10000);
    aqn_window_set_on(&w, 3000);
    CHECK(aqn_window_level(&w, 0, true));
    aqn_window_set_on(&w, 8000);                           /* mudança no meio da janela */
    CHECK(!aqn_window_level(&w, 3000, true));              /* a janela atual continua com 3000 ms */

    /* volta do contador de ms */
    aqn_window_init(&w, 10000);
    aqn_window_set_on(&w, 3000);
    const uint32_t t0 = 0xFFFFF000u;
    CHECK(aqn_window_level(&w, t0, true));
    CHECK(aqn_window_level(&w, t0 + 2999u, true));         /* cruza o zero do contador */
    CHECK(!aqn_window_level(&w, t0 + 3000u, true));

    /* a volta do contador cai DENTRO da fase ligada (1000 ms depois do início) e
     * a janela seguinte começa depois da volta */
    aqn_window_init(&w, 10000);
    aqn_window_set_on(&w, 3000);
    const uint32_t t1 = 0u - 1000u;
    CHECK(aqn_window_level(&w, t1, true));
    aqn_window_set_on(&w, 8000);                           /* mudança no meio da janela, antes da volta */
    CHECK(aqn_window_level(&w, t1 + 999u, true));          /* último ms antes do zero */
    CHECK(aqn_window_level(&w, t1 + 1000u, true));         /* exatamente no zero */
    CHECK(aqn_window_level(&w, t1 + 2999u, true));
    CHECK(!aqn_window_level(&w, t1 + 3000u, true));
    CHECK(!aqn_window_level(&w, t1 + 9999u, true));
    aqn_window_set_on(&w, 5000);
    CHECK(aqn_window_level(&w, t1 + 10000u, true));        /* nova janela, já depois da volta */
    CHECK(aqn_window_level(&w, t1 + 14999u, true));
    CHECK(!aqn_window_level(&w, t1 + 15000u, true));

    /* a janela só começa quando há um tempo ligado para executar: o primeiro duty vale já, sem queimar uma janela de 10 s */
    aqn_window_init(&w, 10000);
    CHECK(!aqn_window_level(&w, 0, true));                 /* ainda não há duty */
    aqn_window_set_on(&w, 0);
    CHECK(!aqn_window_level(&w, 1, true));                 /* duty zero não arma a janela */
    aqn_window_set_on(&w, 10000);
    CHECK(aqn_window_level(&w, 900, true));                /* acende na hora, não aos 10 s */
    CHECK(aqn_window_level(&w, 10899, true));
    CHECK(!aqn_window_level(&w, 10900, false));            /* e os intertravamentos continuam valendo no mesmo passo */
    aqn_window_init(&w, 10000);
    aqn_window_set_on(&w, 4000);
    CHECK(!aqn_window_level(&w, 100, false));              /* não permitido na partida: não liga, e a janela já começou */
    CHECK(aqn_window_level(&w, 3999, true));
    CHECK(!aqn_window_level(&w, 4100, true));

    /* janela de tamanho zero (configuração errada): nunca liga e nunca divide por zero */
    aqn_window_init(&w, 0);
    aqn_window_set_on(&w, 3000);
    CHECK(!aqn_window_level(&w, 5, true));
    CHECK(!aqn_window_level(&w, 7000, true));

    return g_fail != 0;
}
