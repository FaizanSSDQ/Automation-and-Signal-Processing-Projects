/**
 * Host tests for the FieldPower hub core.  Build & run:  make test
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include <stdio.h>
#include <string.h>

#include "../core/fp_core.h"

static int failures, checks;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(c)) {                                                                                                    \
            failures++;                                                                                                \
            printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);                                                       \
        }                                                                                                              \
    } while (0)

static fp_port_meas_t meas(int32_t ma, uint16_t mv)
{
    return (fp_port_meas_t){.valid = true, .ma = ma, .mv = mv};
}

/* ------------------------------------------------------------------------------------------- schedule */
static void test_schedule(void)
{
    fp_schedule_t s = {.mode = FP_SCHED_PERIODIC, .priority = 1, .limit_ma = 200, .period_s = 600, .on_s = 60};
    CHECK(fp_sched_validate(&s) == FP_OK);
    CHECK(fp_sched_wants_on(&s, 0));
    CHECK(fp_sched_wants_on(&s, 59));
    CHECK(!fp_sched_wants_on(&s, 60));
    CHECK(fp_sched_wants_on(&s, 600));
    CHECK(fp_sched_next_edge_s(&s, 0) == 60);
    CHECK(fp_sched_next_edge_s(&s, 60) == 540);
    CHECK(fp_sched_next_edge_s(&s, 599) == 1);

    s.offset_s = 300; /* staggered: on from 300 to 359 */
    CHECK(!fp_sched_wants_on(&s, 0));
    CHECK(!fp_sched_wants_on(&s, 299));
    CHECK(fp_sched_wants_on(&s, 300));
    CHECK(fp_sched_wants_on(&s, 359));
    CHECK(!fp_sched_wants_on(&s, 360));
    CHECK(fp_sched_next_edge_s(&s, 0) == 300);
    CHECK(fp_sched_wants_on(&s, 0xFFFFFFF0u) == fp_sched_wants_on(&s, (0xFFFFFFF0u % 600)));

    fp_schedule_t always = {.mode = FP_SCHED_ALWAYS, .limit_ma = 100};
    CHECK(fp_sched_wants_on(&always, 12345));
    CHECK(fp_sched_next_edge_s(&always, 0) == FP_NEVER);
    fp_schedule_t off = {.mode = FP_SCHED_OFF, .limit_ma = 100};
    CHECK(!fp_sched_wants_on(&off, 0));

    fp_schedule_t bad = s;
    bad.on_s = 0;
    CHECK(fp_sched_validate(&bad) == FP_E_ON_TIME);
    bad = s;
    bad.on_s = 601;
    CHECK(fp_sched_validate(&bad) == FP_E_ON_TIME);
    bad = s;
    bad.period_s = 5;
    CHECK(fp_sched_validate(&bad) == FP_E_PERIOD);
    bad = s;
    bad.offset_s = 600;
    CHECK(fp_sched_validate(&bad) == FP_E_OFFSET);
    bad = s;
    bad.limit_ma = 250; /* the TP4586 latch is at 250 mA: the software limit must sit below it */
    CHECK(fp_sched_validate(&bad) == FP_E_LIMIT);
    bad = s;
    bad.mode = 7;
    CHECK(fp_sched_validate(&bad) == FP_E_MODE);
}

/* ------------------------------------------------------------------------------------------- port supervisor */
typedef struct {
    fp_port_t p;
    fp_port_cfg_t c;
    uint32_t t;
} rig_t;

static void rig_init(rig_t *r)
{
    fp_port_init(&r->p);
    fp_port_cfg_default(&r->c);
    r->t = 1000;
}

/* run the supervisor for span_ms in 10 ms steps with a constant input */
static bool rig_run(rig_t *r, uint32_t span_ms, bool want, bool rail, int32_t ma, uint16_t mv, bool alert)
{
    bool sw = false;
    for (uint32_t e = 0; e < span_ms; e += 10) {
        r->t += 10;
        const fp_port_meas_t m = meas(ma, mv);
        sw = fp_port_step(&r->p, &r->c, 200, r->t, want, rail, &m, alert);
    }
    return sw;
}

static void bring_on(rig_t *r)
{
    rig_run(r, 10, true, false, 0, 0, false);   /* OFF -> WAIT_RAIL */
    rig_run(r, 10, true, true, 0, 5050, false); /* rail ready -> INRUSH */
    rig_run(r, 40, true, true, 120, 5000, false);
}

