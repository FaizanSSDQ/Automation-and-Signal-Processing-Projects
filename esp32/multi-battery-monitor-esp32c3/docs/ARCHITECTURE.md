# Firmware architecture (ESP32-C3, ESP-IDF)

- [1. System overview](#1-system-overview)
- [2. Components and tasks](#2-components-and-tasks)
- [3. Boot sequence](#3-boot-sequence)
- [4. Event loop](#4-event-loop)
- [5. Snapshot pipeline](#5-snapshot-pipeline)
- [6. Wi-Fi and upload](#6-wi-fi-and-upload)
- [7. Shared ALRT line](#7-shared-alrt-line)
- [8. BLE command path](#8-ble-command-path)
- [9. Memory budget](#9-memory-budget)
- [10. Failure handling](#10-failure-handling)

## 1. System overview

```mermaid
flowchart LR
    subgraph SLOTS["4 battery slots"]
        B1["Battery 1"] --> G1["MAX17262"]
        B2["Battery 2"] --> G2["MAX17262"]
        B3["Battery 3"] --> G3["MAX17262"]
        B4["Battery 4"] --> G4["MAX17262"]
    end
    G1 & G2 & G3 & G4 -- "I2C, all 0x36" --> MUX["TCA9548A 0x70"]
    G1 & G2 & G3 & G4 -. "ALRT, wired-OR" .-> C3
    MUX --> C3["ESP32-C3<br/>Wi-Fi + BLE + TLS<br/>on one chip"]
    C3 -- "BLE NUS" --> PHONE["Phone"]
    C3 -- "HTTPS PATCH<br/>CA-bundle verified" --> FB[("Firebase")]
    C3 -- "HTTP on the LAN" --> WEB["Browser dashboard"]
```

## 2. Components and tasks

```mermaid
flowchart TB
    subgraph MAIN["main/ (ESP-IDF)"]
        APP["app.c<br/>event loop, commands, AI"]
        GA["gauges.c<br/>I2C master + TCA9548A"]
        CL["cloud.c<br/>Wi-Fi, SNTP, HTTPS"]
        BLE["ble_nus.c<br/>NimBLE NUS"]
        WEB["web.c<br/>esp_http_server"]
        LG["logger.c<br/>ring buffer"]
        ST["storage.c<br/>NVS"]
        UI["ui.c<br/>LED + BOOT button"]
    end
    subgraph CORE["components/battery_core (portable C11, 343 host checks)"]
        P["protocol"] --- M["gauge maths"] --- AI["AI learners"] --- J["Firebase JSON"] --- S["schedule"] --- C["config"]
    end
    APP --> GA & CL & BLE & WEB & LG & ST & UI
    CL --> LG
    WEB --> LG
    APP & GA & LG & CL -.-> CORE
```

| Task | Priority | Stack | Role |
|---|---|---|---|
| `app` | 5 | 6 KB | owns configuration, schedule and AI state; the only writer of decisions |
| `cloud` | 4 | 6 KB | waits for a job, uploads batches over HTTPS |
| NimBLE host | IDF default | | GATT, pairing, posts commands to the app queue |
| `httpd` | IDF default | | serves the dashboard and `/api/latest` |
| `blink` | 2 | 1.5 KB | LED patterns |
| ISRs | | | ALRT line, button: `xQueueSendFromISR` only |

The `battery_core` component is the same portable core as the
[CellWatch (nRF54LM20A)](../../../nrf52/cellwatch-quad-battery-monitor) project: identical
BLE protocol, gauge maths, AI and JSON, so the two boards can be compared directly.

## 3. Boot sequence

```mermaid
flowchart TD
    A([app_main]) --> B["NVS init, netif, event loop"]
    B --> C["device ID = factory MAC"]
    C --> D["log ring + 4 AI learners"]
    D --> E["config from NVS"]
    E --> F["GPIO ISR service"]
    F --> G["gauges_init: reset TCA9548A,<br/>probe 4 slots, EZ model on POR,<br/>alert windows, ALRT interrupt"]
    G --> H["ui_init: LED, BOOT button"]
    H --> I["cloud_init: Wi-Fi STA, modem sleep,<br/>SNTP, cloud task"]
    I --> J["connect with stored SSID"]
    J --> K["NimBLE: NUS, bonding, advertising"]
    K --> L["web server"]
    L --> M["app task: boot snapshot + upload"]
```

## 4. Event loop

```mermaid
flowchart TD
    S([loop]) --> W["xQueueReceive(timeout =<br/>min(next deadline, 10 s))"]
    W --> E{"event"}
    E -- "EV_COMMAND" --> C["parse, check encryption, reply"]
    E -- "EV_ALERT" --> AL["snapshot, notify, maybe upload"]
    E -- "EV_BUTTON" --> BT["upload now / forget bonds"]
    E -- "EV_STREAM" --> STR["notify records"]
    E -- "EV_CLOUD" --> CR["schedule: ok or back-off"]
    E -- "timeout" --> P
    C & AL & BT & STR & CR --> P{"log due?"}
    P -- yes --> P1["snapshot + AI, re-enable ALRT,<br/>start upload"]
    P -- no --> R{"retry due?"}
    R -- yes --> R1["start upload"]
    R -- no --> F
    P1 & R1 --> F["esp_task_wdt_reset"]
    F --> S
```

## 5. Snapshot pipeline

```mermaid
flowchart LR
    R["read 4 gauges<br/>(select channel, 12 registers)"] --> D["decode records"]
    D --> AI["AI per slot:<br/>forecast, R, RUL, anomaly"]
    AI --> Q["push to ring<br/>(288 = 3 days)"]
    Q --> U["upload oldest first"]
    Q --> W["web /api/latest"]
```

## 6. Wi-Fi and upload

```mermaid
sequenceDiagram
    participant APP as app task
    participant CL as cloud task
    participant WIFI as Wi-Fi driver
    participant FB as Firebase
    APP->>CL: cloud_request(config copy)
    CL->>WIFI: wait for IP (up to 20 s)
    CL->>CL: SNTP valid? else wait up to 10 s
    loop while snapshots pending (45 s budget)
        CL->>CL: build JSON batch (up to 8 KB)
        CL->>FB: HTTPS PATCH /mbm/ID.json (TLS, CA bundle)
        FB-->>CL: 200 OK
        CL->>CL: logger_commit(n)
    end
    CL-->>APP: EV_CLOUD (ok, n, HTTP status, ms)
```

- **Always connected:** the station stays associated in modem sleep (`WIFI_PS_MIN_MODEM`),
  which BLE coexistence requires; uploads start without a join delay.
- **Reconnect:** a FreeRTOS timer retries after 2, 4, 8 ... 60 s.
- **Retry policy:** the same `cw_sched` back-off as CellWatch (60, 120, 240 s ..., capped at
  the next regular log).

## 7. Shared ALRT line

```mermaid
sequenceDiagram
    participant G as any MAX17262
    participant IO as GPIO6 (wired-OR)
    participant APP as app task
    G->>IO: ALRT pulls the shared line low
    IO->>APP: EV_ALERT (interrupt disabled)
    APP->>APP: snapshot reads all 4 STATUS registers
    APP->>G: clear alert bits (line released)
    APP->>APP: record flags show which slot, upload if allowed
    Note over APP: interrupt re-enabled at the next periodic log
```

## 8. BLE command path

Same text commands and binary frames as CellWatch: see the
[protocol reference](../../../nrf52/cellwatch-quad-battery-monitor/docs/PROTOCOL.md). The
only difference is `k?`, which answers that this design has no hardware identity key.
Credential commands (`ws wp fh fk`) are accepted only on an encrypted, bonded link.

## 9. Memory budget

| Item | RAM |
|---|---|
| Log ring, 288 x 168 B | 48 KB |
| Upload body | 8 KB |
| Wi-Fi + lwIP + TLS session | about 100-130 KB at peak (ESP-IDF typical) |
| NimBLE host | about 30-40 KB |
| Tasks, web server, misc. | about 30 KB |

The ESP32-C3 has 400 KB SRAM, so the offline buffer is 3 days instead of the 7 days on the
nRF54LM20A (512 KB, no Wi-Fi/TLS stack on chip). Exact figures come from `idf.py size` once
the project is built.

## 10. Failure handling

| Failure | Behaviour |
|---|---|
| Gauge missing / I2C error | `present = 0`, `fault` flag, AI learner reset |
| Gauge POR | EZ model reloaded |
| Wi-Fi lost | reconnect with back-off; data queued |
| No SNTP | upload waits (time stamps need UTC) |
| HTTP error / TLS failure | batch not committed, retried with back-off |
| Upload takes too long | 45 s budget per job, rest next time |
| App task hangs | task watchdog (30 s) resets the chip |
| Outage longer than 3 days | oldest snapshots overwritten, counted in `drop` |
