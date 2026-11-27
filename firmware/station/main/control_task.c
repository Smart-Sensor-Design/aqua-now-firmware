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
    const aqn_meas_cfg_t mcfg = aqn_meas_cfg_default();
    aqn_meas_init(&meas, &mcfg, sensors_hw_meas());   /* NTC desenergizado antes de tudo */

    aqn_ctrl_t ctrl;
    aqn_ctrl_init(&ctrl, &s_cfg);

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
        }

        const aqn_ctrl_out_t out = aqn_ctrl_step(&ctrl, &in, now);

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