static void test_port_start_sequence(void)
{
    rig_t r;
    rig_init(&r);
    CHECK(!rig_run(&r, 10, true, false, 0, 0, false));
    CHECK(r.p.state == FP_PORT_WAIT_RAIL);
    CHECK(fp_port_needs_rail(&r.p));
    CHECK(!rig_run(&r, 50, true, false, 0, 0, false)); /* switch stays open until the rail is ready */
    CHECK(rig_run(&r, 10, true, true, 0, 5050, false));
    CHECK(r.p.state == FP_PORT_INRUSH);
    /* inrush: 400 mA spike and even the alert are blanked */
    CHECK(rig_run(&r, 20, true, true, 400, 4800, true));
    CHECK(r.p.state == FP_PORT_INRUSH);
    rig_run(&r, 20, true, true, 120, 5000, false);
    CHECK(r.p.state == FP_PORT_ON);
    /* window ends cleanly */
    CHECK(!rig_run(&r, 10, false, true, 120, 5000, false));
    CHECK(r.p.state == FP_PORT_OFF);
    CHECK(r.p.sessions == 1);
    CHECK(!fp_port_needs_rail(&r.p));
}

static void test_port_overcurrent_persistence(void)
{
    rig_t r;
    rig_init(&r);
    bring_on(&r);
    CHECK(r.p.state == FP_PORT_ON);
    rig_run(&r, 10, true, true, 230, 4950, false); /* over the 200 mA limit, but brief */
    rig_run(&r, 10, true, true, 120, 5000, false);
    CHECK(r.p.state == FP_PORT_ON);
    CHECK(!rig_run(&r, 40, true, true, 230, 4950, false)); /* sustained: trips after trip_ms */
    CHECK(r.p.state == FP_PORT_BACKOFF);
    CHECK(r.p.last_fault == FP_FAULT_OVERCURRENT);
    CHECK(r.p.consecutive_faults == 1);
    CHECK(!fp_port_needs_rail(&r.p));
}

static void test_port_alert_and_latch(void)
{
    rig_t r;
    rig_init(&r);
    bring_on(&r);
    rig_run(&r, 10, true, true, 120, 5000, true);
    CHECK(r.p.state == FP_PORT_BACKOFF && r.p.last_fault == FP_FAULT_ALERT);

    rig_init(&r);
    bring_on(&r);
    rig_run(&r, 10, true, true, 0, 30, false); /* switch closed, no voltage, no current */
    CHECK(r.p.state == FP_PORT_ON);
    rig_run(&r, 30, true, true, 0, 30, false);
    CHECK(r.p.state == FP_PORT_BACKOFF && r.p.last_fault == FP_FAULT_UPSTREAM_LATCH);
}

static void test_port_backoff_and_lockout(void)
{
    rig_t r;
    rig_init(&r);
    CHECK(fp_backoff_s(&r.c, 1) == 10);
    CHECK(fp_backoff_s(&r.c, 2) == 20);
    CHECK(fp_backoff_s(&r.c, 4) == 80);
    CHECK(fp_backoff_s(&r.c, 9) == 900); /* capped at 15 min */

    uint32_t expected[] = {10, 20, 40, 80};
    for (int k = 0; k < 4; k++) {
        bring_on(&r);
        rig_run(&r, 10, true, true, 120, 5000, true);
        CHECK(r.p.state == FP_PORT_BACKOFF);
        const uint32_t wait_ms = r.p.retry_at_ms - r.t;
        CHECK(wait_ms == expected[k] * 1000);
        rig_run(&r, wait_ms - 10, true, true, 0, 0, false);
        CHECK(r.p.state == FP_PORT_BACKOFF); /* not a moment early */
        rig_run(&r, 10, true, true, 0, 0, false);
        CHECK(r.p.state == FP_PORT_WAIT_RAIL);
    }
    bring_on(&r);
    rig_run(&r, 10, true, true, 120, 5000, true);
    CHECK(r.p.state == FP_PORT_LOCKOUT);
    CHECK(r.p.faults_total == 5);
    CHECK(!rig_run(&r, 100000, true, true, 120, 5000, false)); /* stays off however long */
    fp_port_clear_lockout(&r.p, r.t);
    CHECK(r.p.state == FP_PORT_OFF && r.p.consecutive_faults == 0);
}

