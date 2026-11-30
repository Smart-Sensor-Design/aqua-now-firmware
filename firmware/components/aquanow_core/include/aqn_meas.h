#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Máquina de estados de medição EXCLUSIVA entre pH e temperatura.
 *
 * A água aterra os dois sensores: com o NTC energizado (GPIO19 em nível alto) a
 * leitura do pH é deslocada. Por isso o ciclo é
 *
 *   PH_SETTLE -> PH_SAMPLING -> TEMP_SETTLE -> TEMP_SAMPLING -> IDLE -> ...
 *
 * - o pH só é amostrado com temp_power em nível baixo e depois de ph_settle_ms
 *   desde a última chamada temp_power(false) (na primeira rodada, desde o
 *   primeiro step);
 * - a temperatura só com temp_power em nível alto e depois de temp_settle_ms;
 * - temp_power(false) é chamado em aqn_meas_init e ANTES de devolver o evento da
 *   temperatura.
 *
 * Todo intervalo é calculado por subtração sem sinal, então o contador de ms de
 * 32 bits pode dar a volta (49,7 dias) sem travar nem inverter nada. */

typedef struct {
    void (*temp_power)(bool on, void *ctx);          /* GPIO19 */
    bool (*read_ph_raw)(float *counts, void *ctx);   /* false = erro do ADC */
    bool (*read_temp_raw)(float *counts, void *ctx);
    void *ctx;
    /* Opcional (NULL = sem referência): "ESP T−" (IO3), o Vcc/2 do R12/R13. Lido logo depois de cada amostra do NTC,
     * com o GPIO19 alto, para a conversão medir o Vcc em vez de supor 3,3 V. */
    bool (*read_temp_ref_raw)(float *counts, void *ctx);
} aqn_meas_hw_t;

typedef struct {
    uint16_t ph_samples;      /* 32 (limitado a AQN_MEAS_MAX_SAMPLES) */
    uint16_t temp_samples;    /* 20 (limitado a AQN_MEAS_MAX_SAMPLES) */
    uint32_t sample_gap_ms;   /* 5 */
    uint32_t ph_settle_ms;    /* 200, provisório: medir na bancada (Task 11) */
    uint32_t temp_settle_ms;  /* 100, provisório: medir na bancada (Task 11) */
    uint32_t idle_ms;         /* 1000 */
    /* SÓ BANCADA: NTC sempre energizado e só a medição de temperatura, uma a cada idle_ms, sem fase de pH. Quebra de
     * propósito a regra "pH e temperatura nunca ligados juntos" (a água aterra os dois): nunca em campo. Padrão false. */
    bool temp_only;
} aqn_meas_cfg_t;

typedef enum { AQN_MEAS_EV_NONE, AQN_MEAS_EV_PH, AQN_MEAS_EV_TEMP } aqn_meas_ev_t;

typedef struct {
    aqn_meas_ev_t ev;
    float mean_counts;   /* média robusta das contagens válidas; NAN se used == 0 */
    int used;            /* amostras que entraram na média */
    int requested;       /* amostras pedidas na fase */
    bool valid;          /* used > 0, used >= requested / 2, nenhuma amostra no trilho do ADC e,
                          * na temperatura, espalhamento (max - min) <= AQN_MEAS_MAX_TEMP_SPREAD_COUNTS */
    float min_counts;    /* menor e maior contagem lidas na fase, ANTES de qualquer descarte; NAN sem leitura */
    float max_counts;
    int rail_samples;    /* amostras no trilho do ADC (<= 0 ou >= 4095) */
    bool ref_valid;      /* só no evento TEMP com read_temp_ref_raw: used >= requested / 2 e nenhuma no trilho */
    float ref_mean_counts; /* média robusta da referência; NAN sem leitura */
} aqn_meas_out_t;

#define AQN_MEAS_MAX_SAMPLES 32

/* Qualidade da fase. A média robusta de 2σ só descarta valores isolados: com 20 % a
 * 80 % das amostras no trilho (contato intermitente no NTC) ela não descarta nada e
 * a média sairia como uma temperatura falsa, fria e "válida". Por isso:
 *  - QUALQUER amostra no trilho (<= 0 ou >= 4095) invalida a fase (pH e temperatura);
 *  - na temperatura, um espalhamento (max - min) maior que o limite invalida a fase.
 * Limite PROVISÓRIO: ~0,02 °C por contagem, então 100 contagens ≈ 2 °C, muito acima
 * do ruído esperado do ADC; a bancada (Task 11) mede o ruído real e ajusta. */
#define AQN_MEAS_MAX_TEMP_SPREAD_COUNTS 100.0f
#define AQN_MEAS_RAIL_COUNTS            4095.0f

typedef enum {
    AQN_MEAS_ST_IDLE = 0,
    AQN_MEAS_ST_PH_SETTLE,
    AQN_MEAS_ST_PH_SAMPLING,
    AQN_MEAS_ST_TEMP_SETTLE,
    AQN_MEAS_ST_TEMP_SAMPLING,
} aqn_meas_state_t;

/* Definição completa aqui para o chamador poder alocar na pilha; não mexer nos
 * campos por fora. */
typedef struct aqn_meas {
    aqn_meas_cfg_t cfg;
    aqn_meas_hw_t hw;
    aqn_meas_state_t state;
    bool started;             /* já houve o primeiro step depois de init/abort */
    uint32_t power_off_at;    /* instante da última temp_power(false) */
    uint32_t power_on_at;     /* instante da última temp_power(true) */
    uint32_t phase_at;        /* início do IDLE */
    uint32_t last_sample_at;
    uint16_t n_taken;         /* amostras pedidas ao ADC nesta fase */
    uint16_t n_valid;         /* amostras que o ADC devolveu */
    uint16_t n_rail;          /* destas, quantas no trilho do ADC */
    float min_c, max_c;       /* menor e maior contagem da fase (NAN sem leitura) */
    float samples[AQN_MEAS_MAX_SAMPLES];
    uint16_t n_ref_valid;     /* referência do NTC: amostras devolvidas e quantas no trilho */
    uint16_t n_ref_rail;
    float ref_samples[AQN_MEAS_MAX_SAMPLES];
} aqn_meas_t;

aqn_meas_cfg_t aqn_meas_cfg_default(void);

/* Copia cfg e hw e chama hw->temp_power(false) antes de qualquer outra coisa. */
void aqn_meas_init(aqn_meas_t *m, const aqn_meas_cfg_t *cfg, const aqn_meas_hw_t *hw);

/* Não bloqueante: faz no máximo uma ação (uma amostra ou uma troca de estado) e
 * devolve AQN_MEAS_EV_NONE até uma fase fechar. */
aqn_meas_out_t aqn_meas_step(aqn_meas_t *m, uint32_t now_ms);

/* temp_power(false) e recomeço do ciclo pelo pH, no próximo step. */
void aqn_meas_abort(aqn_meas_t *m);

#ifdef __cplusplus
}
#endif
