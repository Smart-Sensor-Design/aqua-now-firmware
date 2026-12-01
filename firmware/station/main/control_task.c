#include "control_task.h"

#include <math.h>

#include "aqn_ctrl.h"
#include "aqn_meas.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "heater_hw.h"
#include "sensors_hw.h"

/* Cores ANSI do log das medições (o idf.py monitor as mostra; um terminal sem cor mostra os códigos). */
#define LOG_NTC  "\033[1;36m"   /* ciano */
#define LOG_PH   "\033[1;35m"   /* magenta */
#define LOG_ERRO "\033[1;31m"   /* vermelho */
#define LOG_FIM  "\033[0m"

static const char *TAG = "control";

#define PUBLISH_EVERY_MS 100u

static aqn_cfg_t s_cfg;
static aqn_state_t s_state;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);   /* dá a volta aos 49,7 dias: só subtração sem sinal */
}

static void publish(const aqn_state_t *st)
{
    portENTER_CRITICAL(&s_mux);
    s_state = *st;
    portEXIT_CRITICAL(&s_mux);
}

aqn_state_t control_task_get_state(void)
{
    aqn_state_t st;
    portENTER_CRITICAL(&s_mux);
    st = s_state;
    portEXIT_CRITICAL(&s_mux);
    return st;
}

/* Cola fina: entrega tempo e hardware ao aqn_ctrl (toda a decisão, testada no PC) e
 * aplica o nível que ele devolve ao GPIO7. */