static void test_port_clean_window_resets_faults(void)
{
    rig_t r;
    rig_init(&r);
    bring_on(&r);
    rig_run(&r, 10, true, true, 120, 5000, true);
    CHECK(r.p.consecutive_faults == 1);
    rig_run(&r, 10000, true, true, 0, 0, false); /* retry */
    bring_on(&r);
    CHECK(r.p.state == FP_PORT_ON);
    rig_run(&r, 10, false, true, 120, 5000, false);
    CHECK(r.p.state == FP_PORT_OFF && r.p.consecutive_faults == 0);
}

static void test_port_sensor_missing(void)
{
    rig_t r;
    rig_init(&r);
    bring_on(&r);
    rig_run(&r, 1900, true, true, 0, 5040, false);
    CHECK(!r.p.sensor_missing);
    rig_run(&r, 200, true, true, 0, 5040, false);
    CHECK(r.p.sensor_missing);
    CHECK(r.p.state == FP_PORT_ON); /* a warning, not a fault */
    rig_run(&r, 10, true, true, 80, 5000, false);
    CHECK(!r.p.sensor_missing);
}

/* ------------------------------------------------------------------------------------------- hub */
static fp_meas_t hub_meas(const fp_outputs_t *o, int32_t ma_a, int32_t ma_b, uint16_t bat_mv, int32_t bat_ma)
{
    fp_meas_t m = {.valid = true, .bat_mv = bat_mv, .bat_ma = bat_ma};
    const int32_t ma[2] = {ma_a, ma_b};
    for (int i = 0; i < 2; i++) {
        const bool on = o->rail_on && o->sw[i];
        m.port[i] = meas(on ? ma[i] : 0, on ? 5000 : 0);
    }
    return m;
}

