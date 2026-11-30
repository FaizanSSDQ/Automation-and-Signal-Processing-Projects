/**
 * Hub controller: schedules + load shedding -> port supervisors -> boost rail.
 *
 * The TP4586 boost (shared by both ports) only runs while at least one port
 * needs it. When no port is powered the firmware drives EN=H, COM=H: the
 * outputs are actively pulled to 0 V (sensors fully off, no back-powering)
 * and the TP4586 drops to its 0.8 uA standby. A port's load switch closes
 * only after the rail has settled, so the sensor never sees a half-started
 * supply.
 *
 * Load shedding protects the cell well before the TP4586's own 2.80 V
 * discharge cut-off, in two stages with hysteresis: normal-priority ports
 * go at 25 % state of charge, every port at 10 %. A voltage backstop
 * (IR-compensated, V + I*R_int, so the sag during a sensor burst does not
 * look like an empty battery) catches an SoC estimate that is wrong.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include "fp_core.h"

static bool elapsed(uint32_t now_ms, uint32_t since_ms, uint32_t span_ms)
{
    return (uint32_t)(now_ms - since_ms) >= span_ms;
}

void fp_hub_init(fp_hub_t *h, uint16_t bat_mv)
{
    *h = (fp_hub_t){0};
    fp_port_cfg_default(&h->port_cfg);
    fp_batt_cfg_default(&h->batt_cfg);
    for (unsigned i = 0u; i < FP_PORT_COUNT; i++) {
        fp_port_init(&h->port[i]);
        h->sched[i] = (fp_schedule_t){.mode = FP_SCHED_OFF, .priority = 1u, .limit_ma = 200u};
    }
    fp_energy_init(&h->energy, &h->batt_cfg, bat_mv);
}

int fp_hub_set_schedule(fp_hub_t *h, unsigned port, const fp_schedule_t *s)
{
    if (port >= FP_PORT_COUNT) {
        return FP_E_PORT;
    }
    const int rc = fp_sched_validate(s);
    if (rc == FP_OK) {
        h->sched[port] = *s;
    }
    return rc;
}

void fp_hub_power_now(fp_hub_t *h, unsigned port, uint32_t now_ms, uint16_t seconds)
{
    if (port < FP_PORT_COUNT) {
        h->manual_until_ms[port] = seconds ? now_ms + (uint32_t)seconds * 1000u : 0u;
    }
}

/* Stage the battery state calls for: by SoC, or by the voltage backstop. */
static uint8_t shed_target(const fp_batt_cfg_t *c, int32_t soc_pct, int32_t v_mv)
{
    if (soc_pct < c->shed_all_soc || v_mv < (int32_t)c->shed_all_mv) {
        return 2u;
    }
    if (soc_pct < c->shed_normal_soc || v_mv < (int32_t)c->shed_normal_mv) {
        return 1u;
    }
    return 0u;
}

/* Leaving a stage needs both the SoC and the voltage clear of its threshold by the hysteresis. */
static bool can_restore(const fp_batt_cfg_t *c, uint8_t level, int32_t soc_pct, int32_t v_mv)
{
    const int32_t soc_thr = level >= 2u ? c->shed_all_soc : c->shed_normal_soc;
    const int32_t v_thr = level >= 2u ? c->shed_all_mv : c->shed_normal_mv;
    return soc_pct >= soc_thr + c->restore_hyst_soc && v_mv > v_thr + c->restore_hyst_mv;
}

static void update_shedding(fp_hub_t *h, uint32_t now_ms, const fp_meas_t *m)
{
    if (m == NULL || !m->valid) {
        return;
    }
    const fp_batt_cfg_t *c = &h->batt_cfg;
    const int32_t v = (int32_t)m->bat_mv + m->bat_ma * (int32_t)c->r_int_mohm / 1000;
    const int32_t soc = fp_soc_percent(&h->energy);
    const uint8_t target = shed_target(c, soc, v);

    uint8_t cond = h->shed_level; /* level we are confirming a move to */
    uint32_t confirm_s = 0u;
    if (target > h->shed_level) {
        cond = target;
        confirm_s = c->shed_confirm_s;
    } else if (h->shed_level > 0u && can_restore(c, h->shed_level, soc, v)) {
        cond = (uint8_t)(h->shed_level - 1u);
        confirm_s = c->restore_confirm_s;
    }

    if (cond == h->shed_level) {
        h->shed_cond_active = false;
        return;
    }
    if (!h->shed_cond_active || h->shed_cond_level != cond) {
        h->shed_cond_active = true;
        h->shed_cond_level = cond;
        h->t_shed_cond_ms = now_ms;
    } else if (elapsed(now_ms, h->t_shed_cond_ms, confirm_s * 1000u)) {
        h->shed_level = cond;
        h->shed_cond_active = false;
    }
}

