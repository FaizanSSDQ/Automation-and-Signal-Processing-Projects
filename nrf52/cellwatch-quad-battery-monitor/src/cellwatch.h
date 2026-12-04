/*
 * cellwatch.h -- interfaces between the firmware modules (Zephyr layer).
 *
 *   app.c          event loop, command handling, logging schedule
 *   gauges.c       4x MAX17262 behind the TCA9548A mux, ALRT interrupts
 *   logger.c       store-and-forward ring (thread-safe wrapper of core)
 *   wifi_esp_at.c  Wi-Fi session thread: join, SNTP, HTTPS POST to Firebase
 *   rail_guard.c   nRF54 DPPI + GRTC + GPIOTE hardware cut-off of the Wi-Fi rail
 *   secure.c       CRACEN identity key, signed hash chain, sealed credentials
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (109 of 121 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
void app_run(void);

#endif /* CELLWATCH_H */
