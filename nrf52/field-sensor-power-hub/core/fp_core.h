/**
 * FieldPower hub core: portable C99, no RTOS and no hardware access.
 *
 * Everything that decides *what* the hub does lives here: port schedules,
 * the per-port supervisor (rail wait, inrush blanking, current limit,
 * upstream-latch detection, exponential back-off, lockout), battery load
 * shedding, energy and charge accounting, state of charge, runtime
 * estimation, INA3221 register maths and the BLE packet format.
 * The Zephyr application only moves numbers between this core and the
 * hardware, so every rule below is exercised by the host tests and by the
 * multi-day simulator.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#ifndef FP_CORE_H
#define FP_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FP_PORT_COUNT 2u
#define FP_NEVER UINT32_MAX

/* ======================================================================== schedules */
typedef enum {
    FP_SCHED_OFF = 0,      /* port never powered by the schedule */
    FP_SCHED_ALWAYS = 1,   /* powered continuously */
    FP_SCHED_PERIODIC = 2, /* on for on_s seconds every period_s, shifted by offset_s */
} fp_sched_mode_t;

typedef struct {
    uint8_t mode;          /* fp_sched_mode_t */
    uint8_t priority;      /* 0 = critical (shed last), 1 = normal (shed first) */
    uint16_t limit_ma;     /* software current limit for this port */
    uint32_t period_s;
    uint32_t on_s;
    uint32_t offset_s;
} fp_schedule_t;

enum {
    FP_OK = 0,
    FP_E_MODE = -1,
    FP_E_PERIOD = -2,
    FP_E_ON_TIME = -3,
    FP_E_OFFSET = -4,
    FP_E_LIMIT = -5,
    FP_E_PRIORITY = -6,
    FP_E_LENGTH = -7,
    FP_E_PORT = -8,
    FP_E_OPCODE = -9,
};

#define FP_SCHED_MIN_PERIOD_S 10u
#define FP_SCHED_MAX_PERIOD_S 86400u
#define FP_LIMIT_MIN_MA 10u
#define FP_LIMIT_MAX_MA 240u /* stays below the TP4586's own 250 mA output latch */

int fp_sched_validate(const fp_schedule_t *s);
bool fp_sched_wants_on(const fp_schedule_t *s, uint32_t clock_s);
/* Seconds until fp_sched_wants_on() changes value; FP_NEVER if it never does. */
uint32_t fp_sched_next_edge_s(const fp_schedule_t *s, uint32_t clock_s);

/* ======================================================================== port supervisor */
typedef struct {
    uint16_t inrush_ms;      /* current limit ignored right after the switch closes */
    uint16_t trip_ms;        /* over-limit must persist this long to trip */
    uint16_t open_ma;        /* below this, no sensor draws current */
    uint16_t open_ms;        /* ... for this long -> "sensor missing" warning */
    uint16_t latch_mv;       /* port voltage below this with no current -> upstream latch */
    uint16_t rail_settle_ms; /* boost converter settle time before a switch may close */
    uint16_t backoff_base_s; /* first retry delay; doubles on every consecutive fault */
    uint16_t backoff_max_s;
    uint8_t max_faults;      /* consecutive faults before the port locks out */
} fp_port_cfg_t;

typedef enum {
    FP_PORT_OFF = 0,
    FP_PORT_WAIT_RAIL,
    FP_PORT_INRUSH,
    FP_PORT_ON,
    FP_PORT_BACKOFF,
    FP_PORT_LOCKOUT,
} fp_port_state_t;

typedef enum {
    FP_FAULT_NONE = 0,
    FP_FAULT_OVERCURRENT,    /* software limit exceeded for trip_ms */
    FP_FAULT_ALERT,          /* INA3221 critical-alert pin (hardware comparator) */
    FP_FAULT_UPSTREAM_LATCH, /* boost output latched off by the TP4586 (short circuit) */
} fp_fault_t;

typedef struct {
    uint8_t state;           /* fp_port_state_t */
    uint8_t last_fault;      /* fp_fault_t */
    uint8_t consecutive_faults;
    bool switch_closed;
    bool sensor_missing;
    bool over_active;
    bool open_active;
    bool latch_active;
    uint32_t t_state_ms;
    uint32_t t_over_ms;
    uint32_t t_open_ms;
    uint32_t t_latch_ms;
    uint32_t retry_at_ms;
    uint32_t faults_total;
    uint32_t sessions;       /* completed on-windows without a fault */
} fp_port_t;

