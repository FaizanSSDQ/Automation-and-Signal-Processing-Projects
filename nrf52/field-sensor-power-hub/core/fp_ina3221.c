/**
 * INA3221 triple-channel current/voltage monitor: register maths.
 *
 * Channel 1 = port A, channel 2 = port B, channel 3 = battery.
 * Shunt-voltage and bus-voltage results are left-justified 13-bit two's
 * complement values (bits 15..3): 40 uV per count for the shunt, 8 mV per
 * count for the bus. With a 100 mOhm shunt that is 0.4 mA per count and
 * +/-1.64 A full scale.
 * The critical-alert limit registers use the shunt format; the comparator
 * runs on every conversion, which makes it a hardware current limit that
 * does not depend on how quickly the firmware polls.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include "fp_core.h"

uint16_t fp_ina_config(uint8_t ch_mask, uint8_t avg_code, uint8_t vbus_ct, uint8_t vsh_ct, uint8_t mode)
{
    uint16_t v = 0u;
    v |= (uint16_t)((ch_mask & 1u) ? (1u << 14) : 0u);
    v |= (uint16_t)((ch_mask & 2u) ? (1u << 13) : 0u);
    v |= (uint16_t)((ch_mask & 4u) ? (1u << 12) : 0u);
    v |= (uint16_t)((avg_code & 7u) << 9);
    v |= (uint16_t)((vbus_ct & 7u) << 6);
    v |= (uint16_t)((vsh_ct & 7u) << 3);
    v |= (uint16_t)(mode & 7u);
    return v;
}

int32_t fp_ina_shunt_uv(uint16_t raw)
{
    return (int32_t)((int16_t)raw / 8) * 40; /* the low 3 bits are always zero, so /8 is exact */
}

uint16_t fp_ina_bus_mv(uint16_t raw)
{
    const int32_t counts = (int16_t)raw / 8;
    return counts <= 0 ? 0u : (uint16_t)(counts * 8);
}

int32_t fp_ina_current_ma(int32_t shunt_uv, uint16_t rshunt_mohm)
{
    return rshunt_mohm ? shunt_uv / (int32_t)rshunt_mohm : 0; /* uV / mOhm = mA */
}

uint16_t fp_ina_crit_limit_raw(uint16_t limit_ma, uint16_t rshunt_mohm)
{
    uint32_t counts = ((uint32_t)limit_ma * rshunt_mohm) / 40u;
    if (counts > 0x0FFFu) {
        counts = 0x0FFFu; /* largest positive 13-bit value */
    }
    return (uint16_t)(counts << 3);
}