static void test_hub_rail_sequencing(void)
{
    fp_hub_t h;
    fp_hub_init(&h, 3900);
    fp_schedule_t a = {.mode = FP_SCHED_PERIODIC, .priority = 1, .limit_ma = 200, .period_s = 600, .on_s = 60};
    CHECK(fp_hub_set_schedule(&h, 0, &a) == FP_OK);
    CHECK(fp_hub_set_schedule(&h, 2, &a) == FP_E_PORT);

    fp_outputs_t o = {0};
    uint32_t t = 0;
    fp_meas_t m = hub_meas(&o, 0, 0, 3900, 0);
    o = fp_hub_step(&h, t, 0, &m);
    CHECK(o.rail_on && !o.sw[0]); /* rail first */
    t += 1;
    m = hub_meas(&o, 0, 0, 3900, 0);
    o = fp_hub_step(&h, t, 0, &m);
    CHECK(o.rail_on && !o.sw[0]); /* still settling (5 ms) */
    t = 10;
    m = hub_meas(&o, 0, 0, 3900, 0);
    o = fp_hub_step(&h, t, 0, &m);
    CHECK(o.rail_on && o.sw[0] && !o.sw[1]);
    CHECK(o.fast_sampling);
    CHECK(fp_hub_sleep_ms(&h, t, 0, 60000) == 10);

    /* end of window: switch and rail drop together */
    for (; t < 61000; t += 10) {
        m = hub_meas(&o, 120, 0, 3880, 200);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(!o.rail_on && !o.sw[0] && !o.fast_sampling);
    CHECK(h.port[0].sessions == 1);
    /* idle: sleeps until the next window, 540 s away */
    const uint32_t s = fp_hub_sleep_ms(&h, 61000, 61, 3600000);
    CHECK(s == 539000);
    CHECK(fp_hub_sleep_ms(&h, 61000, 61, 60000) == 60000); /* capped by the battery sampling interval */
    /* energy: about 120 mA at 5 V for 60 s = 10 mWh */
    const uint32_t mwh = fp_energy_port_mwh(&h.energy, 0);
    CHECK(mwh >= 9 && mwh <= 10);
}

static void test_hub_manual_power(void)
{
    fp_hub_t h;
    fp_hub_init(&h, 3900);
    fp_outputs_t o = {0};
    fp_hub_power_now(&h, 1, 0, 2);
    uint32_t t = 0;
    bool seen_on = false;
    for (; t <= 2500; t += 10) {
        const fp_meas_t m = hub_meas(&o, 0, 60, 3900, 100);
        o = fp_hub_step(&h, t, 0, &m);
        seen_on = seen_on || o.sw[1];
    }
    CHECK(seen_on);
    CHECK(!o.sw[1] && !o.rail_on);
    CHECK(h.manual_until_ms[1] == 0);
}

static void test_hub_shedding_by_soc(void)
{
    fp_hub_t h;
    fp_hub_init(&h, 3730); /* 20 % state of charge, voltage still a healthy-looking 3.73 V */
    fp_schedule_t crit = {.mode = FP_SCHED_ALWAYS, .priority = 0, .limit_ma = 200};
    fp_schedule_t norm = {.mode = FP_SCHED_ALWAYS, .priority = 1, .limit_ma = 200};
    fp_hub_set_schedule(&h, 0, &crit);
    fp_hub_set_schedule(&h, 1, &norm);
    CHECK(fp_soc_percent(&h.energy) == 20);
    fp_outputs_t o = {0};
    uint32_t t = 0;
    for (; t < 12000; t += 10) {
        const fp_meas_t m = hub_meas(&o, 100, 100, 3730, 50);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 1); /* below 25 %: the voltage alone would never have shed */
    CHECK(o.sw[0] && !o.sw[1]);

    /* charging lifts the SoC, but restore needs 25 % + 5 % */
    h.energy.soc_anchor_permille = 280;
    h.energy.charge_at_anchor_ua_ms = h.energy.charge_ua_ms;
    for (uint32_t e = 0; e < 70000; e += 10, t += 10) {
        const fp_meas_t m = hub_meas(&o, 100, 0, 3800, 0);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 1);
    h.energy.soc_anchor_permille = 320;
    h.energy.charge_at_anchor_ua_ms = h.energy.charge_ua_ms;
    for (uint32_t e = 0; e < 70000; e += 10, t += 10) {
        const fp_meas_t m = hub_meas(&o, 100, 0, 3800, 0);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 0 && o.sw[1]);
}

static void test_hub_load_shedding(void)
{
    fp_hub_t h;
    fp_hub_init(&h, 3900); /* healthy charge: this test exercises the voltage backstop */
    fp_schedule_t crit = {.mode = FP_SCHED_ALWAYS, .priority = 0, .limit_ma = 200};
    fp_schedule_t norm = {.mode = FP_SCHED_ALWAYS, .priority = 1, .limit_ma = 200};
    fp_hub_set_schedule(&h, 0, &crit);
    fp_hub_set_schedule(&h, 1, &norm);

    fp_outputs_t o = {0};
    uint32_t t = 0;
    for (; t < 1000; t += 10) {
        const fp_meas_t m = hub_meas(&o, 100, 100, 3700, 300);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(o.sw[0] && o.sw[1]);

    /* a 3 s dip (sensor burst) does not shed: confirmation takes 10 s */
    for (uint32_t e = 0; e < 3000; e += 10, t += 10) {
        const fp_meas_t m = hub_meas(&o, 100, 100, 3400, 300);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 0 && o.sw[1]);

    /* IR compensation: 3.40 V under 300 mA through 120 mOhm reads as 3.436 V, still below 3.45 V */
    for (uint32_t e = 0; e < 11000; e += 10, t += 10) {
        const fp_meas_t m = hub_meas(&o, 100, 100, 3400, 300);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 1);
    CHECK(o.sw[0] && !o.sw[1]); /* the normal-priority port goes first */

    for (uint32_t e = 0; e < 11000; e += 10, t += 10) {
        const fp_meas_t m = hub_meas(&o, 100, 0, 3250, 150);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 2);
    CHECK(!o.sw[0] && !o.sw[1] && !o.rail_on);

    /* sun comes up: needs threshold + 150 mV for 60 s, one level at a time */
    for (uint32_t e = 0; e < 30000; e += 10, t += 10) {
        const fp_meas_t m = hub_meas(&o, 0, 0, 3470, -200);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 2);
    for (uint32_t e = 0; e < 40000; e += 10, t += 10) {
        const fp_meas_t m = hub_meas(&o, 0, 0, 3470, -200);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 2); /* 3.47 V - 0.024 V IR = 3.446 V: not above 3.30 + 0.15 V... */
    for (uint32_t e = 0; e < 61000; e += 10, t += 10) {
        const fp_meas_t m = hub_meas(&o, 0, 0, 3500, -200);
        o = fp_hub_step(&h, t, t / 1000, &m);
    }
    CHECK(h.shed_level == 1); /* ...3.476 V is */
    CHECK(o.sw[0] && !o.sw[1]);
}

/* ------------------------------------------------------------------------------------------- battery */
static void test_ocv_and_soc(void)
{
    CHECK(fp_ocv_to_soc_permille(3000) == 0);
    CHECK(fp_ocv_to_soc_permille(4250) == 1000);
    CHECK(fp_ocv_to_soc_permille(3840) == 500);
    int32_t prev = -1;
    for (uint16_t mv = 3200; mv <= 4250; mv += 5) {
        const int32_t s = fp_ocv_to_soc_permille(mv);
        CHECK(s >= prev);
        prev = s;
    }
    for (int32_t pm = 0; pm <= 1000; pm += 25) {
        const int32_t back = fp_ocv_to_soc_permille(fp_soc_permille_to_ocv(pm));
        CHECK(back >= pm - 2 && back <= pm + 2);
    }
}

static void test_coulomb_counting(void)
{
    fp_batt_cfg_t c;
    fp_batt_cfg_default(&c); /* 2000 mAh */
    fp_energy_t e;
    fp_energy_init(&e, &c, 4200);
    CHECK(e.soc_permille == 1000);
    const fp_port_meas_t pm[2] = {meas(0, 0), meas(0, 0)};
    const bool on[2] = {false, false};
    for (int k = 0; k < 3600; k++) { /* 200 mA for one hour = 200 mAh = 10 % */
        fp_energy_update(&e, &c, 1000, pm, on, 200, 3900);
    }
    CHECK(e.soc_permille == 900);
    CHECK(fp_soc_percent(&e) == 90);
    CHECK(e.charge_ua_ms == 200LL * 1000 * 3600 * 1000);

    /* the average is a true running mean from the first sample: no slow start */
    CHECK(e.avg_ua_q16 / 65536 == 200000);
    CHECK(fp_runtime_hours(&e, &c) == 8); /* (90 % - 10 % reserve) x 2000 mAh / 200 mA */
    /* six more hours: SoC 30 %, 400 mAh above the reserve, still 200 mA */
    for (int k = 0; k < 6 * 3600 * 4; k++) {
        fp_energy_update(&e, &c, 250, pm, on, 200, 3900);
    }
    CHECK(fp_runtime_hours(&e, &c) == 2);

    /* rest for 30 min: re-anchored on the open-circuit voltage */
    for (int k = 0; k < 1800; k++) {
        fp_energy_update(&e, &c, 1000, pm, on, 1, 3840);
    }
    CHECK(e.anchored);
    CHECK(e.soc_permille == 500);

    /* charging: negative current, runtime reports "charging" once the average turns negative */
    for (int k = 0; k < 24 * 3600; k++) {
        fp_energy_update(&e, &c, 1000, pm, on, -300, 4000);
    }
    CHECK(fp_runtime_hours(&e, &c) == FP_RUNTIME_CHARGING);
    CHECK(e.soc_permille == 1000);
}

/* ------------------------------------------------------------------------------------------- INA3221 */
static void test_ina3221(void)
{
    /* all channels, 16 averages, 1.1 ms conversions, continuous: 0x7527 */
    CHECK(fp_ina_config(7, 2, 4, 4, FP_INA_MODE_CONT_SHUNT_BUS) == 0x7527);
    CHECK(fp_ina_config(4, 0, 0, 0, FP_INA_MODE_SINGLE_SHUNT_BUS) == 0x1003);
    CHECK(fp_ina_shunt_uv(0x0008) == 40);
    CHECK(fp_ina_shunt_uv(0x7FF8) == 163800);
    CHECK(fp_ina_shunt_uv(0xFFF8) == -40);
    CHECK(fp_ina_shunt_uv(0x8000) == -163840);
    CHECK(fp_ina_bus_mv(0x0FA0) == 4000);
    CHECK(fp_ina_bus_mv(0x8000) == 0);
    CHECK(fp_ina_current_ma(12000, 100) == 120);
    CHECK(fp_ina_current_ma(-16000, 50) == -320);
    CHECK(fp_ina_current_ma(100, 0) == 0);
    CHECK(fp_ina_crit_limit_raw(200, 100) == (500 << 3)); /* 20 mV = 500 counts */
    CHECK(fp_ina_crit_limit_raw(60000, 100) == 0x7FF8);
    CHECK(FP_INA_REG_SHUNT(2) == 0x05 && FP_INA_REG_BUS(2) == 0x06 && FP_INA_REG_CRIT(1) == 0x09);
    CHECK(FP_INA_MASK_CF(0) == (1u << 9) && FP_INA_MASK_CF(2) == (1u << 7));
}

/* ------------------------------------------------------------------------------------------- protocol */
static void test_protocol(void)
{
    uint8_t buf[64];
    fp_schedule_t s = {.mode = FP_SCHED_PERIODIC, .priority = 0, .limit_ma = 180, .period_s = 900, .on_s = 120, .offset_s = 300};
    CHECK(fp_encode_schedule(1, &s, buf, sizeof buf) == FP_SCHED_PKT_LEN);
    unsigned port = 9;
    fp_schedule_t back;
    CHECK(fp_decode_schedule(buf, FP_SCHED_PKT_LEN, &port, &back) == FP_OK);
    CHECK(port == 1 && memcmp(&s, &back, sizeof s) == 0);
    CHECK(fp_decode_schedule(buf, FP_SCHED_PKT_LEN - 1, &port, &back) == FP_E_LENGTH);
    buf[0] = 2;
    CHECK(fp_decode_schedule(buf, FP_SCHED_PKT_LEN, &port, &back) == FP_E_PORT);
    buf[0] = 0;
    buf[12] = 0x01; /* on_s now 2^24 + 120 s, longer than the period */
    CHECK(fp_decode_schedule(buf, FP_SCHED_PKT_LEN, &port, &back) == FP_E_ON_TIME);

    fp_cmd_t c;
    const uint8_t pn[] = {1, 0, 0x2C, 0x01};
    CHECK(fp_decode_command(pn, sizeof pn, &c) == FP_OK && c.port == 0 && c.seconds == 300);
    const uint8_t clk[] = {3, 0x80, 0x51, 0x01, 0x00};
    CHECK(fp_decode_command(clk, sizeof clk, &c) == FP_OK && c.clock_s == 86400);
    const uint8_t badport[] = {2, 5};
    CHECK(fp_decode_command(badport, sizeof badport, &c) == FP_E_PORT);
    const uint8_t badop[] = {9};
    CHECK(fp_decode_command(badop, sizeof badop, &c) == FP_E_OPCODE);
    const uint8_t shortcmd[] = {1, 0};
    CHECK(fp_decode_command(shortcmd, sizeof shortcmd, &c) == FP_E_LENGTH);

    fp_hub_t h;
    fp_hub_init(&h, 3840);
    h.rail_on = true;
    h.shed_level = 1;
    h.port[0].state = FP_PORT_ON;
    h.port[0].switch_closed = true;
    h.port[1].state = FP_PORT_BACKOFF;
    h.port[1].last_fault = FP_FAULT_ALERT;
    h.port[1].consecutive_faults = 3;
    fp_meas_t m = {.valid = true, .bat_mv = 3812, .bat_ma = -150};
    m.port[0] = meas(123, 5010);
    m.port[1] = meas(0, 0);
    CHECK(fp_encode_telemetry(&h, 7200, &m, buf, sizeof buf) == FP_TELEMETRY_LEN);
    CHECK(buf[0] == FP_PROTO_VERSION);
    CHECK(buf[1] == (FP_FLAG_RAIL | FP_FLAG_CHARGING | FP_FLAG_SHED_NORMAL));
    CHECK((buf[2] | buf[3] << 8) == 7200);
    CHECK((buf[6] | buf[7] << 8) == 3812);
    CHECK((int16_t)(buf[8] | buf[9] << 8) == -150);
    CHECK(buf[10] == 50);
    CHECK(buf[13] == FP_PORT_ON && (buf[16] | buf[17] << 8) == 5010 && (buf[18] | buf[19] << 8) == 123);
    CHECK(buf[24] == FP_PORT_BACKOFF && buf[25] == FP_FAULT_ALERT && (buf[26] >> 4) == 3);
    CHECK(fp_encode_telemetry(&h, 0, &m, buf, 10) == 0);
}

int main(void)
{
    test_schedule();
    test_port_start_sequence();
    test_port_overcurrent_persistence();
    test_port_alert_and_latch();
    test_port_backoff_and_lockout();
    test_port_clean_window_resets_faults();
    test_port_sensor_missing();
    test_hub_rail_sequencing();
    test_hub_manual_power();
    test_hub_shedding_by_soc();
    test_hub_load_shedding();
    test_ocv_and_soc();
    test_coulomb_counting();
    test_ina3221();
    test_protocol();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
