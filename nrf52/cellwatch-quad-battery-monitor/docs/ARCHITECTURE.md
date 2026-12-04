# CellWatch firmware architecture

How the firmware is organised and how data moves from the four batteries to the phone and
to Firebase, signed and analysed on the way. All diagrams are Mermaid (GitHub draws them).

- [1. System overview](#1-system-overview)
- [2. Firmware layers](#2-firmware-layers)
- [3. Threads, events and ownership](#3-threads-events-and-ownership)
- [4. Boot sequence](#4-boot-sequence)
- [5. Main event loop](#5-main-event-loop)
- [6. Snapshot pipeline: measure, learn, chain](#6-snapshot-pipeline-measure-learn-chain)
- [7. Logging and upload schedule](#7-logging-and-upload-schedule)
- [8. Wi-Fi session state machine](#8-wi-fi-session-state-machine)
- [9. One upload, message by message](#9-one-upload-message-by-message)
- [10. Security: identity key, hash chain, sealed secrets](#10-security-identity-key-hash-chain-sealed-secrets)
- [11. On-device AI](#11-on-device-ai)
- [12. The DPPI rail guard](#12-the-dppi-rail-guard)
- [13. Battery alert path](#13-battery-alert-path)
- [14. BLE command path](#14-ble-command-path)
- [15. Memory and timing budget](#15-memory-and-timing-budget)
- [16. Failure handling](#16-failure-handling)

---

## 1. System overview

```mermaid
flowchart LR
    subgraph SLOTS["4 battery slots"]
        B1["Battery 1"] --> G1["MAX17262 #1"]
        B2["Battery 2"] --> G2["MAX17262 #2"]
        B3["Battery 3"] --> G3["MAX17262 #3"]
        B4["Battery 4"] --> G4["MAX17262 #4"]
    end
    G1 & G2 & G3 & G4 -- "I2C, all at 0x36" --> MUX["TCA9548A<br/>I2C switch 0x70"]
    G1 & G2 & G3 & G4 -. "ALRT lines" .-> NRF
    MUX -- "one I2C bus" --> NRF["nRF54LM20A<br/>Zephyr / NCS<br/>CRACEN + KMU, AI"]
    NRF -- "BLE: Nordic UART Service" --> PHONE["Phone or PC"]
    NRF -- "UART AT commands" --> ESP["ESP32-C3-MINI-1<br/>Wi-Fi modem"]
    NRF -- "WIFI_EN via DPPI guard" --> SW["Load switch"] --> ESP
    ESP -- "HTTPS PATCH, signed body" --> FB[("Firebase<br/>Realtime Database")]
    FB -- "download" --> VER["cw_verify.py<br/>chain + signatures"]
```

Each gauge sits **in series** with its battery: current flows from `BATn` through the
MAX17262's internal sense element to `LOADn`, so the gauge counts every coulomb in or out.
All four answer at the fixed address `0x36`; the TCA9548A connects exactly one of them to the
I2C bus at a time.

## 2. Firmware layers

```mermaid
flowchart TB
    subgraph APP["Application (src/app.c)"]
        LOOP["Event loop<br/>commands, alerts, schedule, AI verdicts"]
    end
    subgraph SVC["Services (src/)"]
        GA["gauges.c<br/>4x MAX17262 + ALRT"]
        LG["logger.c<br/>store-and-forward + chain head"]
        WF["wifi_esp_at.c<br/>session thread"]
        SE["secure.c<br/>CRACEN, KMU, trusted storage"]
        BL["ble_link.c<br/>NUS + pairing"]
        ST["storage.c<br/>settings / ZMS"]
        UI["ui.c<br/>LED + button"]
        RG["rail_guard.c<br/>GRTC + DPPI + GPIOTE"]
    end
    subgraph CORE["Portable core (core/), 383 host checks"]
        P["cw_protocol"]
        M["cw_gauge"]
        AI["cw_ai<br/>4 learners"]
        CN["cw_canon<br/>canonical bytes"]
        R["cw_log_ring"]
        J["cw_json<br/>chained body"]
        A["cw_at"]
        S["cw_sched"]
        C["cw_config"]
    end
    subgraph ZEPHYR["Zephyr RTOS + nRF Connect SDK v3.1.1"]
        Z1["I2C + ti,tca9548a driver"]
        Z2["UARTE + PM"]
        Z3["BLE host + SoftDevice Controller"]
        Z4["Settings / ZMS / secure storage"]
        Z5["PSA Crypto: CRACEN driver"]
        Z6["nrfx GPPI, GPIOTE, GRTC timer"]
    end
    LOOP --> GA & LG & WF & BL & ST & UI & AI
    WF --> RG & LG
    LG --> R & J & SE
    J --> CN
    GA --> M
    LOOP --> P & S & C
    WF --> A
    GA --> Z1
    WF --> Z2
    BL --> Z3
    ST --> Z4 & SE
    SE --> Z5
    RG --> Z6
```

**Rule:** everything in `core/` is plain C11 with no Zephyr headers: parsing, unit
conversion, AI, canonical serialisation, JSON, time parsing, retry policy. It is checked on
a PC by `tests/test_core.c` (383 assertions). Crypto enters the core only through two
function pointers (`cw_chain_t`), so the tests use a stand-in and the device uses CRACEN.

## 3. Threads, events and ownership

| Thread | Priority | Stack | Owns | Wakes on |
|---|---|---|---|---|
| `main` (app loop) | 0 | 6 KB | config, schedule, AI state, replies | event queue, next deadline, 10 s watchdog tick |
| `wifi_tid` | 8 | 4 KB | ESP UART, rail guard, upload buffer, signing | `job_sem` from the app |
| BT RX / TX | NCS defaults | | radio | controller |
| system work queue | NCS default | 2 KB | advertising restart, LED | `k_work` |
| ISRs | | | nothing: post an event and return | ALRT, button, UART RX, GRTC guard |

```mermaid
flowchart LR
    ISR1["ALRT ISR"] -- "EV_ALERT" --> Q[["event queue"]]
    ISR2["Button ISR"] -- "EV_BUTTON" --> Q
    BT["BT RX: NUS write"] -- "EV_COMMAND" --> Q
    TMR["stream timer"] -- "EV_STREAM" --> Q
    WT["Wi-Fi thread"] -- "EV_WIFI" --> Q
    Q --> APP["app loop<br/>single owner of state"]
    APP -- "wifi_request()" --> WT
    APP -- "logger_push()" --> RING[("log ring + chain head<br/>mutex")]
    WT -- "build / sign / commit" --> RING
```

## 4. Boot sequence

```mermaid
flowchart TD
    A([Reset]) --> B["Device ID from FICR"]
    B --> C["log ring + 4 AI learners reset"]
    C --> D["task watchdog + hardware WDT"]
    D --> E["settings init"]
    E --> F["secure_init: psa_crypto_init<br/>first boot writes random seed to KMU"]
    F --> F1{"CRACEN IKG identity<br/>key available?"}
    F1 -- yes --> F2["sign with IKG key<br/>(private key never in RAM)"]
    F1 -- no --> F3["persistent PSA key<br/>in sealed trusted storage"]
    F2 & F3 --> G["bt_enable, settings_load:<br/>config + bonds"]
    G --> G1["unseal Wi-Fi + Firebase secrets<br/>from trusted storage"]
    G1 --> H["gauges_init: probe, EZ model if POR,<br/>alert window, ALRT IRQs"]
    H --> I["wifi_init: UART parked,<br/>GRTC + DPPI rail guard armed"]
    I --> J["BLE: NUS, slow advertising"]
    J --> K["boot snapshot<br/>(starts a new hash chain) + upload"]
    K --> L([Event loop])
```

## 5. Main event loop

```mermaid
flowchart TD
    S([loop]) --> W["k_msgq_get(timeout =<br/>min(next deadline, 10 s))"]
    W --> E{"event?"}
    E -- "EV_COMMAND" --> C["parse, check encryption,<br/>execute, reply"]
    E -- "EV_ALERT" --> AL["alert snapshot,<br/>notify, maybe upload"]
    E -- "EV_BUTTON" --> BT["short: snapshot + upload<br/>long: forget bonds"]
    E -- "EV_STREAM" --> ST["read 4 slots, notify"]
    E -- "EV_WIFI" --> WR["schedule: ok or back-off"]
    E -- "timeout" --> P
    C & AL & BT & ST & WR --> P{"log due?"}
    P -- yes --> P1["snapshot pipeline (section 6),<br/>re-arm ALRT, start upload"]
    P -- no --> R{"retry due and<br/>data pending?"}
    R -- yes --> R1["start upload"]
    R -- no --> F
    P1 & R1 --> F["feed watchdog"]
    F --> S
```

## 6. Snapshot pipeline: measure, learn, chain

```mermaid
flowchart LR
    M["read 4 gauges<br/>12 registers each"] --> D["decode to<br/>28-byte records"]
    D --> AI["cw_ai_update x4<br/>forecast, R, RUL, anomaly"]
    AI --> V{"new anomaly?"}
    V -- yes --> N["notify phone,<br/>LED, early upload"]
    V -- no --> PUSH
    N --> PUSH["push snapshot<br/>(records + AI) to ring"]
    PUSH --> UP["at upload: canonical bytes<br/>SHA-256 chain (CRACEN)"]
    UP --> SG["ECDSA sign newest head<br/>(IKG identity key)"]
    SG --> JS["JSON: log/..., sig/..., latest, status"]
```

## 7. Logging and upload schedule

```mermaid
stateDiagram-v2
    [*] --> Waiting
    Waiting --> Logging: now >= next_log
    Logging --> Uploading: snapshot pushed,\nWi-Fi request
    Uploading --> Waiting: success, chain head committed
    Uploading --> Backoff: failure, chain unchanged
    Backoff --> Uploading: retry_at reached\n(60, 120, 240 ... s)
    Backoff --> Logging: next_log reached first
    Waiting --> AlertLog: ALRT edge or AI anomaly
    AlertLog --> Uploading: if no alert upload\nin last 5 min
    AlertLog --> Waiting: rate limited
```

- **Grid without drift:** `next_log += interval`.
- **Back-off:** 60, 120, 240, 480 s ... but never later than the next regular log.
- **Store and forward:** 672 snapshots (7 days at 15 min) in RAM, uploaded oldest first.
- **Chain safety:** the chain head only advances after `SEND OK`, so a failed upload is
  rebuilt and re-signed from the same committed head.
- **Alert rate limit:** at most one alert-triggered upload per 5 minutes.

## 8. Wi-Fi session state machine

```mermaid
stateDiagram-v2
    [*] --> Off
    Off --> PowerOn: wifi_request()
    PowerOn --> Boot: rail on, GRTC guard armed (60 s)\nUART resumed
    Boot --> Join: ready or AT answers\nATE0, AT+CWMODE=1
    Boot --> Fail: no answer (5 tries)
    Join --> TimeSync: WIFI GOT IP, OK
    Join --> Fail: +CWJAP code, ERROR
    TimeSync --> Post: +CIPSNTPTIME valid, year 2024 or later
    TimeSync --> Fail: no valid time in 15 s
    TimeSync --> Done: job = test
    Post --> Post: SEND OK and more pending\n(commit batch + chain head)
    Post --> Done: ring empty
    Post --> Partial: 45 s soft budget used
    Post --> Fail: SEND FAIL / timeout
    Done --> PowerOff: AT+CWQAP
    Partial --> PowerOff
    Fail --> PowerOff
    PowerOff --> Off: UART suspended,\nrail off, GRTC cancelled
```

## 9. One upload, message by message

```mermaid
sequenceDiagram
    participant APP as app loop
    participant WT as Wi-Fi thread
    participant SEC as CRACEN (PSA)
    participant ESP as ESP32-C3 (ESP-AT)
    participant FB as Firebase RTDB
    APP->>WT: wifi_request(UPLOAD, config copy)
    WT->>WT: rail_guard_power_on(60 s)
    ESP-->>WT: ready
    WT->>ESP: AT+CWJAP, then AT+CIPSNTPTIME?
    ESP-->>WT: +CIPSNTPTIME:Fri Dec 04 10:22:01 2026
    loop while snapshots pending
        WT->>SEC: SHA-256 chain over each snapshot
        WT->>SEC: ECDSA sign newest head (identity key)
        SEC-->>WT: 64-byte signature
        WT->>ESP: AT+HTTPCPOST with the JSON body
        ESP->>FB: HTTPS POST, PATCH override
        ESP-->>WT: SEND OK
        WT->>WT: logger_commit(n, new head)
    end
    WT->>WT: rail off, GRTC cancelled
    WT-->>APP: EV_WIFI (ok, n uploaded, on_ms)
```

**Time stamps without an RTC:** each snapshot keeps its uptime. After SNTP,
`epoch = epoch_now - (uptime_now - uptime_snapshot)`, so data from a two-day outage still
gets the right wall-clock time.

## 10. Security: identity key, hash chain, sealed secrets

```mermaid
flowchart TB
    subgraph CHIP["nRF54LM20A"]
        KMU[("KMU slot<br/>random seed, written once")] --> IKG["CRACEN IKG<br/>derives identity key"]
        IKG -- "sign only, key never<br/>leaves CRACEN" --> SIGN["ECDSA P-256"]
        KMU --> HUK["hardware unique key"] --> AEAD["AEAD key for<br/>trusted storage"]
        AEAD --> ITS[("ITS: Wi-Fi password,<br/>Firebase secret")]
        SNAP["snapshots"] --> CAN["canonical bytes"] --> SHA["SHA-256 chain<br/>h_n = H(h_n-1 + s_n)"] --> SIGN
    end
    SIGN --> BODY["upload: log entries with h,<br/>sig entry with signature"]
    BODY --> FB[("Firebase")]
    FB --> V["cw_verify.py + public key (k?)"]
    V --> OK{"chain and signatures valid?"}
    OK -- "yes" --> T["data is genuine and complete"]
    OK -- "no" --> X["reports EDITED / GAP / FORGED entries"]
```

| Threat | Protection |
|---|---|
| Someone edits a value in Firebase | that entry's hash and every later one no longer match; the signature fails |
| Someone deletes an entry | `seq` gap and broken chain |
| Someone fakes a whole batch | no valid signature without the identity key, which never leaves CRACEN |
| Firmware dump from RRAM | the identity key is not in RRAM; secrets are AEAD-sealed under the HUK |
| Wi-Fi module or network tampering | same as editing: detected end to end |
| Debugger attached to sign data | enable APPROTECT on production boards |

The chain restarts at every `boot` snapshot. Snapshots lost to a reset before upload show
up as a gap, which is the honest result.

## 11. On-device AI

```mermaid
flowchart LR
    R["record:<br/>V, I, T, SOC, cycles, health"] --> H["Holt smoothing<br/>level + trend"]
    R --> RLS["RLS with forgetting<br/>dV = R*dI + k*dSOC"]
    R --> LR["linear regression<br/>health vs cycles"]
    R --> W["robust Welford stats<br/>R_inst, idle loss, temperature"]
    H --> O1["SOC in 1 h / 24 h<br/>minutes to low level"]
    RLS --> O2["internal resistance mOhm"]
    LR --> O3["remaining useful life<br/>cycles to 80 %"]
    W --> O4["anomaly score 0-100<br/>+ reason flags"]
    O1 & O2 & O3 & O4 --> OUT["ai in every snapshot,<br/>BLE ai1-ai4, alerts"]
```

- **Learning per battery:** no pretrained weights; each slot calibrates to its own cell and
  resets when the battery is removed.
- **Robust statistics:** a value flagged as anomalous is not learned as normal, so a failing
  cell stays flagged instead of becoming the new baseline.
- **Cost:** a few hundred float operations per slot every 15 minutes on the Cortex-M33 FPU.
- **Tested on synthetic batteries:** a known 150 mΩ cell is estimated within ±10 mΩ, a
  doubled resistance is flagged, a 0.02 %/cycle fade gives about 970 remaining cycles, and a
  4 %/h idle loss is flagged as self-discharge.

## 12. The DPPI rail guard

```mermaid
flowchart LR
    GRTC["GRTC compare channel<br/>1 MHz, deadline = 60 s"] -- "EVENTS_COMPARE" --> DPPI{{"DPPI + PPIB<br/>virtual channel"}}
    DPPI -- "TASKS_CLR" --> GPIOTE["GPIOTE20<br/>WIFI_EN = 0"]
    GPIOTE --> LS["TPS22918 OFF"] --> ESP["ESP32-C3 unpowered"]
    CPU["CPU: asleep, busy,<br/>halted or crashed"] -. "not in the path" .- DPPI
```

```mermaid
sequenceDiagram
    participant FW as firmware
    participant G as GRTC
    participant D as DPPI
    participant EN as WIFI_EN
    FW->>G: set compare = now + 60 s
    FW->>EN: GPIOTE SET (rail on)
    Note over FW: normal: session ends in about 8 s
    FW->>EN: GPIOTE CLR (rail off)
    FW->>G: abort compare
    Note over FW,EN: fault: firmware never turns it off
    G->>D: COMPARE event at 60 s
    D->>EN: TASKS_CLR (rail off)
    FW->>FW: later: guard fired, guard=1 reported
```

## 13. Battery alert path

```mermaid
sequenceDiagram
    participant G as MAX17262
    participant IO as GPIO (sense)
    participant APP as app loop
    participant PH as phone
    G->>IO: ALRT low (SOC below al, V below 3.0 V or above 4.3 V, T outside -10 to 60 C)
    IO->>APP: EV_ALERT(slot), that line muted
    APP->>G: read registers, clear STATUS alert bits
    APP->>APP: alert snapshot (records + AI) into the ring
    APP->>PH: records frame, LED x3
    APP->>APP: upload now if none in the last 5 min
    Note over APP: ALRT lines re-armed at the next periodic log
```

The AI raises the same kind of event for problems the gauge cannot see: rising resistance,
idle self-discharge, unusual heating and fast capacity fade.

## 14. BLE command path

```mermaid
flowchart TD
    W["phone writes text to NUS RX"] --> P["cw_parse_command"]
    P -- "invalid" --> E1["ERROR frame"]
    P -- "ok" --> S{"carries credentials?<br/>ws wp fh fk"}
    S -- "yes, link not encrypted" --> E2["ERROR need_encryption<br/>+ pairing request"]
    S -- "no, or encrypted" --> X["execute"]
    X --> R["RECORDS / TEXT frame<br/>CRC-16, split to MTU-3"]
```

## 15. Memory and timing budget

Measured from the nRF54LM20 DK build (NCS v3.1.1, `nrf54lm20dk/nrf54lm20a/cpuapp`):

| Resource | Used | Of | Main users |
|---|---|---|---|
| RRAM (code) | 237 KB | 2 MB (11 %) | BLE stack, PSA crypto + CRACEN driver, settings |
| RAM | 184 KB | 512 KB (35 %) | log ring 110 KB (672 x 168 B), BLE buffers, 8 KB crypto heap, 8 KB upload body, stacks |

| Operation | Typical time |
|---|---|
| Read one gauge (12 registers, 400 kHz, mux select) | about 4 ms |
| Snapshot of four slots + AI | about 17 ms |
| SHA-256 of one snapshot (CRACEN) | microseconds |
| ECDSA P-256 signature (CRACEN) | a few ms |
| Wi-Fi session (boot, join, SNTP, one POST) | 5-10 s |
| Hard limit enforced by DPPI | 60 s |

## 16. Failure handling

| Failure | What the firmware does |
|---|---|
| Gauge missing or I2C error | record `present = 0`, `fault`; that slot's AI learner resets |
| Gauge lost power (POR) | EZ model reloaded automatically |
| Wi-Fi module does not boot | fails at `boot`, rail off, back-off |
| Wrong password / AP missing | `+CWJAP:<code>` reported (`join=2` = wrong password) |
| No internet / NTP | fails at `sntp`, data stays queued |
| Firebase rejects (`SEND FAIL`) | batch and chain head **not** committed, retried later |
| Session hangs | 45 s soft budget, then 60 s DPPI hardware cut |
| App loop hangs | task watchdog, then hardware WDT reset |
| Crypto unavailable at boot | uploads continue unsigned and unchained; credentials kept in RAM only; logged |
| Outage longer than 7 days | oldest snapshots overwritten, counted in `drop`, visible as a chain gap |
| Flash config corrupt | sanitised field by field, defaults restored |
