/*
 * cw_protocol.h -- the BLE command set and reply frames.
 *
 * Commands are short ASCII strings written to the Nordic UART Service (NUS)
 * RX characteristic, so any generic BLE app (nRF Connect, LightBlue, a script)
 * can drive the device without a custom app.
 *
 *   g1..g4 / ga        read one slot / all slots       -> RECORDS frame
 *   gd1..gd4 / gda     diagnostics (TTE, TTF, STATUS)  -> TEXT frame
 *   gs<ms> / gx        start / stop live stream of ga  -> TEXT ack
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (128 of 142 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
#ifdef __cplusplus
}
#endif
#endif /* CW_PROTOCOL_H */
