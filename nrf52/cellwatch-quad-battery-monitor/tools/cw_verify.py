"""
Verify CellWatch data downloaded from Firebase: hash chain + ECDSA signatures.

    pip install cryptography
    curl -o dev.json "https://<host>/cellwatch/<device-id>.json?auth=<secret>"
    python cw_verify.py dev.json --pub 04ab...   (public key from the BLE command k?)

Without --pub the key in status/pub is used, which only proves consistency,
not origin: take the trusted key from the device over BLE when you set it up.
#
# ------------------------------------------------------------------
#  © 2026 Faizan Saleem Siddiqui. All rights reserved.
#  Rights to this code are reserved by the author and the client.
#  Request Full Access to Author: Faizan Saleem Siddiqui
#  Email: faizansaleemsdq@yahoo.com
#  (106 of 118 lines of this file are hidden by the author)
# ------------------------------------------------------------------
#

if __name__ == "__main__":
    sys.exit(main(sys.argv))
