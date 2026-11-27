#include "aqn_cfg.h"
#include "check.h"

#include <stdint.h>
#include <string.h>

int main(void) {
    /* CRC-32 IEEE: vetor de verificação padrão */
    CHECK(aqn_crc32("123456789", 9) == 0xCBF43926u);

    aqn_cfg_t d = aqn_cfg_default();
    CHECK(d.heater_enabled == 0 && d.mode == AQN_MODE_OFF);
    CHECK(d.tmax_x10 == 350 && d.delta_t_x10 == 30);
    CHECK(d.fixed_setpoint_x10 == 250 && d.safe_setpoint_x10 == 200);

    uint8_t buf[AQN_CFG_BLOB_MAX];
    const size_t n = aqn_cfg_encode(&d, buf, sizeof buf);
    CHECK(n > 0 && n <= AQN_CFG_BLOB_MAX);

    aqn_cfg_t out;
    CHECK(aqn_cfg_decode(buf, n, &out) == AQN_CFG_OK);
    CHECK(memcmp(&out, &d, sizeof d) == 0);

    CHECK(aqn_cfg_encode(&d, buf, 8) == 0);                       /* buffer pequeno demais */
    CHECK(aqn_cfg_decode(buf, n - 1, &out) == AQN_CFG_ERR_SIZE);

    buf[10] ^= 0x01;
    CHECK(aqn_cfg_decode(buf, n, &out) == AQN_CFG_ERR_CRC);
    buf[10] ^= 0x01;

    buf[2] = 99;                                  /* versão errada, com CRC válido */
    uint32_t crc = aqn_crc32(buf, n - 4);
    memcpy(buf + n - 4, &crc, 4);
    CHECK(aqn_cfg_decode(buf, n, &out) == AQN_CFG_ERR_VERSION);

    /* blob corrompido: cai nos padrões seguros, nunca no valor corrompido */
    aqn_cfg_t x = aqn_cfg_default();
    x.heater_enabled = 1;
    x.tmax_x10 = 400;
    const size_t nx = aqn_cfg_encode(&x, buf, sizeof buf);
    buf[10] ^= 0x01;
    out = x;                                  /* valores NÃO padrão: a falha tem que sobrescrevê-los */
    CHECK(!aqn_cfg_load_or_default(buf, nx, &out));
    CHECK(out.heater_enabled == 0 && out.tmax_x10 == 350);
    out = x;
    CHECK(!aqn_cfg_load_or_default(NULL, 0, &out));               /* NVS vazia */
    CHECK(out.heater_enabled == 0 && out.tmax_x10 == 350);
    buf[10] ^= 0x01;
    CHECK(aqn_cfg_load_or_default(buf, nx, &out));                /* íntegro: carrega o valor salvo */
    CHECK(out.heater_enabled == 1 && out.tmax_x10 == 400);

    /* ΔT: de 0 a 6 °C em passos de 0,1 °C */
    aqn_cfg_t c = aqn_cfg_default();
    CHECK(aqn_cfg_set_delta_t(&c, 3.0f) && c.delta_t_x10 == 30);
    CHECK(aqn_cfg_set_delta_t(&c, 0.0f) && c.delta_t_x10 == 0);
    CHECK(aqn_cfg_set_delta_t(&c, 6.0f) && c.delta_t_x10 == 60);
    CHECK(aqn_cfg_set_delta_t(&c, 0.1f) && c.delta_t_x10 == 1);
    CHECK(!aqn_cfg_set_delta_t(&c, 6.1f) && c.delta_t_x10 == 1);
    CHECK(!aqn_cfg_set_delta_t(&c, -0.1f));
    CHECK(!aqn_cfg_set_delta_t(&c, 3.04f));
    CHECK(!aqn_cfg_set_delta_t(&c, NAN));
    CHECK(c.delta_t_x10 == 1);                                    /* rejeição não altera nada */

    return g_fail != 0;
}
