/*
 * storage.c -- configuration in flash through Zephyr settings (ZMS backend).
 *
 * The non-secret part of cw_config_t is one settings record "cw/cfg" (ZMS on
 * the nRF54L RRAM); BLE bonds live under "bt/". The Wi-Fi password and the
 * Firebase secret are NOT stored there: secure.c seals them in PSA Internal
 * Trusted Storage, encrypted with a key derived from the KMU hardware unique
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (77 of 86 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	return rc;
}
