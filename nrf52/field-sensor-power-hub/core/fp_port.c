/**
 * Port supervisor: one instance per output port.
 *
 *   OFF ──want──► WAIT_RAIL ──rail settled──► INRUSH ──inrush_ms──► ON
 *    ▲                                          │                    │
 *    └──────────────── schedule ends ───────────┴────────────────────┤
 *                                                                    │ fault
 *   LOCKOUT ◄── max_faults in a row ── BACKOFF ◄──────────────────────┘
 *      │ (cleared over BLE)               │ retry after 10 s, 20 s, 40 s ... (capped)
 *      ▼                                  ▼
 *     OFF                             WAIT_RAIL
 *
 * Three independent protections, fastest first:
 *   1. the TP4586's own output latch (250 mA for 8 ms) - shows up here as
 *      an upstream latch: the switch is closed but the port has neither
 *      voltage nor current;
 *   2. the INA3221 critical-alert comparator, checked on every conversion;
 *   3. the software limit with a persistence time, which catches sensors
 *      that slowly draw too much (a stalled heater, a failing modem).
 * A completed on-window resets the consecutive-fault count, so an
 * occasional glitch never accumulates into a lockout.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include "fp_core.h"

void fp_port_cfg_default(fp_port_cfg_t *c)
{
    c->inrush_ms = 30u;
    c->trip_ms = 20u;
    c->open_ma = 1u;
    c->open_ms = 2000u;
    c->latch_mv = 2500u;
    c->rail_settle_ms = 5u;
    c->backoff_base_s = 10u;
    c->backoff_max_s = 900u;
    c->max_faults = 5u;
}

void fp_port_init(fp_port_t *p)
{
    *p = (fp_port_t){0};
    p->state = FP_PORT_OFF;
}

const char *fp_port_state_name(uint8_t state)
{
    static const char *const names[] = {"off", "wait-rail", "inrush", "on", "backoff", "lockout"};
    return state < sizeof names / sizeof names[0] ? names[state] : "?";
}

uint32_t fp_backoff_s(const fp_port_cfg_t *c, uint8_t consecutive_faults)
{
    uint32_t s = c->backoff_base_s;
    for (uint8_t i = 1u; i < consecutive_faults && s < c->backoff_max_s; i++) {
        s *= 2u;
    }
    return s > c->backoff_max_s ? c->backoff_max_s : s;
}

static void enter(fp_port_t *p, fp_port_state_t st, uint32_t now_ms)
{
    p->state = (uint8_t)st;
    p->t_state_ms = now_ms;
    p->over_active = false;
    p->latch_active = false;
}

static void fault(fp_port_t *p, const fp_port_cfg_t *c, fp_fault_t f, uint32_t now_ms)
{
    p->switch_closed = false;
    p->last_fault = (uint8_t)f;
    p->faults_total++;
    if (p->consecutive_faults < 255u) {
        p->consecutive_faults++;
    }
    if (p->consecutive_faults >= c->max_faults) {
        enter(p, FP_PORT_LOCKOUT, now_ms);
        return;
    }
    p->retry_at_ms = now_ms + fp_backoff_s(c, p->consecutive_faults) * 1000u;
    enter(p, FP_PORT_BACKOFF, now_ms);
}

static bool elapsed(uint32_t now_ms, uint32_t since_ms, uint32_t span_ms)
{
    return (uint32_t)(now_ms - since_ms) >= span_ms;
}

bool fp_port_needs_rail(const fp_port_t *p)
{
    return p->state == FP_PORT_WAIT_RAIL || p->state == FP_PORT_INRUSH || p->state == FP_PORT_ON;
}

void fp_port_clear_lockout(fp_port_t *p, uint32_t now_ms)
{
    if (p->state == FP_PORT_LOCKOUT || p->state == FP_PORT_BACKOFF) {
        p->consecutive_faults = 0u;
        p->switch_closed = false;
        enter(p, FP_PORT_OFF, now_ms);
    }
}

bool fp_port_step(fp_port_t *p, const fp_port_cfg_t *c, uint16_t limit_ma, uint32_t now_ms, bool want_on,
                  bool rail_ready, const fp_port_meas_t *m, bool alert)
{
    switch ((fp_port_state_t)p->state) {
    case FP_PORT_OFF:
        p->switch_closed = false;
        if (want_on) {
            enter(p, FP_PORT_WAIT_RAIL, now_ms);
        }
        break;

    case FP_PORT_WAIT_RAIL:
        if (!want_on) {
            enter(p, FP_PORT_OFF, now_ms);
        } else if (rail_ready) {
            p->switch_closed = true;
            enter(p, FP_PORT_INRUSH, now_ms);
        }
        break;

    case FP_PORT_INRUSH:
        /* The software limit and the alert are blanked: capacitor inrush is
         * normal. The TP4586 latch remains the hard backstop. */
        if (!want_on) {
            p->switch_closed = false;
            enter(p, FP_PORT_OFF, now_ms);
        } else if (elapsed(now_ms, p->t_state_ms, c->inrush_ms)) {
            enter(p, FP_PORT_ON, now_ms);
        }
        break;

    case FP_PORT_ON:
        if (!want_on) {
            p->switch_closed = false;
            p->consecutive_faults = 0u; /* a clean window clears the fault history */
            p->sessions++;
            enter(p, FP_PORT_OFF, now_ms);
            break;
        }
        if (alert) {
            fault(p, c, FP_FAULT_ALERT, now_ms);
            break;
        }
        if (m != NULL && m->valid) {
            /* upstream latch: switch closed, yet no voltage and no current */
            if (m->mv < c->latch_mv && m->ma < (int32_t)c->open_ma) {
                if (!p->latch_active) {
                    p->latch_active = true;
                    p->t_latch_ms = now_ms;
                } else if (elapsed(now_ms, p->t_latch_ms, c->trip_ms)) {
                    fault(p, c, FP_FAULT_UPSTREAM_LATCH, now_ms);
                    break;
                }
            } else {
                p->latch_active = false;
            }
            /* software current limit with persistence */
            if (m->ma > (int32_t)limit_ma) {
                if (!p->over_active) {
                    p->over_active = true;
                    p->t_over_ms = now_ms;
                } else if (elapsed(now_ms, p->t_over_ms, c->trip_ms)) {
                    fault(p, c, FP_FAULT_OVERCURRENT, now_ms);
                    break;
                }
            } else {
                p->over_active = false;
            }
            /* open load: voltage present, nothing drawing current */
            if (m->mv >= c->latch_mv && m->ma < (int32_t)c->open_ma) {
                if (!p->open_active) {
                    p->open_active = true;
                    p->t_open_ms = now_ms;
                } else if (elapsed(now_ms, p->t_open_ms, c->open_ms)) {
                    p->sensor_missing = true;
                }
            } else {
                p->open_active = false;
                if (m->ma >= (int32_t)c->open_ma) {
                    p->sensor_missing = false;
                }
            }
        }
        break;

    case FP_PORT_BACKOFF:
        p->switch_closed = false;
        if ((int32_t)(now_ms - p->retry_at_ms) >= 0) {
            enter(p, want_on ? FP_PORT_WAIT_RAIL : FP_PORT_OFF, now_ms);
        }
        break;

    case FP_PORT_LOCKOUT:
    default:
        p->switch_closed = false;
        break;
    }
    return p->switch_closed;
}
