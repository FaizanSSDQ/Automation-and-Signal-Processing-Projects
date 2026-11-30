/**
 * FieldPower GATT service.
 *
 *   Service    6f2a0001-8c1e-4b5d-9f3a-2d7c41e0b6a5
 *   Telemetry  ...0002  read, notify (1 Hz while subscribed)   36 bytes, see core/fp_protocol.c
 *   Schedule   ...0003  read: both ports (2 x 17 bytes); write: one port (17 bytes)
 *   Command    ...0004  write: power now, clear lockout, set clock, reset energy
 *
 * Writes are validated by the core before anything changes; a bad value is
 * rejected with an ATT error and the running schedule is untouched.
 * Advertising: 1 s interval while idle, restarted whenever a connection ends.
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 */
#include <string.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/logging/log.h>

#include "hub_app.h"

LOG_MODULE_REGISTER(ble_hub, LOG_LEVEL_INF);

#define FP_UUID(n) BT_UUID_128_ENCODE(0x6f2a0000 + (n), 0x8c1e, 0x4b5d, 0x9f3a, 0x2d7c41e0b6a5)

static const struct bt_uuid_128 svc_uuid = BT_UUID_INIT_128(FP_UUID(1));
static const struct bt_uuid_128 telem_uuid = BT_UUID_INIT_128(FP_UUID(2));
static const struct bt_uuid_128 sched_uuid = BT_UUID_INIT_128(FP_UUID(3));
static const struct bt_uuid_128 cmd_uuid = BT_UUID_INIT_128(FP_UUID(4));

static uint8_t telem[FP_TELEMETRY_LEN];
static bool notify_on;
static struct bt_conn *current;

static ssize_t read_telem(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf, uint16_t len,
			  uint16_t offset)
{
	return bt_gatt_attr_read(conn, attr, buf, len, offset, telem, sizeof telem);
}

static void telem_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	notify_on = (value == BT_GATT_CCC_NOTIFY);
}

static ssize_t read_sched(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf, uint16_t len,
			  uint16_t offset)
{
	uint8_t out[FP_PORT_COUNT * FP_SCHED_PKT_LEN];
	k_mutex_lock(&hub_lock, K_FOREVER);
	for (unsigned i = 0; i < FP_PORT_COUNT; i++) {
		fp_encode_schedule(i, &g_hub.sched[i], &out[i * FP_SCHED_PKT_LEN], FP_SCHED_PKT_LEN);
	}
	k_mutex_unlock(&hub_lock);
	return bt_gatt_attr_read(conn, attr, buf, len, offset, out, sizeof out);
}

static ssize_t write_sched(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf, uint16_t len,
			   uint16_t offset, uint8_t flags)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(attr);
	ARG_UNUSED(flags);
	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	unsigned port;
	fp_schedule_t s;
	const int rc = fp_decode_schedule(buf, len, &port, &s);
	if (rc == FP_E_LENGTH) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	if (rc != FP_OK) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	k_mutex_lock(&hub_lock, K_FOREVER);
	(void)fp_hub_set_schedule(&g_hub, port, &s);
	k_mutex_unlock(&hub_lock);
	atomic_set_bit(&save_pending, port);
	k_sem_give(&wake_sem);
	LOG_INF("port %c schedule: mode %u, %u s every %u s (+%u s), limit %u mA", 'A' + port, s.mode, s.on_s,
		s.period_s, s.offset_s, s.limit_ma);
	return len;
}

static ssize_t write_cmd(struct bt_conn *conn, const struct bt_gatt_attr *attr, const void *buf, uint16_t len,
			 uint16_t offset, uint8_t flags)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(attr);
	ARG_UNUSED(flags);
	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}
	fp_cmd_t c;
	const int rc = fp_decode_command(buf, len, &c);
	if (rc == FP_E_LENGTH) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	if (rc != FP_OK) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	const uint32_t now = k_uptime_get_32();
	k_mutex_lock(&hub_lock, K_FOREVER);
	switch (c.opcode) {
	case FP_CMD_POWER_NOW:
		fp_hub_power_now(&g_hub, c.port, now, c.seconds);
		break;
	case FP_CMD_CLEAR_LOCKOUT:
		fp_port_clear_lockout(&g_hub.port[c.port], now);
		break;
	case FP_CMD_SET_CLOCK:
		app_set_clock(c.clock_s);
		break;
	case FP_CMD_RESET_ENERGY:
		memset(g_hub.energy.port_uw_ms, 0, sizeof g_hub.energy.port_uw_ms);
		break;
	default:
		break;
	}
	k_mutex_unlock(&hub_lock);
	k_sem_give(&wake_sem);
	return len;
}

BT_GATT_SERVICE_DEFINE(fp_svc,
	BT_GATT_PRIMARY_SERVICE(&svc_uuid),
	BT_GATT_CHARACTERISTIC(&telem_uuid.uuid, BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY, BT_GATT_PERM_READ,
			       read_telem, NULL, NULL),
	BT_GATT_CCC(telem_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
	BT_GATT_CHARACTERISTIC(&sched_uuid.uuid, BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE, read_sched, write_sched, NULL),
	BT_GATT_CHARACTERISTIC(&cmd_uuid.uuid, BT_GATT_CHRC_WRITE, BT_GATT_PERM_WRITE, NULL, write_cmd, NULL),
);

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};
static const struct bt_data sd[] = {
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, FP_UUID(1)),
};

static void adv_start(void)
{
	/* 1.0 - 1.2 s interval: discoverable within seconds, ~10 uA average */
	const int rc = bt_le_adv_start(BT_LE_ADV_PARAM(BT_LE_ADV_OPT_CONN, 0x0640, 0x0780, NULL), ad,
				       ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
	if (rc != 0 && rc != -EALREADY) {
		LOG_ERR("advertising failed (%d)", rc);
	}
}

static void adv_work_fn(struct k_work *w)
{
	ARG_UNUSED(w);
	adv_start();
}
static K_WORK_DEFINE(adv_work, adv_work_fn);

static void on_connected(struct bt_conn *conn, uint8_t err)
{
	if (err != 0) {
		return;
	}
	current = bt_conn_ref(conn);
	LOG_INF("connected");
	k_sem_give(&wake_sem);
}

static void on_disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(conn);
	if (current != NULL) {
		bt_conn_unref(current);
		current = NULL;
	}
	notify_on = false;
	LOG_INF("disconnected (0x%02x)", reason);
}

static void on_recycled(void)
{
	k_work_submit(&adv_work); /* connectable advertising is one-shot: start it again */
}

BT_CONN_CB_DEFINE(conn_cbs) = {
	.connected = on_connected,
	.disconnected = on_disconnected,
	.recycled = on_recycled,
};

int ble_hub_init(void)
{
	const int rc = bt_enable(NULL);
	if (rc != 0) {
		return rc;
	}
	adv_start();
	return 0;
}

bool ble_hub_connected(void)
{
	return current != NULL;
}

void ble_hub_publish(const uint8_t *pkt, size_t len)
{
	memcpy(telem, pkt, MIN(len, sizeof telem));
	if (current != NULL && notify_on && bt_gatt_get_mtu(current) >= sizeof telem + 3u) {
		(void)bt_gatt_notify(current, &fp_svc.attrs[2], telem, sizeof telem);
	}
}
