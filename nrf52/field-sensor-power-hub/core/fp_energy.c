/**
 * Energy and battery accounting, integer only (no floating point on the M4F
 * means no FPU context saves in the measurement path and identical results
 * on the host).
 *
 *  - Energy delivered per port, from the port's own voltage and current.
 *  - Coulomb counter on the battery (charge in, charge out).
 *  - State of charge: coulomb counting between anchors; when the battery
 *    has rested (|I| < rest_ma for rest_s) the open-circuit voltage is a
 *    trustworthy SoC reading, so the estimate is re-anchored there. That
 *    removes the slow drift every coulomb counter has.
 *  - Runtime left: remaining charge over a low-pass of the net discharge
 *    current, so a single sensor burst does not swing the estimate.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include "fp_core.h"

/* Open-circuit voltage of a generic Li-ion / Li-polymer cell, 0 % to 100 % in 5 % steps. */
static const uint16_t ocv_mv[21] = {3270, 3610, 3690, 3710, 3730, 3750, 3770, 3790, 3800, 3820, 3840,
                                    3850, 3870, 3910, 3950, 3980, 4020, 4080, 4110, 4150, 4200};

#define UA_MS_PER_MAH 3600000000LL /* 1 mAh = 1000 uA * 3 600 000 ms */

void fp_batt_cfg_default(fp_batt_cfg_t *c)
{
    c->capacity_mah = 2000u;
    c->shed_normal_soc = 25u;
    c->shed_all_soc = 10u;
    c->restore_hyst_soc = 5u;
    c->shed_normal_mv = 3450u;
    c->shed_all_mv = 3300u;
    c->restore_hyst_mv = 150u;
    c->shed_confirm_s = 10u;
    c->restore_confirm_s = 60u;
    c->rest_ma = 5u;
    c->rest_s = 1800u;
    c->avg_tau_s = 2u * 3600u;
    c->r_int_mohm = 120u;
}

int32_t fp_ocv_to_soc_permille(uint16_t mv)
{
    if (mv <= ocv_mv[0]) {
        return 0;
    }
    if (mv >= ocv_mv[20]) {
        return 1000;
    }
    unsigned i = 0u;
    while (mv >= ocv_mv[i + 1u]) {
        i++;
    }
    const int32_t span = ocv_mv[i + 1u] - ocv_mv[i];
    return (int32_t)(i * 50u) + (int32_t)(mv - ocv_mv[i]) * 50 / span;
}

uint16_t fp_soc_permille_to_ocv(int32_t permille)
{
    if (permille <= 0) {
        return ocv_mv[0];
    }
    if (permille >= 1000) {
        return ocv_mv[20];
    }
    const unsigned i = (unsigned)permille / 50u;
    const int32_t frac = permille - (int32_t)i * 50;
    return (uint16_t)(ocv_mv[i] + (int32_t)(ocv_mv[i + 1u] - ocv_mv[i]) * frac / 50);
}

void fp_energy_init(fp_energy_t *e, const fp_batt_cfg_t *c, uint16_t bat_mv)
{
    (void)c;
    *e = (fp_energy_t){0};
    e->soc_anchor_permille = fp_ocv_to_soc_permille(bat_mv); /* assumes the cell rested before power-up */
    e->soc_permille = e->soc_anchor_permille;
}

static int32_t clamp_permille(int64_t v)
{
    return v < 0 ? 0 : (v > 1000 ? 1000 : (int32_t)v);
}

void fp_energy_update(fp_energy_t *e, const fp_batt_cfg_t *c, uint32_t dt_ms, const fp_port_meas_t port[FP_PORT_COUNT],
                      const bool port_on[FP_PORT_COUNT], int32_t bat_ma, uint16_t bat_mv)
{
    if (dt_ms == 0u) {
        return;
    }
    for (unsigned i = 0u; i < FP_PORT_COUNT; i++) {
        if (port_on[i] && port[i].valid && port[i].ma > 0) {
            e->port_uw_ms[i] += (int64_t)port[i].mv * port[i].ma * dt_ms; /* mV * mA = uW */
        }
    }

    e->charge_ua_ms += (int64_t)bat_ma * 1000 * dt_ms;
    const int64_t used = e->charge_ua_ms - e->charge_at_anchor_ua_ms;
    e->soc_permille = clamp_permille(e->soc_anchor_permille - used * 1000 / ((int64_t)c->capacity_mah * UA_MS_PER_MAH));

    /* rest detection and OCV re-anchoring */
    const int32_t abs_ma = bat_ma < 0 ? -bat_ma : bat_ma;
    if (abs_ma < (int32_t)c->rest_ma) {
        e->t_rest_ms = (e->t_rest_ms > UINT32_MAX - dt_ms) ? UINT32_MAX : e->t_rest_ms + dt_ms;
        e->resting = true;
        if (!e->anchored && e->t_rest_ms >= (uint32_t)c->rest_s * 1000u) {
            e->soc_anchor_permille = fp_ocv_to_soc_permille(bat_mv);
            e->charge_at_anchor_ua_ms = e->charge_ua_ms;
            e->soc_permille = e->soc_anchor_permille;
            e->anchored = true;
        }
    } else {
        e->t_rest_ms = 0u;
        e->resting = false;
        e->anchored = false;
    }

    /* First-order low-pass of the net current, time constant avg_tau_s. Q16
     * fixed point: a 10 ms step against a 6 h time constant is a 1/2 160 000
     * update, which plain integer microamps would round away to nothing. */
    /* Until a full time constant of history exists the divisor is the age, so
     * the filter starts as a plain running mean instead of creeping up from zero. */
    const int64_t tau_ms = (int64_t)c->avg_tau_s * 1000;
    const uint32_t tau_u = (uint32_t)tau_ms;
    e->avg_age_ms = (e->avg_age_ms >= tau_u - dt_ms || dt_ms >= tau_u) ? tau_u : e->avg_age_ms + dt_ms;
    const int64_t win = e->avg_age_ms;
    const int64_t step = dt_ms > win ? win : dt_ms;
    e->avg_ua_q16 += ((int64_t)bat_ma * 1000 * 65536 - e->avg_ua_q16) * step / win;
}

uint32_t fp_energy_port_mwh(const fp_energy_t *e, unsigned port)
{
    if (port >= FP_PORT_COUNT || e->port_uw_ms[port] <= 0) {
        return 0u;
    }
    return (uint32_t)(e->port_uw_ms[port] / 3600000000LL); /* uW*ms -> mWh */
}

uint8_t fp_soc_percent(const fp_energy_t *e)
{
    return (uint8_t)((e->soc_permille + 5) / 10);
}

uint16_t fp_runtime_hours(const fp_energy_t *e, const fp_batt_cfg_t *c)
{
    const int64_t avg_ua = e->avg_ua_q16 / 65536;
    if (avg_ua <= 0) {
        return FP_RUNTIME_CHARGING;
    }
    const int64_t usable = (int64_t)e->soc_permille - (int64_t)c->shed_all_soc * 10;
    if (usable <= 0) {
        return 0u;
    }
    const int64_t remaining_uah = usable * c->capacity_mah; /* permille * mAh = uAh */
    const int64_t hours = remaining_uah / avg_ua;
    return hours >= 0xFFFE ? 0xFFFEu : (uint16_t)hours;
}
