/**
 * Hardware-in-the-loop style simulator: the unmodified hub core (the same C
 * files the firmware links) runs against models of the power stage.
 *
 *   cell       2000 mAh Li-ion, open-circuit voltage table + 120 mOhm
 *   charger    TP4586 linear charger fed by a 5 V / 2 W solar panel:
 *              trickle below 2.9 V, 500 mA constant current (RPROG = 2 kOhm),
 *              constant voltage at 4.2 V, terminates at IBAT/5, recharges at 4.05 V
 *   boost      5.05 V, 88 % efficient, 0.9 Ohm output switch per channel,
 *              per-output latch above 250 mA for 8 ms (datasheet values)
 *   INA3221    0.4 mA / 0.8 mA / 8 mV quantisation; critical alert when a
 *              ~3 ms conversion average exceeds 1.25 x the port limit
 *   loads      port A: air-quality sensor, 350 mA inrush for 3 ms, 140 mA heater
 *              port B: logger + radio, 70 mA with 190 mA bursts (300 ms every 5 s)
 *   standby    nRF52840 + 1 s BLE advertising 12 uA, INA3221 0.5 uA,
 *              TP4586 0.8 uA; while a port runs: boost 1.2 mA, INA3221 0.35 mA,
 *              10 ms supervision 0.3 mA
 *
 * The firmware loop is reproduced exactly: step, apply outputs, then sleep for
 * fp_hub_sleep_ms() or until the alert pin fires.
 *
 *   hub_sim deploy  > deploy.csv     96 h field deployment, sun / overcast / storm / sun
 *   hub_sim nosun   > nosun.csv      runtime-estimate accuracy, no charging at all
 *   hub_sim cycle   > cycle.csv      one power-up, 1 ms resolution
 *   hub_sim faults  > faults.csv     stalled heater, then a hard short, on port B
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/fp_core.h"

#define PI 3.14159265358979

/* ---------------------------------------------------------------------------------------- models */
typedef struct {
    double charge_mah; /* charge held */
    double cap_mah;
    double r_ohm;
    bool chg_done;
} cell_t;

static double cell_ocv(const cell_t *c)
{
    const double pm = 1000.0 * c->charge_mah / c->cap_mah;
    return fp_soc_permille_to_ocv((int32_t)lround(pm)) / 1000.0;
}

typedef enum { LOAD_AIR, LOAD_LOGGER, LOAD_STALL, LOAD_SHORT } load_kind_t;

typedef struct {
    load_kind_t kind;
    double t_on_ms;  /* time since the port's voltage came up */
    bool latched;    /* TP4586 output latch */
    double over_ms;  /* time above 250 mA */
    double avg_ma;   /* ~3 ms conversion average seen by the INA3221 */
    double ma, v;
} port_model_t;

static double load_current(const port_model_t *p, double t_abs_ms)
{
    const double t = p->t_on_ms;
    switch (p->kind) {
    case LOAD_AIR:
        return t < 3.0 ? 350.0 : 140.0;
    case LOAD_LOGGER: {
        const double phase = fmod(t_abs_ms, 5000.0);
        return t < 2.0 ? 260.0 : (phase < 300.0 ? 190.0 : 70.0);
    }
    case LOAD_STALL:
        return t < 3.0 ? 350.0 : 225.0; /* heater stalls: above the 200 mA limit, below the 250 mA alert */
    case LOAD_SHORT:
    default:
        return 1200.0;
    }
}

typedef struct {
    double v_sun_peak_ma;
    double day_factor[8];
} solar_t;

static double solar_ma(const solar_t *s, double t_h)
{
    const int day = (int)(t_h / 24.0);
    const double h = fmod(t_h, 24.0);
    if (h < 6.0 || h > 18.0 || day >= 8) {
        return 0.0;
    }
    const double x = sin(PI * (h - 6.0) / 12.0);
    return s->v_sun_peak_ma * x * x * s->day_factor[day];
}

/* TP4586 linear charger, current into the cell (mA) */
static double charger_ma(cell_t *c, double avail_ma)
{
    const double ocv = cell_ocv(c);
    if (avail_ma <= 0.0) {
        return 0.0;
    }
    if (c->chg_done) {
        if (ocv > 4.05) {
            return 0.0;
        }
        c->chg_done = false;
    }
    double i = ocv < 2.9 ? 50.0 : 500.0;
    const double cv = (4.2 - ocv) / 0.15 * 1000.0; /* constant-voltage taper */
    if (cv < i) {
        i = cv < 0.0 ? 0.0 : cv;
    }
    if (i > avail_ma) {
        i = avail_ma;
    }
    if (ocv > 4.1 && i < 100.0 && avail_ma >= 100.0) {
        c->chg_done = true; /* termination at IBAT / 5 */
        return 0.0;
    }
    return i;
}

