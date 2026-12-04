/*
 * secure.c -- nRF54LM20A hardware security for CellWatch (PSA Crypto API).
 *
 *  - Device identity: CRACEN's Isolated Key Generator (IKG) derives an ECDSA
 *    P-256 identity key from a random seed stored in the KMU on first boot.
 *    The private key is generated inside CRACEN and never appears in CPU
 *    memory; firmware can only ask CRACEN to sign with it. If the built-in
 *    key is unavailable, a persistent PSA key in encrypted secure storage is
 *    used instead (secure_key_source() says which).
 *  - Signed, chained uploads: SHA-256 hash chain over every snapshot
 *    (CRACEN-accelerated), ECDSA signature over each batch's chain head.
 *  - Credentials at rest: the Wi-Fi password and Firebase secret go to PSA
 *    Internal Trusted Storage, encrypted and authenticated (AEAD) with a key
//
// ------------------------------------------------------------------
//  © 2026 Faizan Saleem Siddiqui. All rights reserved.
//  Rights to this code are reserved by the author and the client.
//  Request Full Access to Author: Faizan Saleem Siddiqui
//  Email: faizansaleemsdq@yahoo.com
//  (163 of 181 lines of this file are hidden by the author)
// ------------------------------------------------------------------
//
	strncpy(key, s.key, key_size - 1u);
	key[key_size - 1u] = '\0';
	memset(&s, 0, sizeof(s));
	return 0;
}
