# Firebase setup and data model

CellWatch writes to a **Firebase Realtime Database** through its REST API. No Firebase SDK
runs on the device: the nRF54LM20A builds and signs the JSON and the Wi-Fi module sends one HTTPS
request per batch.

## 1. Create the database

1. Firebase console -> create a project -> **Build -> Realtime Database -> Create database**.
2. Note the database host, e.g. `cellwatch-demo-default-rtdb.firebaseio.com`
   (or `...firebasedatabase.app` for non-US regions).
3. **Rules:** paste [tools/firebase/database.rules.json](../tools/firebase/database.rules.json).
   Signed-in users can read; nobody can write through the client SDKs.
4. **Device credential:** Project settings -> Service accounts -> **Database secrets** ->
   show the secret. The device sends it as `?auth=<secret>`, which is allowed to write
   regardless of the rules.

> Database secrets are Firebase's legacy server credential: simple and fine for a prototype.
> For a product, use a short-lived token from a small backend (e.g. a Cloud Function that
> mints custom tokens per device ID) and restrict writes to `cellwatch/$device` with
> `auth.uid === $device`.

## 2. Configure the device over BLE

Pair first (the device asks for it the first time you send a credential):

```
wsYourWiFi
wpYourWiFiPassword
fhcellwatch-demo-default-rtdb.firebaseio.com
fk<database secret>
wt              <- join + time sync test
ln              <- snapshot + upload now
li900           <- every 15 minutes (default)
```

## 3. What arrives

One request per batch is a **multi-path update** (POST with
`x-http-method-override=PATCH`) on `/cellwatch/<device-id>`. The device ID is the
nRF54LM20A's factory-unique FICR ID (`c?` shows it).

```json
{
  "cellwatch": {
    "f3a1c09b5d2e7741": {
      "log": {
        "1796379721_00042": {
          "t": 1796379721, "seq": 42, "why": "tick", "h": "9f2c...e1",
          "b": [
            { "ok": 1, "st": "D", "mv": 3712, "ma": -12.5, "avg": -10.0, "tc": 25.1,
              "soc": 84.5, "rem": 210.0, "full": 245.0, "des": 250, "cyc": 0.42,
              "soh": 98.0, "mw": -46, "fl": 4,
              "ai": { "s1h": 80.5, "s24h": 0.0, "tte": 310, "r": 142, "rul": 970, "an": 6, "af": 0 } },
            { "ok": 1, "st": "C", "mv": 4105, "ma": 450.0, "...": "..." },
            { "ok": 1, "st": "I", "...": "..." },
            { "ok": 0, "fl": 16 }
          ]
        }
      },
      "sig": { "1796379721_00042": { "h": "9f2c...e1", "s": "<128 hex: ECDSA r||s>" } },
      "latest": { "t": 1796379721, "seq": 42, "why": "tick", "b": [ "..." ] },
      "status": { "fw": "2.0.0", "up": 86400, "pend": 0, "drop": 0, "int": 900, "t": 1796379725, "pub": "04..." }
    }
  }
}
```

| Key | Meaning |
|---|---|
| `log/<unix time>_<seq>` | one snapshot; keys sort chronologically |
| `t` | Unix time (UTC) the snapshot was taken, back-dated from SNTP at upload |
| `why` | `tick` periodic, `alert` ALRT pin, `manual` button/`ln`, `boot` |
| `b[0..3]` | slots 1-4 |
| `ok` | gauge answered |
| `st` | `C` charging, `D` discharging, `I` idle |
| `mv`, `ma`, `avg`, `mw` | voltage, current, average current, power |
| `tc` | temperature, °C |
| `soc`, `soh` | state of charge, state of health, % |
| `rem`, `full`, `des` | remaining, learned full, design capacity, mAh |
| `cyc` | charge cycles |
| `fl` | flags (same bits as the BLE record) |
| `h` | SHA-256 hash-chain value of this entry (see [WHY_NRF54.md](WHY_NRF54.md#1-hardware-security-cracen--kmu)) |
| `ai.s1h`, `ai.s24h` | AI forecast: SOC in 1 h / 24 h, % |
| `ai.tte` | AI: minutes until the low-SOC level (absent if not falling) |
| `ai.r` | AI: internal resistance, mOhm |
| `ai.rul` | AI: remaining useful life, cycles until 80 % health |
| `ai.an`, `ai.af` | AI anomaly score 0-100 and reason flags (2 high R, 4 self-discharge, 8 hot, 16 fast fade, 128 anomaly, 1 still learning) |
| `sig/<key>` | ECDSA P-256 signature (CRACEN identity key) over the chain value of that entry |
| `latest` | newest snapshot, for dashboards |
| `status.pend` / `drop` | snapshots still queued / lost to a very long outage |
| `status.pub` | device public key (convenience copy; trust the one read over BLE with `k?`) |

## 4. Reading it back

```bash
# last 96 snapshots (one day at 15 min)
curl 'https://<host>/cellwatch/<id>/log.json?orderBy="$key"&limitToLast=96&auth=<secret>'
```

## 5. Verify that the data is genuine

```bash
pip install cryptography
curl -o dev.json 'https://<host>/cellwatch/<id>.json?auth=<secret>'
python tools/cw_verify.py dev.json --pub <key from the BLE command k?>
```

[tools/cw_verify.py](../tools/cw_verify.py) rebuilds every entry's canonical bytes, recomputes the SHA-256 chain and checks each batch signature. It prints `BROKEN` (edited), `GAP` (deleted or lost), `FORGED` (bad signature) or a clean summary. Read the public key from the device over BLE once, at installation, and keep it: the copy in `status/pub` lives in the same database it is meant to check.