/* ---------------------------------------------------------------------------------------- simulator */
typedef struct {
    fp_hub_t hub;
    cell_t cell;
    port_model_t port[2];
    solar_t sun;
    fp_outputs_t out;
    double t_ms;
    double bat_ma;     /* + = discharge, last physics step */
    double chg_ma;
    double sun_ma;
    unsigned rng;
} sim_t;

static double noise(sim_t *s, double amp)
{
    s->rng = s->rng * 1103515245u + 12345u;
    return amp * (((s->rng >> 8) & 0xFFFF) / 32768.0 - 1.0);
}

static int32_t quant(double v, double lsb)
{
    return (int32_t)(lsb * floor(v / lsb + 0.5));
}

static void sim_init(sim_t *s, double soc0, load_kind_t a, load_kind_t b)
{
    memset(s, 0, sizeof *s);
    s->cell.cap_mah = 2000.0;
    s->cell.r_ohm = 0.12;
    s->cell.charge_mah = soc0 * s->cell.cap_mah;
    s->port[0].kind = a;
    s->port[1].kind = b;
    s->rng = 12345u;
    fp_hub_init(&s->hub, (uint16_t)lround(cell_ocv(&s->cell) * 1000.0));
}

/* advance the physics by dt_ms with the current outputs */
static void physics(sim_t *s, double dt_ms)
{
    double load_w = 0.0;
    const double t_h = s->t_ms / 3.6e6;
    for (int i = 0; i < 2; i++) {
        port_model_t *p = &s->port[i];
        const bool powered = s->out.rail_on && s->out.sw[i] && !p->latched;
        if (!(s->out.rail_on && s->out.sw[i])) {
            p->latched = false; /* opening the switch removes the load and re-arms the TP4586 output */
            p->over_ms = 0.0;
        }
        if (powered) {
            p->t_on_ms += dt_ms;
            double i_ma = load_current(p, s->t_ms);
            i_ma += noise(s, i_ma * 0.02);
            p->over_ms = i_ma > 250.0 ? p->over_ms + dt_ms : 0.0;
            if (p->over_ms >= 8.0) {
                p->latched = true;
                i_ma = 0.0;
            }
            p->ma = i_ma;
            p->v = p->latched ? 0.0 : 5.05 - i_ma / 1000.0 * (0.9 + 0.1 + 0.05);
        } else {
            p->t_on_ms = 0.0;
            p->ma = 0.0;
            p->v = 0.0;
        }
        const double k = dt_ms >= 3.0 ? 1.0 : dt_ms / 3.0;
        p->avg_ma += (p->ma - p->avg_ma) * k;
        load_w += p->v * p->ma / 1000.0;
    }
    const double vbat = cell_ocv(&s->cell);
    double q_ma = 0.0123;
    if (s->out.rail_on) {
        q_ma += 1.2 + 0.35 + 0.3;
    }
    const double boost_ma = load_w / (0.88 * vbat) * 1000.0;
    s->sun_ma = solar_ma(&s->sun, t_h);
    s->chg_ma = charger_ma(&s->cell, s->sun_ma);
    s->bat_ma = boost_ma + q_ma - s->chg_ma;
    s->cell.charge_mah -= s->bat_ma * dt_ms / 3.6e6;
    if (s->cell.charge_mah < 0.0) {
        s->cell.charge_mah = 0.0;
    }
    if (s->cell.charge_mah > s->cell.cap_mah) {
        s->cell.charge_mah = s->cell.cap_mah;
    }
    s->t_ms += dt_ms;
}

static fp_meas_t measure(sim_t *s)
{
    fp_meas_t m = {.valid = true};
    const double vt = cell_ocv(&s->cell) - s->bat_ma / 1000.0 * s->cell.r_ohm;
    m.bat_mv = (uint16_t)quant(vt * 1000.0, 8.0);
    m.bat_ma = quant(s->bat_ma + noise(s, 0.5), 0.8);
    for (int i = 0; i < 2; i++) {
        m.port[i].valid = true;
        m.port[i].ma = quant(s->port[i].ma, 0.4);
        m.port[i].mv = (uint16_t)quant(s->port[i].v * 1000.0, 8.0);
        const uint16_t lim = s->hub.sched[i].limit_ma;
        m.alert[i] = s->out.fast_sampling && s->port[i].avg_ma > lim * 1.25;
    }
    return m;
}

/* one firmware loop iteration; returns the sleep time */
static double fw_step(sim_t *s)
{
    const uint32_t now = (uint32_t)llround(s->t_ms);
    const fp_meas_t m = measure(s);
    s->out = fp_hub_step(&s->hub, now, now / 1000u, &m);
    const uint32_t sl = fp_hub_sleep_ms(&s->hub, now, now / 1000u, 60000u);
    return sl == 0u ? 1.0 : (double)sl;
}