static void control_loop(void *arg)
{
    (void)arg;

    aqn_meas_t meas;
    aqn_meas_cfg_t mcfg = aqn_meas_cfg_default();
#if CONFIG_AQN_BENCH_NTC_CONTINUO
    mcfg.temp_only = true;
    mcfg.idle_ms = CONFIG_AQN_BENCH_NTC_PERIODO_MS;
    ESP_LOGW(TAG, "BANCADA: NTC sempre energizado (GPIO19 fixo), pH desligado, leitura a cada %d ms. Nunca em campo.",
             CONFIG_AQN_BENCH_NTC_PERIODO_MS);
#endif
    aqn_meas_init(&meas, &mcfg, sensors_hw_meas());   /* NTC desenergizado antes de tudo */

    aqn_ctrl_t ctrl;
    aqn_ctrl_init(&ctrl, &s_cfg);
#if CONFIG_AQN_AQUECEDOR_SEMPRE_LIGADO
    ctrl.always_on = true;
    ESP_LOGW(TAG, "AQUECEDOR SEMPRE LIGADO: GPIO7 alto o tempo todo, sem PID e sem intertravamento. So monitora a temperatura.");
#endif

    /* Se esta tarefa travar (laço, fila, driver), o watchdog de tarefas reinicia a
     * estação e o GPIO7 volta ao estado de reset em vez de ficar congelado no último
     * nível. O intertravamento de leitura vencida não cobre isso: é esta tarefa que o
     * avalia. */
    if (esp_task_wdt_add(NULL) != ESP_OK) {
        ESP_LOGE(TAG, "não consegui inscrever a tarefa de controle no watchdog");
    }

    bool heater_on = false;
    uint32_t last_pub_ms = 0;
    aqn_state_t st = { NAN, false, NAN, false, ctrl.setpoint_c, 0.0f, false, 0u };

    for (;;) {
        esp_task_wdt_reset();
        const uint32_t now = now_ms();

        aqn_ctrl_in_t in = { .ev = aqn_meas_step(&meas, now) };
        if (in.ev.ev == AQN_MEAS_EV_PH && in.ev.valid) {
            in.ph_volts_ok = sensors_hw_ph_volts(in.ev.mean_counts, &in.ph_volts);
        } else if (in.ev.ev == AQN_MEAS_EV_TEMP) {
            in.temp_volts_ok = sensors_hw_temp_volts(in.ev.mean_counts, &in.temp_volts);
            in.temp_ref_volts_ok = in.ev.ref_valid && sensors_hw_temp_ref_volts(in.ev.ref_mean_counts, &in.temp_ref_volts);
        }

        const aqn_ctrl_out_t out = aqn_ctrl_step(&ctrl, &in, now);

        /* O que cada sensor leu, em contagens do ADC, a CADA medição (para a bancada): média, menor e maior contagem da fase,
         * amostras usadas/pedidas e quantas bateram no trilho do ADC (0 ou 4095 = fio solto ou em curto). Cores ANSI para
         * separar os sensores no monitor: ciano = NTC, magenta = pH, vermelho = leitura inválida. */
        if (in.ev.ev == AQN_MEAS_EV_TEMP) {
            /* Mesma conta do núcleo (aqn_ctrl), só para mostrar: Vcc medido no "ESP T−" e a resistência do NTC. */
            aqn_ntc_cal_t ntc = s_cfg.ntc;
            const float vcc = in.temp_ref_volts_ok ? aqn_ntc_vcc_from_ref(in.temp_ref_volts, &ntc) : NAN;
            if (ntc.ref_gain > 0.0f) {
                ntc.vcc_v = vcc;
            }
            const float r_ntc = in.temp_volts_ok ? aqn_ntc_volts_to_ohm(in.temp_volts, &ntc) : NAN;
            ESP_LOGI(TAG, LOG_NTC "NTC  bruto: media=%.1f min=%.0f max=%.0f amostras=%d/%d trilho=%d %s | T+=%.3f V T-=%.3f V%s Vcc=%.3f V R=%.0f ohm T=%.2f" LOG_FIM,
                     (double)in.ev.mean_counts, (double)in.ev.min_counts, (double)in.ev.max_counts, in.ev.used, in.ev.requested,
                     in.ev.rail_samples, in.ev.valid ? "valida" : LOG_ERRO "INVALIDA" LOG_NTC,
                     in.temp_volts_ok ? (double)in.temp_volts : (double)NAN, in.temp_ref_volts_ok ? (double)in.temp_ref_volts : (double)NAN,
                     in.ev.ref_valid ? "" : LOG_ERRO " (ref INVALIDA)" LOG_NTC, (double)vcc, (double)r_ntc,
                     out.temp_valid ? (double)out.temp_c : (double)NAN);
        } else if (in.ev.ev == AQN_MEAS_EV_PH) {
            ESP_LOGI(TAG, LOG_PH "pH   bruto: media=%.1f min=%.0f max=%.0f amostras=%d/%d trilho=%d %s | tensao=%s%.3f V pH=%.2f" LOG_FIM,
                     (double)in.ev.mean_counts, (double)in.ev.min_counts, (double)in.ev.max_counts, in.ev.used, in.ev.requested,
                     in.ev.rail_samples, in.ev.valid ? "valida" : LOG_ERRO "INVALIDA" LOG_PH, in.ph_volts_ok ? "" : "(sem conversao) ",
                     in.ph_volts_ok ? (double)in.ph_volts : 0.0, (double)out.ph);
        }

        bool changed = out.event;
        if (out.heater != heater_on) {
            heater_hw_set(out.heater);
            heater_on = out.heater;
            changed = true;
        }

        if (changed || (uint32_t)(now - last_pub_ms) >= PUBLISH_EVERY_MS) {
            st.temp_c = out.temp_c;
            st.temp_valid = out.temp_valid;
            st.ph = out.ph;
            st.ph_valid = out.ph_valid;
            st.setpoint_c = out.setpoint_c;
            st.duty = out.duty;
            st.heater_on = heater_on;
            st.flags = out.flags;
            publish(&st);
            last_pub_ms = now;
            if (in.ev.ev == AQN_MEAS_EV_TEMP) {
                ESP_LOGI(TAG, "T=%.2f (%s) pH=%.2f sp=%.1f duty=%.2f aq=%d flags=0x%lx rail=%d",
                         (double)out.temp_c, out.temp_valid ? "ok" : "INVALIDA", (double)out.ph,
                         (double)out.setpoint_c, (double)out.duty, heater_on ? 1 : 0,
                         (unsigned long)out.flags, in.ev.rail_samples);
            }
        }

        vTaskDelay(1);   /* tick de 1 ms (CONFIG_FREERTOS_HZ=1000) */
    }
}

void control_task_start(const aqn_cfg_t *cfg)
{
    s_cfg = *cfg;
    xTaskCreate(control_loop, "control", 4096, NULL, 5, NULL);
}
