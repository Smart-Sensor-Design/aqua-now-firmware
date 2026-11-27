#include "control_task.h"

#include <math.h>

#include "aqn_meas.h"
#include "aqn_ntc.h"
#include "aqn_ph.h"
#include "aqn_pid.h"
#include "aqn_safety.h"
#include "aqn_window.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "heater_hw.h"
#include "sensors_hw.h"

static const char *TAG = "control";

#define PID_WINDOW_MS  10000u   /* janela do PID e do SSR/MOSFET */
#define PID_MIN_ON_MS   1000u   /* tempo mínimo ligado */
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

static void control_loop(void *arg)
{
    (void)arg;
    const aqn_cfg_t cfg = s_cfg;

    aqn_meas_t meas;
    const aqn_meas_cfg_t mcfg = aqn_meas_cfg_default();
    aqn_meas_init(&meas, &mcfg, sensors_hw_meas());   /* NTC desenergizado antes de tudo */

    aqn_pid_t pid;
    aqn_pid_init(&pid, cfg.pid_kp, cfg.pid_ki, cfg.pid_kd, 1.0f, 0.0f, 0.0f);
    aqn_window_t win;
    aqn_window_init(&win, PID_WINDOW_MS);

    /* Fase 1: só "setpoint fixo" controla o aquecedor, e só numa estação tipo C. */
    const bool control_active = (cfg.type == AQN_TYPE_C) && (cfg.mode == AQN_MODE_FIXED);
    const float setpoint_c = (float)cfg.fixed_setpoint_x10 / 10.0f;
    const float tmax_c = (float)cfg.tmax_x10 / 10.0f;

    float temp_c = NAN;
    bool temp_last_ok = false;       /* a última leitura entregue era válida */
    bool have_temp = false;          /* já chegou algum evento de temperatura */
    uint32_t temp_at = 0;            /* instante do último evento de temperatura */
    bool had_valid = false;          /* boot seguro: houve leitura válida desde o boot */
    float ph = NAN;
    bool ph_ok = false, ph_seen = false;

    float duty = 0.0f;
    bool pid_ran = false, heater_on = false;
    uint32_t last_pid_ms = 0, last_pub_ms = 0;
    aqn_state_t st = { NAN, false, NAN, false, setpoint_c, 0.0f, false, 0u };

    for (;;) {
        const uint32_t now = now_ms();
        bool changed = false;

        const aqn_meas_out_t ev = aqn_meas_step(&meas, now);
        if (ev.ev == AQN_MEAS_EV_TEMP) {
            const float t = ev.valid ? aqn_ntc_raw_to_celsius(ev.mean_counts, &cfg.ntc) : NAN;
            if (isnan(t)) {
                temp_last_ok = false;          /* NTC aberto, em curto ou ADC falhou: inválida já */
            } else {
                temp_c = t;
                temp_last_ok = true;
                had_valid = true;
            }
            have_temp = true;
            temp_at = now;
            changed = true;
        } else if (ev.ev == AQN_MEAS_EV_PH) {
            float volts = 0.0f;
            ph = NAN;
            ph_ok = false;
            ph_seen = true;
            if (ev.valid && sensors_hw_ph_volts(ev.mean_counts, &volts)) {
                const float comp_c = temp_last_ok ? temp_c : cfg.ph.t_cal_c;
                ph = aqn_ph_from_volts(volts, comp_c, &cfg.ph);
                ph_ok = !isnan(ph);
            }
            changed = true;
        }

        /* Uma medição travada não mantém o aquecedor ligado com a última temperatura. */
        const bool temp_valid = temp_last_ok &&
                                aqn_temp_is_fresh(have_temp, temp_at, now, AQN_TEMP_MAX_AGE_MS);

        if (!temp_valid) {
            duty = 0.0f;
            aqn_pid_reset(&pid);
            aqn_window_set_on(&win, 0);
            pid_ran = false;
        } else if (control_active && (!pid_ran || (uint32_t)(now - last_pid_ms) >= PID_WINDOW_MS)) {
            /* O PID roda a cada janela; o tempo ligado calculado vale a partir da
             * próxima (latência de uma janela, desprezível frente à inércia térmica). */
            duty = aqn_pid_step(&pid, setpoint_c, temp_c, 0.0f, 0.0f, (float)PID_WINDOW_MS / 1000.0f);
            aqn_window_set_on(&win, aqn_window_on_ms(duty, PID_WINDOW_MS, PID_MIN_ON_MS));
            last_pid_ms = now;
            pid_ran = true;
        }

        /* Intertravamentos a CADA passo de 1 ms: nenhuma condição espera a janela. */
        const aqn_safety_in_t sin = {
            .temp_valid = temp_valid,
            .temp_c = temp_c,
            .tmax_c = tmax_c,
            .heater_enabled = control_active && cfg.heater_enabled,
            .had_valid_reading = had_valid,
        };
        const aqn_safety_out_t so = aqn_safety_eval(&sin);
        const bool level = aqn_window_level(&win, now, so.heater_allowed);
        if (level != heater_on) {
            heater_hw_set(level);
            heater_on = level;
            changed = true;
        }

        if (changed || (uint32_t)(now - last_pub_ms) >= PUBLISH_EVERY_MS) {
            st.temp_c = temp_c;
            st.temp_valid = temp_valid;
            st.ph = ph;
            st.ph_valid = ph_ok;
            st.setpoint_c = setpoint_c;
            st.duty = duty;
            st.heater_on = heater_on;
            st.flags = so.flags | ((ph_seen && !ph_ok) ? AQN_FLAG_PH_SENSOR : 0u);
            publish(&st);
            last_pub_ms = now;
            if (ev.ev == AQN_MEAS_EV_TEMP) {
                ESP_LOGI(TAG, "T=%.2f (%s) pH=%.2f sp=%.1f duty=%.2f aq=%d flags=0x%lx",
                         (double)temp_c, temp_valid ? "ok" : "INVALIDA", (double)ph,
                         (double)setpoint_c, (double)duty, heater_on ? 1 : 0,
                         (unsigned long)st.flags);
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