typedef struct {
    bool valid;
    int32_t ma;
    uint16_t mv;
} fp_port_meas_t;

void fp_port_cfg_default(fp_port_cfg_t *c);
void fp_port_init(fp_port_t *p);
/* One supervisor step. want_on: schedule/manual request after load shedding;
 * rail_ready: boost on and settled; alert: hardware critical alert for this port.
 * Returns true when the port's load switch must be closed. */
bool fp_port_step(fp_port_t *p, const fp_port_cfg_t *c, uint16_t limit_ma, uint32_t now_ms,
                  bool want_on, bool rail_ready, const fp_port_meas_t *m, bool alert);
bool fp_port_needs_rail(const fp_port_t *p);
void fp_port_clear_lockout(fp_port_t *p, uint32_t now_ms);
uint32_t fp_backoff_s(const fp_port_cfg_t *c, uint8_t consecutive_faults);
const char *fp_port_state_name(uint8_t state);

/* ======================================================================== battery */
typedef struct {
    uint16_t capacity_mah;
    /* Shedding is decided by state of charge first: a Li-ion voltage curve is
     * flat until the cell is nearly empty, so a voltage threshold alone fires
     * far too late. The voltage thresholds stay as a backstop for a wrong
     * SoC (e.g. an aged cell with less capacity than configured). */
    uint8_t shed_normal_soc; /* %, below this shed priority-1 ports */
    uint8_t shed_all_soc;    /* %, below this shed every port */
    uint8_t restore_hyst_soc;
    uint16_t shed_normal_mv; /* backstop voltage for stage 1 */
    uint16_t shed_all_mv;    /* backstop for stage 2, well above the TP4586's 2.80 V cut-off */
    uint16_t restore_hyst_mv;
    uint16_t shed_confirm_s; /* low condition must persist this long (ignores load dips) */
    uint16_t restore_confirm_s;
    uint16_t rest_ma;        /* |I| below this counts as resting */
    uint16_t rest_s;         /* resting this long -> SoC re-anchored to the open-circuit voltage */
    uint32_t avg_tau_s;      /* time constant of the average-current estimate */
    uint16_t r_int_mohm;     /* cell + wiring resistance, used to IR-compensate the shedding voltage */
} fp_batt_cfg_t;

typedef struct {
    int64_t port_uw_ms[FP_PORT_COUNT]; /* delivered energy, microwatt-milliseconds */
    int64_t charge_ua_ms;              /* coulomb counter, + = discharge */
    int32_t soc_permille;
    int32_t soc_anchor_permille;
    int64_t charge_at_anchor_ua_ms;
    int64_t avg_ua_q16;                /* low-pass of the net battery current in uA x 65536, + = discharge */
    uint32_t avg_age_ms;               /* history behind the average, saturates at the time constant */
    uint32_t t_rest_ms;
    bool resting;
    bool anchored;
} fp_energy_t;

void fp_batt_cfg_default(fp_batt_cfg_t *c);
void fp_energy_init(fp_energy_t *e, const fp_batt_cfg_t *c, uint16_t bat_mv);
/* Integrate one interval of dt_ms. bat_ma: + = discharge. */
void fp_energy_update(fp_energy_t *e, const fp_batt_cfg_t *c, uint32_t dt_ms, const fp_port_meas_t port[FP_PORT_COUNT],
                      const bool port_on[FP_PORT_COUNT], int32_t bat_ma, uint16_t bat_mv);
uint32_t fp_energy_port_mwh(const fp_energy_t *e, unsigned port);
uint8_t fp_soc_percent(const fp_energy_t *e);
/* Hours until the reserve (shed_all_soc) is reached at the average discharge;
 * FP_RUNTIME_CHARGING when the battery is net charging. */
#define FP_RUNTIME_CHARGING 0xFFFFu
uint16_t fp_runtime_hours(const fp_energy_t *e, const fp_batt_cfg_t *c);
/* Open-circuit voltage <-> state of charge for a generic Li-ion cell, per mille. */
int32_t fp_ocv_to_soc_permille(uint16_t mv);
uint16_t fp_soc_permille_to_ocv(int32_t permille);

/* ======================================================================== hub */
typedef struct {
    bool valid;
    fp_port_meas_t port[FP_PORT_COUNT];
    int32_t bat_ma; /* + = discharge */
    uint16_t bat_mv;
    bool alert[FP_PORT_COUNT];
} fp_meas_t;

