"""
CellWatch frame decoder (PC side), mirror of core/cw_protocol.h.

    python cw_decode.py                  self-test with synthetic frames
    python cw_decode.py A5 02 01 0F ...  decode hex bytes copied from nRF Connect

    from cw_decode import Reassembler
    r = Reassembler()
    for notification in ble_notifications:
        for frame in r.feed(notification):
            print(frame)

Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
All rights reserved.
#
# ------------------------------------------------------------------
#  © 2026 Faizan Saleem Siddiqui. All rights reserved.
#  Rights to this code are reserved by the author and the client.
#  Request Full Access to Author: Faizan Saleem Siddiqui
#  Email: faizansaleemsdq@yahoo.com
#  (181 of 201 lines of this file are hidden by the author)
# ------------------------------------------------------------------
#
    else:
        _self_test()


if __name__ == "__main__":
    main(sys.argv)
