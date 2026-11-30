/**
 * Port schedules: "on for on_s seconds every period_s seconds", shifted by
 * offset_s so two ports can be staggered and never draw peak current at the
 * same moment.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include "fp_core.h"

int fp_sched_validate(const fp_schedule_t *s)
{
    if (s->mode > FP_SCHED_PERIODIC) {
        return FP_E_MODE;
    }
    if (s->priority > 1u) {
        return FP_E_PRIORITY;
    }
    if (s->limit_ma < FP_LIMIT_MIN_MA || s->limit_ma > FP_LIMIT_MAX_MA) {
        return FP_E_LIMIT;
    }
    if (s->mode != FP_SCHED_PERIODIC) {
        return FP_OK;
    }
    if (s->period_s < FP_SCHED_MIN_PERIOD_S || s->period_s > FP_SCHED_MAX_PERIOD_S) {
        return FP_E_PERIOD;
    }
    if (s->on_s == 0u || s->on_s > s->period_s) {
        return FP_E_ON_TIME;
    }
    if (s->offset_s >= s->period_s) {
        return FP_E_OFFSET;
    }
    return FP_OK;
}

/* Position inside the current period, 0 .. period_s-1. */
static uint32_t phase_s(const fp_schedule_t *s, uint32_t clock_s)
{
    const uint32_t p = s->period_s;
    const uint32_t shift = p - (s->offset_s % p);          /* adds (p - offset) == subtracts offset mod p */
    return (uint32_t)(((uint64_t)clock_s + shift) % p);
}

bool fp_sched_wants_on(const fp_schedule_t *s, uint32_t clock_s)
{
    switch (s->mode) {
    case FP_SCHED_ALWAYS:
        return true;
    case FP_SCHED_PERIODIC:
        if (s->period_s == 0u) {
            return false;
        }
        return phase_s(s, clock_s) < s->on_s;
    default:
        return false;
    }
}

uint32_t fp_sched_next_edge_s(const fp_schedule_t *s, uint32_t clock_s)
{
    if (s->mode != FP_SCHED_PERIODIC || s->period_s == 0u || s->on_s >= s->period_s) {
        return FP_NEVER;
    }
    const uint32_t ph = phase_s(s, clock_s);
    return (ph < s->on_s) ? (s->on_s - ph) : (s->period_s - ph);
}