/* run until t_end_ms; the callback sees the state after every physics step */
typedef void (*probe_fn)(sim_t *s, void *ctx);

static double idle_step_ms = 1000.0; /* physics step while nothing is powered */

static void run(sim_t *s, double t_end_ms, probe_fn probe, void *ctx)
{
    double next_fw = s->t_ms;
    while (s->t_ms < t_end_ms) {
        if (s->t_ms >= next_fw) {
            next_fw = s->t_ms + fw_step(s);
        }
        /* fine physics while anything is powered, 1 s otherwise */
        const double dt = s->out.rail_on ? 1.0 : (next_fw - s->t_ms < idle_step_ms ? next_fw - s->t_ms : idle_step_ms);
        physics(s, dt > 0.0 ? dt : 1.0);
        /* the INA3221 alert pin wakes the firmware immediately */
        if (s->out.fast_sampling) {
            for (int i = 0; i < 2; i++) {
                if (s->port[i].avg_ma > s->hub.sched[i].limit_ma * 1.25 && s->hub.port[i].state == FP_PORT_ON) {
                    next_fw = s->t_ms;
                }
            }
        }
        if (probe) {
            probe(s, ctx);
        }
    }
}

static void default_schedules(sim_t *s)
{
    const fp_schedule_t a = {.mode = FP_SCHED_PERIODIC, .priority = 1, .limit_ma = 200, .period_s = 600, .on_s = 60};
    const fp_schedule_t b = {.mode = FP_SCHED_PERIODIC, .priority = 0, .limit_ma = 200, .period_s = 900, .on_s = 120,
                             .offset_s = 300};
    fp_hub_set_schedule(&s->hub, 0, &a);
    fp_hub_set_schedule(&s->hub, 1, &b);
}

/* ---------------------------------------------------------------------------------------- scenarios */
typedef struct {
    double next_ms;
    double on_ms[2];
    double last_ms;
    double sum_bat, sum_chg, sum_sun;
    double n;
} minute_ctx_t;

static void probe_minute(sim_t *s, void *vctx)
{
    minute_ctx_t *c = vctx;
    const double dt = s->t_ms - c->last_ms;
    c->last_ms = s->t_ms;
    for (int i = 0; i < 2; i++) {
        if (s->out.sw[i] && s->out.rail_on) {
            c->on_ms[i] += dt;
        }
    }
    c->sum_bat += s->bat_ma * dt;
    c->sum_chg += s->chg_ma * dt;
    c->sum_sun += s->sun_ma * dt;
    c->n += dt;
    if (s->t_ms >= c->next_ms) {
        const double vt = cell_ocv(&s->cell) - s->bat_ma / 1000.0 * s->cell.r_ohm;
        printf("%.4f,%.0f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%.3f,%u,%u,%u,%u,%u,%u\n", s->t_ms / 3.6e6, vt * 1000.0,
               cell_ocv(&s->cell) * 1000.0, 100.0 * s->cell.charge_mah / s->cell.cap_mah,
               s->hub.energy.soc_permille / 10.0, c->sum_bat / c->n, c->sum_chg / c->n, c->sum_sun / c->n,
               c->on_ms[0] / c->n, c->on_ms[1] / c->n, s->hub.shed_level, fp_runtime_hours(&s->hub.energy, &s->hub.batt_cfg),
               fp_energy_port_mwh(&s->hub.energy, 0), fp_energy_port_mwh(&s->hub.energy, 1), s->hub.port[0].sessions,
               s->hub.port[1].sessions);
        c->next_ms += 60000.0;
        c->on_ms[0] = c->on_ms[1] = 0.0;
        c->sum_bat = c->sum_chg = c->sum_sun = c->n = 0.0;
    }
}

static const char *minute_header =
    "t_h,bat_mv,ocv_mv,soc_true,soc_est,bat_ma,chg_ma,sun_ma,duty_a,duty_b,shed,runtime_h,mwh_a,mwh_b,sessions_a,sessions_b";

static void scenario_deploy(void)
{
    static sim_t s;
    sim_init(&s, 0.55, LOAD_AIR, LOAD_LOGGER);
    default_schedules(&s);
    s.sun.v_sun_peak_ma = 400.0;
    const double days[4] = {1.0, 0.08, 0.02, 1.0}; /* sunny, overcast, storm, sunny */
    memcpy(s.sun.day_factor, days, sizeof days);
    minute_ctx_t c = {.next_ms = 60000.0};
    puts(minute_header);
    run(&s, 96.0 * 3.6e6, probe_minute, &c);
}

