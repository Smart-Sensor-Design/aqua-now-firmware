#include "aqn_cfg.h"

#include <math.h>
#include <string.h>

#define CFG_MAGIC      0xA5C0u
#define CFG_HEADER     4u
#define CFG_TRAILER    4u
#define CFG_BLOB_SIZE  (CFG_HEADER + sizeof(aqn_cfg_t) + CFG_TRAILER)

_Static_assert(CFG_BLOB_SIZE <= AQN_CFG_BLOB_MAX, "AQN_CFG_BLOB_MAX é pequeno para aqn_cfg_t");

uint32_t aqn_crc32(const void *data, size_t len)
{
    const uint8_t *p = data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int bit = 0; bit < 8; bit++) {
            const uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

aqn_cfg_t aqn_cfg_default(void)
{
    aqn_cfg_t c;
    memset(&c, 0, sizeof c);   /* padding determinístico: o blob e o memcmp dos testes dependem disso */
    c.type = AQN_TYPE_M;
    c.mode = AQN_MODE_OFF;
    c.heater_enabled = 0;
    c.delta_t_x10 = 30;
    c.fixed_setpoint_x10 = 250;
    c.safe_setpoint_x10 = 200;
    c.tmax_x10 = 350;
    c.pid_kp = 0.5f;
    c.pid_ki = 0.01f;
    c.pid_kd = 0.0f;
    c.ntc = aqn_ntc_cal_default();
    c.ph.t_cal_c = 25.0f;      /* inclinação 0 = sem calibração: aqn_ph_from_volts devolve NAN */
    return c;
}

size_t aqn_cfg_encode(const aqn_cfg_t *c, uint8_t *buf, size_t cap)
{
    if (cap < CFG_BLOB_SIZE) {
        return 0;
    }
    buf[0] = (uint8_t)(CFG_MAGIC & 0xFFu);
    buf[1] = (uint8_t)(CFG_MAGIC >> 8);
    buf[2] = AQN_CFG_VERSION;
    buf[3] = 0;
    memcpy(buf + CFG_HEADER, c, sizeof *c);
    const uint32_t crc = aqn_crc32(buf, CFG_HEADER + sizeof *c);
    for (int i = 0; i < 4; i++) {
        buf[CFG_HEADER + sizeof *c + i] = (uint8_t)(crc >> (8 * i));
    }
    return CFG_BLOB_SIZE;
}

aqn_cfg_err_t aqn_cfg_decode(const uint8_t *buf, size_t len, aqn_cfg_t *out)
{
    if (buf == NULL || len != CFG_BLOB_SIZE) {
        return AQN_CFG_ERR_SIZE;
    }
    const size_t body = CFG_HEADER + sizeof *out;
    uint32_t stored = 0;
    for (int i = 0; i < 4; i++) {
        stored |= (uint32_t)buf[body + i] << (8 * i);
    }
    if (stored != aqn_crc32(buf, body)) {
        return AQN_CFG_ERR_CRC;
    }
    const uint16_t magic = (uint16_t)(buf[0] | (buf[1] << 8));
    if (magic != CFG_MAGIC || buf[2] != AQN_CFG_VERSION) {
        return AQN_CFG_ERR_VERSION;
    }
    memcpy(out, buf + CFG_HEADER, sizeof *out);
    return AQN_CFG_OK;
}

bool aqn_cfg_load_or_default(const uint8_t *buf, size_t len, aqn_cfg_t *out)
{
    aqn_cfg_t loaded;
    if (aqn_cfg_decode(buf, len, &loaded) == AQN_CFG_OK) {
        *out = loaded;
        return true;
    }
    *out = aqn_cfg_default();
    return false;
}

bool aqn_cfg_set_delta_t(aqn_cfg_t *c, float delta_c)
{
    if (isnan(delta_c)) {
        return false;
    }
    const float x10 = delta_c * 10.0f;
    const float r = roundf(x10);
    if (fabsf(x10 - r) > 0.01f || r < 0.0f || r > 60.0f) {
        return false;
    }
    c->delta_t_x10 = (int16_t)r;
    return true;
}
