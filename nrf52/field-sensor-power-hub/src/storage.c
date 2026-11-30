/**
 * Port schedules persist in flash (Zephyr settings on NVS), so a hub that
 * loses power in the field comes back with the schedule it was given.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include <string.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include "hub_app.h"

LOG_MODULE_REGISTER(storage, LOG_LEVEL_INF);

static int fp_settings_set(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg)
{
	const char *next;
	for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
		char name[3] = {'s', (char)('0' + i), '\0'};
		if (settings_name_steq(key, name, &next) && next == NULL) {
			fp_schedule_t s;
			if (len != sizeof s || read_cb(cb_arg, &s, sizeof s) != (ssize_t)sizeof s) {
				return -EINVAL;
			}
			if (fp_hub_set_schedule(&g_hub, i, &s) != FP_OK) {
				LOG_WRN("stored schedule %u rejected", i);
			}
			return 0;
		}
	}
	return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(fieldpower, "fp", NULL, fp_settings_set, NULL, NULL);

int storage_load(void)
{
	int rc = settings_subsys_init();
	if (rc == 0) {
		rc = settings_load_subtree("fp");
	}
	return rc;
}

int storage_save_schedule(unsigned port)
{
	char key[] = "fp/s0";
	fp_schedule_t s;
	key[4] = (char)('0' + port);
	k_mutex_lock(&hub_lock, K_FOREVER);
	s = g_hub.sched[port];
	k_mutex_unlock(&hub_lock);
	return settings_save_one(key, &s, sizeof s);
}