static void scenario_nosun(void)
{
    static sim_t s;
    sim_init(&s, 1.0, LOAD_AIR, LOAD_LOGGER);
    default_schedules(&s);
    minute_ctx_t c = {.next_ms = 60000.0};
    puts(minute_header);
    /* until both ports are shed (the cell would otherwise be damaged) */
    while (s.hub.shed_level < 2 && s.t_ms < 200.0 * 3.6e6) {
        run(&s, s.t_ms + 3.6e6, probe_minute, &c);
    }
}

typedef struct {
    double from_ms, to_ms;
} window_ctx_t;

static void probe_fine(sim_t *s, void *vctx)
{
    const window_ctx_t *w = vctx;
    if (s->t_ms < w->from_ms || s->t_ms > w->to_ms) {
        return;
    }
    printf("%.0f,%d,%d,%.1f,%.0f,%u,%d,%d,%.1f,%.0f,%u\n", s->t_ms - w->from_ms, s->out.rail_on, s->out.sw[0],
           s->port[0].ma, s->port[0].v * 1000.0, s->hub.port[0].state, s->port[0].latched, s->out.sw[1], s->port[1].ma,
           s->port[1].v * 1000.0, s->hub.port[1].state);
}

static void scenario_cycle(void)
{
    static sim_t s;
    sim_init(&s, 0.8, LOAD_AIR, LOAD_LOGGER);
    default_schedules(&s);
    window_ctx_t w = {.from_ms = 600000.0 - 20.0, .to_ms = 600000.0 + 180.0};
    puts("t_ms,rail,sw_a,ma_a,mv_a,state_a,latch_a,sw_b,ma_b,mv_b,state_b");
    run(&s, 600000.0 - 25.0, NULL, NULL);
    run(&s, 600000.0 + 200.0, probe_fine, &w);
}

typedef struct {
    double next_ms;
    uint8_t prev_a, prev_b;
} faults_ctx_t;

static void probe_faults(sim_t *s, void *vctx)
{
    faults_ctx_t *c = vctx;
    /* every 50 ms, plus every 1 ms around a trip so the edges are visible */
    const bool busy = s->out.rail_on && (s->hub.port[1].state == FP_PORT_INRUSH || s->port[1].ma > 200.0);
    const bool changed = s->hub.port[0].state != c->prev_a || s->hub.port[1].state != c->prev_b;
    c->prev_a = s->hub.port[0].state;
    c->prev_b = s->hub.port[1].state;
    if (s->t_ms >= c->next_ms || busy || changed) {
        printf("%.3f,%u,%.1f,%u,%.1f,%u,%u,%d,%u\n", s->t_ms / 1000.0, s->hub.port[0].state, s->port[0].ma,
               s->hub.port[1].state, s->port[1].ma, s->hub.port[1].last_fault, s->hub.port[1].consecutive_faults,
               s->port[1].latched, s->hub.port[1].faults_total);
        c->next_ms = s->t_ms + 50.0;
    }
}

static void scenario_faults(void)
{
    static sim_t s;
    sim_init(&s, 0.8, LOAD_AIR, LOAD_LOGGER);
    const fp_schedule_t a = {.mode = FP_SCHED_PERIODIC, .priority = 1, .limit_ma = 200, .period_s = 60, .on_s = 20};
    const fp_schedule_t b = {.mode = FP_SCHED_ALWAYS, .priority = 0, .limit_ma = 200};
    fp_hub_set_schedule(&s.hub, 0, &a);
    fp_hub_set_schedule(&s.hub, 1, &b);
    faults_ctx_t c = {0};
    idle_step_ms = 10.0;
    puts("t_s,state_a,ma_a,state_b,ma_b,fault_b,consec_b,latch_b,faults_total_b");
    run(&s, 20000.0, probe_faults, &c);      /* healthy */
    s.port[1].kind = LOAD_STALL;             /* t = 20 s: heater stalls at 225 mA */
    run(&s, 60000.0, probe_faults, &c);
    s.port[1].kind = LOAD_SHORT;             /* t = 60 s: cable crushed, hard short */
    run(&s, 400000.0, probe_faults, &c);
}

int main(int argc, char **argv)
{
    const char *which = argc > 1 ? argv[1] : "deploy";
    if (strcmp(which, "deploy") == 0) {
        scenario_deploy();
    } else if (strcmp(which, "nosun") == 0) {
        scenario_nosun();
    } else if (strcmp(which, "cycle") == 0) {
        scenario_cycle();
    } else if (strcmp(which, "faults") == 0) {
        scenario_faults();
    } else {
        fprintf(stderr, "usage: hub_sim deploy|nosun|cycle|faults\n");
        return 2;
    }
    return 0;
}
