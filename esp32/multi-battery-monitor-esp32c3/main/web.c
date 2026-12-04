/*
 * web.c -- local dashboard on the LAN (esp_http_server).
 *
 *   GET /            single-page dashboard, refreshes every 5 s
 *   GET /api/latest  newest snapshot + AI results as JSON
 *
 * A Wi-Fi SoC can serve this for free; it lets anyone on the same network
 * look at the batteries without a phone app or the cloud.
 *
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (109 of 121 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	ESP_LOGI(TAG, "dashboard on port %d", cfg.server_port);
	return 0;
}
