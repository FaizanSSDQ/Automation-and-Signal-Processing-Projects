/*
 * cloud.c -- Wi-Fi station, SNTP and HTTPS upload to Firebase (ESP-IDF).
 *
 * This is where the ESP32-C3 shines: Wi-Fi, TCP/IP and TLS run on the same
 * chip, so the firmware talks HTTPS directly. The server certificate is
 * checked against ESP-IDF's built-in CA bundle, and the request is a real
 * HTTP PATCH (multi-path update on /mbm/<device-id>).
 *
 * The station stays associated in modem-sleep (WIFI_PS_MIN_MODEM), which BLE
 * coexistence requires and which suits a USB- or mains-powered monitor.
 * Disconnects are retried with exponential back-off (2 s .. 60 s).
 *
 * Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
 * All rights reserved.
 */
#include "mbm.h"

#include <errno.h>
#include <stdio.h>
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (233 of 259 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//

	esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
	esp_netif_sntp_init(&sc);

	xTaskCreate(cloud_task, "cloud", 6144, NULL, 4, &task);
	return 0;
}
