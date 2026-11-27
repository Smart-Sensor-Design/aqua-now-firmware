#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Média descartando valores a mais de 2 desvios-padrão (populacional) da média
 * (comparação estrita: só `> 2σ` é descartado, então com desvio zero nada sai).
 * Amostras NaN são ignoradas.
 *
 * Devolve a quantidade de amostras usadas na média (0 se nenhuma era válida) e
 * grava a média em *out (NAN quando devolve 0). */
int aqn_stats_trimmed_mean(const float *v, int n, float *out);

#ifdef __cplusplus
}
#endif
