/**
 * FieldPower hub - interfaces between the Zephyr modules.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#ifndef HUB_APP_H
#define HUB_APP_H

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include "fp_core.h"

/* main.c: shared hub state, guarded by hub_lock; wake_sem ends the main loop's sleep early */
extern fp_hub_t g_hub;
extern struct k_mutex hub_lock;
extern struct k_sem wake_sem;
extern atomic_t save_pending; /* bit n: schedule of port n changed, persist it */
uint32_t app_clock_s(uint32_t now_ms);
void app_set_clock(uint32_t clock_s);

/* power_hw.c: TP4586 EN/COM and the two load switches */
int power_hw_init(void);
void power_hw_apply(const fp_outputs_t *o);

/* ina3221_hw.c */
int ina_hw_init(void);
int ina_hw_set_fast(bool fast, const uint16_t limit_ma[FP_PORT_COUNT]);
int ina_hw_read(bool fast, fp_meas_t *m);

/* ble_hub.c */
int ble_hub_init(void);
bool ble_hub_connected(void);
void ble_hub_publish(const uint8_t *pkt, size_t len);

/* storage.c */
int storage_load(void);
int storage_save_schedule(unsigned port);

#endif /* HUB_APP_H */
