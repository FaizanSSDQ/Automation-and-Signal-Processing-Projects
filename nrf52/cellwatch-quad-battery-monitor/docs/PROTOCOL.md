# CellWatch BLE protocol

The device is a BLE peripheral named **CellWatch** with the **Nordic UART Service (NUS)**:

| Characteristic | UUID | Use |
|---|---|---|
| Service | `6E400001-B5A3-F393-E0A9-E50E24DCCA9E` | |
| RX (write) | `6E400002-B5A3-F393-E0A9-E50E24DCCA9E` | commands as ASCII text |
| TX (notify) | `6E400003-B5A3-F393-E0A9-E50E24DCCA9E` | binary reply frames |

Any generic BLE app works (nRF Connect, LightBlue) and no custom app is needed.
[tools/cw_decode.py](../tools/cw_decode.py) decodes the replies on a PC.

## Commands

Trailing CR, LF and spaces are ignored. Slots are numbered 1-4 on the wire.

| Command | Example | Reply | Notes |
|---|---|---|---|
| `g1`..`g4` | `g3` | RECORDS (1) | read one slot now |
| `ga` | `ga` | RECORDS (4) | all slots, 126 B |
| `gd1`..`gd4`, `gda` | `gda` | TEXT | time to empty/full, STATUS, SOH |
| `gs<ms>` | `gs500` | TEXT ack, then RECORDS every period | 100-60000 ms, default 1000 |
| `gx` | `gx` | TEXT | stop streaming |
| `li<s>` | `li900` | TEXT `OK li=900s` | log + upload interval, 60-86400 s, saved |
| `l?` | `l?` | TEXT | pending, sent, dropped, ok/fail, next, last result, guard trips |
| `ln` | `ln` | TEXT | snapshot now and upload |
| `ws<ssid>` | `wsHomeWiFi` | TEXT `OK saved` | 1-32 chars, **encrypted link only** |
| `wp<password>` | `wpS3cret!` | TEXT `OK saved` | 0-63 chars, **encrypted link only** |
| `fh<host>` | `fhmy-proj-default-rtdb.firebaseio.com` | TEXT | host only, no `https://`, **encrypted** |
| `fk<secret>` | `fkAbC...` | TEXT | Firebase database secret, **encrypted** |
| `wt` | `wt` | TEXT ack, then `WIFI test OK ...` | join + time sync, no upload |
| `dc<n>=<mAh>` | `dc2=2500` | TEXT | design capacity of slot n (100-6000), reloads the EZ model |
| `al<pct>` | `al20` | TEXT | low-SOC alert threshold (1-50 %), written to all gauges |
| `ai1`..`ai4`, `aia` | `aia` | TEXT (one per slot) | on-device AI: SOC in 1 h / 24 h, minutes to low, internal resistance, remaining cycles, anomaly score and flags |
| `k?` | `k?` | TEXT | device public key (P-256, 65-byte uncompressed, hex) and its source (CRACEN IKG identity key) |
| `c?` | `c?` | TEXT | configuration, secrets masked, device ID |
| `h` or `?` | `h` | TEXT | command list |

Unsolicited frames: `AI ANOMALY slot 2 score=90 flags=0x86` when the on-device AI flags a battery, `WIFI upload OK stage=done join=0 n=3 on=7412ms guard=0 t=1796379721`
after every Wi-Fi session, and a RECORDS frame when a battery alert fires (if connected).

## Frame format

Little-endian. Every reply is one frame:

```
[ header 12 B ][ payload ][ CRC-16 2 B ]
```

| Offset | Field | Type | Value |
|---|---|---|---|
| 0 | sof | u8 | `0xA5` |
| 1 | version | u8 | `2` |
| 2 | msg_type | u8 | `0x01` RECORDS, `0x02` TEXT, `0xEE` ERROR |
| 3 | slot_mask | u8 | bit n = slot n+1 |
| 4 | count | u8 | records in the frame |
| 5 | frag | u8 | 0 |
| 6 | uptime_ms | u32 | device uptime |
| 10 | payload_len | u16 | bytes of payload |
| 12 | payload | | |
| 12 + len | crc | u16 | CRC-16/CCITT-FALSE over header + payload |

CRC-16/CCITT-FALSE: polynomial `0x1021`, initial value `0xFFFF`, no reflection, no final
XOR. Check value: `"123456789"` -> `0x29B1`.

If the negotiated MTU is smaller than the frame, the frame is split into (MTU - 3) byte
notifications. Reassemble by reading `payload_len` from the header: total = 12 + len + 2.

### RECORDS payload: one 28-byte record per slot

| Offset | Field | Type | Unit |
|---|---|---|---|
| 0 | slot | u8 | 0-3 |
| 1 | present | u8 | 1 = gauge answered |
| 2 | status | char | `C` charging, `D` discharging, `I` idle (±0.5 mA dead band) |
| 3 | flags | u8 | see below |
| 4 | voltage | u16 | mV |
| 6 | current | i16 | 0.1 mA, + = charging |
| 8 | avg_current | i16 | 0.1 mA |
| 10 | temperature | i16 | 0.1 °C |
| 12 | soc | u16 | 0.1 % |
| 14 | remaining | u16 | 0.1 mAh |
| 16 | full_capacity | u16 | 0.1 mAh (learned) |
| 18 | design_capacity | u16 | mAh |
| 20 | cycles | u16 | 0.01 cycle |
| 22 | health | u16 | 0.1 % (full / design) |
| 24 | power | i16 | mW |
| 26 | status_reg | u16 | raw MAX17262 STATUS |

Flags: bit 0 low SOC, 1 power-on reset seen, 2 model configured, 3 charging, 4 I2C fault,
5 alert, 6 temperature alert, 7 voltage alert.

### ERROR payload (4 bytes)

| Offset | Field | Type |
|---|---|---|
| 0 | slot | u8, `0xFF` = not slot specific |
| 1 | errno | i16, negative errno |
| 3 | reason | u8 |

Reasons: 1 bad command, 2 bad slot, 3 I2C, 4 busy, 5 value out of range,
6 **need encryption** (pair, then repeat the command), 7 Wi-Fi/Firebase not configured.

## Example session (nRF Connect)

```
-> ga
<- A5 02 01 0F 04 00 ... (126 bytes, 4 records)
-> wsLabWiFi
<- ERROR need_encryption        (phone shows a pairing request, accept it)
-> wsLabWiFi
<- OK saved
-> wpS3cret!
-> fhcellwatch-demo-default-rtdb.firebaseio.com
-> fk<database secret>
-> wt
<- OK testing Wi-Fi, result follows
<- WIFI test OK stage=done join=0 n=0 on=5120ms guard=0 t=1796379721
-> li1800
<- OK li=1800s
-> ai2
<- ai s2: soc=84.5% in1h=80.6% in24h=0.0% tte=310m R=142mOhm rul=970 anomaly=6 flags=0x00
-> k?
<- pub=04a1...9c key=CRACEN IKG identity key
```
