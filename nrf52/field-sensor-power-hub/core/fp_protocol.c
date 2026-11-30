/**
 * BLE packet formats (all little-endian, fixed length, versioned).
 *
 * Telemetry, 36 bytes, notified once per second while connected:
 *   [0]  version            [1]  flags (rail, charging, shed normal, shed all)
 *   [2]  uptime_s  u32      [6]  battery mV u16    [8] battery mA i16 (+ = discharge)
 *   [10] SoC %     u8       [11] runtime h u16 (0xFFFF = charging)
 *   [13] port A block, [24] port B block, [35] reserved
 *   port block (11 bytes): state u8, last fault u8, flags u8 (bit0 sensor missing,
 *                          bits 4..7 consecutive faults), mV u16, mA i16, energy mWh u32
 *
 * Schedule, 17 bytes (read/write):
 *   [0] port  [1] mode  [2] priority  [3] limit mA u16
 *   [5] period_s u32  [9] on_s u32  [13] offset_s u32
 *
 * Command (write):
 *   01 port seconds(u16)   power the port now, for this many seconds
 *   02 port                clear a lockout
 *   03 clock_s(u32)        set the schedule clock (seconds since midnight, or any epoch)
 *   04                     reset the energy counters
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include "fp_core.h"

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int16_t sat16(int32_t v)
{
    return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
}

size_t fp_encode_telemetry(const fp_hub_t *h, uint32_t uptime_s, const fp_meas_t *m, uint8_t *out, size_t cap)
{
    if (cap < FP_TELEMETRY_LEN) {
        return 0u;
    }
    uint8_t flags = 0u;
    flags |= h->rail_on ? FP_FLAG_RAIL : 0u;
    flags |= (m != NULL && m->valid && m->bat_ma < 0) ? FP_FLAG_CHARGING : 0u;
    flags |= h->shed_level == 1u ? FP_FLAG_SHED_NORMAL : 0u;
    flags |= h->shed_level >= 2u ? FP_FLAG_SHED_ALL : 0u;

    out[0] = FP_PROTO_VERSION;
    out[1] = flags;
    put_u32(&out[2], uptime_s);
    put_u16(&out[6], (m != NULL && m->valid) ? m->bat_mv : 0u);
    put_u16(&out[8], (uint16_t)sat16((m != NULL && m->valid) ? m->bat_ma : 0));
    out[10] = fp_soc_percent(&h->energy);
    put_u16(&out[11], fp_runtime_hours(&h->energy, &h->batt_cfg));
    for (unsigned i = 0u; i < FP_PORT_COUNT; i++) {
        uint8_t *b = &out[13u + 11u * i];
        const fp_port_t *p = &h->port[i];
        const uint8_t cf = p->consecutive_faults > 15u ? 15u : p->consecutive_faults;
        b[0] = p->state;
        b[1] = p->last_fault;
        b[2] = (uint8_t)((p->sensor_missing ? FP_PFLAG_SENSOR_MISSING : 0u) | (uint8_t)(cf << 4));
        const bool live = m != NULL && m->valid && p->switch_closed;
        put_u16(&b[3], live ? m->port[i].mv : 0u);
        put_u16(&b[5], (uint16_t)sat16(live ? m->port[i].ma : 0));
        put_u32(&b[7], fp_energy_port_mwh(&h->energy, i));
    }
    out[35] = 0u;
    return FP_TELEMETRY_LEN;
}

size_t fp_encode_schedule(unsigned port, const fp_schedule_t *s, uint8_t *out, size_t cap)
{
    if (cap < FP_SCHED_PKT_LEN) {
        return 0u;
    }
    out[0] = (uint8_t)port;
    out[1] = s->mode;
    out[2] = s->priority;
    put_u16(&out[3], s->limit_ma);
    put_u32(&out[5], s->period_s);
    put_u32(&out[9], s->on_s);
    put_u32(&out[13], s->offset_s);
    return FP_SCHED_PKT_LEN;
}

int fp_decode_schedule(const uint8_t *in, size_t len, unsigned *port, fp_schedule_t *s)
{
    if (len != FP_SCHED_PKT_LEN) {
        return FP_E_LENGTH;
    }
    if (in[0] >= FP_PORT_COUNT) {
        return FP_E_PORT;
    }
    fp_schedule_t t = {
        .mode = in[1],
        .priority = in[2],
        .limit_ma = get_u16(&in[3]),
        .period_s = get_u32(&in[5]),
        .on_s = get_u32(&in[9]),
        .offset_s = get_u32(&in[13]),
    };
    const int rc = fp_sched_validate(&t);
    if (rc != FP_OK) {
        return rc;
    }
    *port = in[0];
    *s = t;
    return FP_OK;
}

int fp_decode_command(const uint8_t *in, size_t len, fp_cmd_t *c)
{
    if (len < 1u) {
        return FP_E_LENGTH;
    }
    *c = (fp_cmd_t){.opcode = in[0]};
    switch (in[0]) {
    case FP_CMD_POWER_NOW:
        if (len != 4u) {
            return FP_E_LENGTH;
        }
        c->port = in[1];
        c->seconds = get_u16(&in[2]);
        break;
    case FP_CMD_CLEAR_LOCKOUT:
        if (len != 2u) {
            return FP_E_LENGTH;
        }
        c->port = in[1];
        break;
    case FP_CMD_SET_CLOCK:
        if (len != 5u) {
            return FP_E_LENGTH;
        }
        c->clock_s = get_u32(&in[1]);
        return FP_OK;
    case FP_CMD_RESET_ENERGY:
        return len == 1u ? FP_OK : FP_E_LENGTH;
    default:
        return FP_E_OPCODE;
    }
    return c->port < FP_PORT_COUNT ? FP_OK : FP_E_PORT;
}
