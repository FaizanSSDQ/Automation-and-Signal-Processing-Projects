/*
 * mbm.h -- module interfaces of the Multi-Battery Monitor (ESP32-C3, ESP-IDF).
 *
 *   app.c       event loop, commands, schedule, on-device AI
 *   gauges.c    4x MAX17262 behind a TCA9548A (I2C master driver), shared ALRT line
 *   logger.c    store-and-forward ring (FreeRTOS mutex)
 *   cloud.c     Wi-Fi station, SNTP, HTTPS PATCH to Firebase (certificate bundle)
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (90 of 100 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
uint32_t app_interval_s(void);

#endif /* MBM_H */
