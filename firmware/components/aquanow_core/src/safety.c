#include "aqn_safety.h"

#include <math.h>

#define SENSOR_MIN_C   0.0f
#define SENSOR_MAX_C  50.0f
#define REF_HOLD_S    600u      /* acima disso: sem referência, mantém o último setpoint */
#define REF_SAFE_S  21600u      /* acima disso (6 h): setpoint fixo de segurança */

aqn_safety_out_t aqn_safety_eval(const aqn_safety_in_t *in)
{
    aqn_safety_out_t o = { false, 0u };
    if (in->heater_enabled) {
        o.flags |= AQN_FLAG_HEATER_ENABLED;
    }

    const bool temp_ok = in->temp_valid && !isnan(in->temp_c) &&
                         in->temp_c >= SENSOR_MIN_C && in->temp_c <= SENSOR_MAX_C;
    if (!temp_ok) {
        o.flags |= AQN_FLAG_TEMP_SENSOR;
    }
    if (in->temp_valid && in->temp_c > in->tmax_c) {
        o.flags |= AQN_FLAG_OVERTEMP;
    }

    /* `temp_c <= tmax_c` na forma positiva: um Tmax NaN falha a comparação e
     * mantém o aquecedor desligado. */
    o.heater_allowed = in->heater_enabled && in->had_valid_reading && temp_ok &&
                       in->temp_c <= in->tmax_c;
    return o;
}

bool aqn_temp_is_fresh(bool have_reading, uint32_t last_reading_ms, uint32_t now_ms,
                       uint32_t max_age_ms)
{
    return have_reading && (uint32_t)(now_ms - last_reading_ms) <= max_age_ms;
}

aqn_ref_state_t aqn_ref_state(uint32_t age_s)
{
    if (age_s <= REF_HOLD_S) {
        return AQN_REF_NORMAL;
    }
    return age_s <= REF_SAFE_S ? AQN_REF_HOLD : AQN_REF_SAFE;
}

uint32_t aqn_ref_flags(aqn_ref_state_t st)
{
    switch (st) {
    case AQN_REF_NORMAL: return 0u;
    case AQN_REF_HOLD:   return AQN_FLAG_NO_REFERENCE;
    default:             return AQN_FLAG_NO_REFERENCE | AQN_FLAG_CONTINGENCY;
    }
}

float aqn_setpoint_select(aqn_ref_state_t st, float live_c, float last_c, float safe_c)
{
    switch (st) {
    case AQN_REF_NORMAL: return live_c;
    case AQN_REF_HOLD:   return last_c;
    default:             return safe_c;
    }
}