typedef struct {
    bool rail_on;               /* TP4586: EN=L, COM=H when true; EN=H, COM=H (0 V, standby) when false */
    bool sw[FP_PORT_COUNT];     /* load switches */
    bool fast_sampling;         /* a port is powered: sample every tick and arm the alert pin */
} fp_outputs_t;

typedef struct {
    fp_schedule_t sched[FP_PORT_COUNT];
    fp_port_cfg_t port_cfg;
    fp_batt_cfg_t batt_cfg;
    fp_port_t port[FP_PORT_COUNT];
    fp_energy_t energy;
    uint32_t manual_until_ms[FP_PORT_COUNT];
    bool rail_on;
    uint32_t t_rail_on_ms;
    uint8_t shed_level;         /* 0 none, 1 normal ports shed, 2 all shed */
    uint32_t t_shed_cond_ms;
    uint8_t shed_cond_level;
    bool shed_cond_active;
    uint32_t last_step_ms;
    bool started;
} fp_hub_t;

void fp_hub_init(fp_hub_t *h, uint16_t bat_mv);
fp_outputs_t fp_hub_step(fp_hub_t *h, uint32_t now_ms, uint32_t clock_s, const fp_meas_t *m);
/* Longest time the application may sleep before the next step is needed. */
uint32_t fp_hub_sleep_ms(const fp_hub_t *h, uint32_t now_ms, uint32_t clock_s, uint32_t idle_ms);
void fp_hub_power_now(fp_hub_t *h, unsigned port, uint32_t now_ms, uint16_t seconds);
int fp_hub_set_schedule(fp_hub_t *h, unsigned port, const fp_schedule_t *s);

/* ======================================================================== INA3221 */
#define FP_INA_REG_CONFIG 0x00u
#define FP_INA_REG_SHUNT(ch) ((uint8_t)(0x01u + 2u * (ch)))   /* ch 0..2 */
#define FP_INA_REG_BUS(ch) ((uint8_t)(0x02u + 2u * (ch)))
#define FP_INA_REG_CRIT(ch) ((uint8_t)(0x07u + 2u * (ch)))
#define FP_INA_REG_MASK 0x0Fu
#define FP_INA_REG_MANUF 0xFEu
#define FP_INA_REG_DIE 0xFFu
#define FP_INA_MANUF_ID 0x5449u /* "TI" */
#define FP_INA_DIE_ID 0x3220u

#define FP_INA_MODE_POWER_DOWN 0u
#define FP_INA_MODE_SINGLE_SHUNT_BUS 3u
#define FP_INA_MODE_CONT_SHUNT_BUS 7u
#define FP_INA_MASK_CVRF (1u << 0)
#define FP_INA_MASK_CF(ch) (1u << (9u - (ch)))

uint16_t fp_ina_config(uint8_t ch_mask, uint8_t avg_code, uint8_t vbus_ct, uint8_t vsh_ct, uint8_t mode);
int32_t fp_ina_shunt_uv(uint16_t raw);
uint16_t fp_ina_bus_mv(uint16_t raw);
int32_t fp_ina_current_ma(int32_t shunt_uv, uint16_t rshunt_mohm);
uint16_t fp_ina_crit_limit_raw(uint16_t limit_ma, uint16_t rshunt_mohm);

/* ======================================================================== BLE packets */
#define FP_PROTO_VERSION 1u
#define FP_TELEMETRY_LEN 36u
#define FP_SCHED_PKT_LEN 17u
#define FP_FLAG_RAIL (1u << 0)
#define FP_FLAG_CHARGING (1u << 1)
#define FP_FLAG_SHED_NORMAL (1u << 2)
#define FP_FLAG_SHED_ALL (1u << 3)
#define FP_PFLAG_SENSOR_MISSING (1u << 0)

enum { FP_CMD_POWER_NOW = 1, FP_CMD_CLEAR_LOCKOUT = 2, FP_CMD_SET_CLOCK = 3, FP_CMD_RESET_ENERGY = 4 };

typedef struct {
    uint8_t opcode;
    uint8_t port;
    uint16_t seconds;
    uint32_t clock_s;
} fp_cmd_t;

size_t fp_encode_telemetry(const fp_hub_t *h, uint32_t uptime_s, const fp_meas_t *m, uint8_t *out, size_t cap);
size_t fp_encode_schedule(unsigned port, const fp_schedule_t *s, uint8_t *out, size_t cap);
int fp_decode_schedule(const uint8_t *in, size_t len, unsigned *port, fp_schedule_t *s);
int fp_decode_command(const uint8_t *in, size_t len, fp_cmd_t *c);

#endif /* FP_CORE_H */