static bool port_allowed(const fp_hub_t *h, unsigned i)
{
    if (h->shed_level >= 2u) {
        return false;
    }
    return !(h->shed_level == 1u && h->sched[i].priority >= 1u);
}

fp_outputs_t fp_hub_step(fp_hub_t *h, uint32_t now_ms, uint32_t clock_s, const fp_meas_t *m)
{
    const uint32_t dt = h->started ? (uint32_t)(now_ms - h->last_step_ms) : 0u;
    h->started = true;
    h->last_step_ms = now_ms;

    update_shedding(h, now_ms, m);

    if (m != NULL && m->valid) {
        bool on[FP_PORT_COUNT];
        for (unsigned i = 0u; i < FP_PORT_COUNT; i++) {
            on[i] = h->port[i].switch_closed;
        }
        fp_energy_update(&h->energy, &h->batt_cfg, dt, m->port, on, m->bat_ma, m->bat_mv);
    }

    const bool rail_ready = h->rail_on && elapsed(now_ms, h->t_rail_on_ms, h->port_cfg.rail_settle_ms);
    fp_outputs_t out = {0};
    bool need_rail = false;
    for (unsigned i = 0u; i < FP_PORT_COUNT; i++) {
        const bool manual = h->manual_until_ms[i] != 0u && (int32_t)(h->manual_until_ms[i] - now_ms) > 0;
        if (h->manual_until_ms[i] != 0u && !manual) {
            h->manual_until_ms[i] = 0u;
        }
        const bool want = (fp_sched_wants_on(&h->sched[i], clock_s) || manual) && port_allowed(h, i);
        const fp_port_meas_t *pm = (m != NULL && m->valid) ? &m->port[i] : NULL;
        const bool alert = m != NULL && m->alert[i];
        out.sw[i] = fp_port_step(&h->port[i], &h->port_cfg, h->sched[i].limit_ma, now_ms, want, rail_ready, pm, alert);
        need_rail = need_rail || fp_port_needs_rail(&h->port[i]);
    }

    if (need_rail && !h->rail_on) {
        h->rail_on = true;
        h->t_rail_on_ms = now_ms;
    } else if (!need_rail && h->rail_on) {
        h->rail_on = false;
    }
    out.rail_on = h->rail_on;
    out.fast_sampling = need_rail;
    return out;
}

uint32_t fp_hub_sleep_ms(const fp_hub_t *h, uint32_t now_ms, uint32_t clock_s, uint32_t idle_ms)
{
    uint32_t best = idle_ms;
    const uint32_t to_next_second = 1000u - (now_ms % 1000u);
    for (unsigned i = 0u; i < FP_PORT_COUNT; i++) {
        const fp_port_t *p = &h->port[i];
        if (fp_port_needs_rail(p)) {
            return 10u; /* powered port: supervise every 10 ms */
        }
        if (p->state == FP_PORT_BACKOFF) {
            const int32_t left = (int32_t)(p->retry_at_ms - now_ms);
            const uint32_t w = left > 0 ? (uint32_t)left : 0u;
            best = w < best ? w : best;
        }
        if (h->manual_until_ms[i] != 0u) {
            return 10u;
        }
        const uint32_t edge_s = fp_sched_next_edge_s(&h->sched[i], clock_s);
        if (edge_s != FP_NEVER && h->sched[i].mode != FP_SCHED_OFF) {
            const uint64_t w = (uint64_t)(edge_s - 1u) * 1000u + to_next_second;
            best = w < best ? (uint32_t)w : best;
        }
        if (fp_sched_wants_on(&h->sched[i], clock_s) && port_allowed(h, i) && p->state == FP_PORT_OFF) {
            return 0u; /* a window is open but the port has not started yet */
        }
    }
    if (h->shed_cond_active) {
        best = best < 1000u ? best : 1000u;
    }
    return best;
}
