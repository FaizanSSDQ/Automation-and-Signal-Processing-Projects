/*
 * logger.c -- thread-safe wrapper around the store-and-forward ring.
 *
 * The app thread pushes snapshots; the Wi-Fi thread builds upload batches
 * from the oldest ones and commits them only after Firebase accepted them.
 * 672 snapshots x 168 B = 110 KB of the nRF54LM20A's 512 KB RAM, which holds
 * 7 days of 15-minute data through an internet outage. The logger also owns
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (83 of 92 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	k_mutex_unlock(&ring_lock);
}
