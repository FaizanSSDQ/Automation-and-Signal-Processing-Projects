# CellWatch: Secure 4-Battery Monitor with On-Device AI (nRF54LM20A + 4x MAX17262, BLE + Wi-Fi to Firebase)

![SoC](https://img.shields.io/badge/SoC-nRF54LM20A-00A9CE)
![RTOS](https://img.shields.io/badge/Zephyr-nRF%20Connect%20SDK%203.1-6b46c1)
![Gauges](https://img.shields.io/badge/fuel%20gauge-4x%20MAX17262-dd6b20)
![Security](https://img.shields.io/badge/security-CRACEN%20%2B%20KMU%2C%20signed%20data-b7312c)
![AI](https://img.shields.io/badge/on--device%20AI-forecast%2C%20R%2C%20RUL%2C%20anomaly-8b5cf6)
![Cloud](https://img.shields.io/badge/Wi--Fi-Firebase%20RTDB-f6820d)
![Tests](https://img.shields.io/badge/tests-383%20host%20checks-2f855a)
![Build](https://img.shields.io/badge/firmware-builds%20clean-2f855a)

> 🔒 **Code hidden by the author.** The complete firmware, tests and tools exist and are
> available on request. Every source file here is published as a stub (about 10% of each
> file is visible). Rights to the code are reserved by the author and the client.
> Request access at **[faizansaleemsdq@yahoo.com](mailto:faizansaleemsdq@yahoo.com)**.

![PCB top view](hardware/pcb_layout_top.svg)

A board that watches **four batteries at once**, predicts how each one will behave, and
proves that its data is genuine.

- **Measures:** each battery has its own **MAX17262** fuel gauge in series with it, which
  measures voltage, current, temperature, charge, capacity, cycles and health.
- **Analyses and signs:** an **nRF54LM20A** reads all four, runs **AI models that learn
  each battery on the device**, and signs every record with a key that lives inside its
  **CRACEN** security hardware.
- **Talks:** a phone can connect at any time over **Bluetooth LE**. Every **15 minutes**
  (adjustable) the board powers a small **Wi-Fi module** for a few seconds and logs
  everything to **Google Firebase**.

Three design problems shape it:

1. **All four MAX17262 have the same fixed I2C address (0x36).** A **TCA9548A I2C switch**
   gives each gauge its own channel.
2. **Wi-Fi costs about 100x more power than everything else.** The Wi-Fi module is a
   switched-off peripheral. The nRF54's **DPPI** event hardware cuts its power after 60 s
   even if the software hangs.
3. **Battery data is only useful if it can be trusted and interpreted.** A **hardware
   identity key** signs a tamper-evident chain of all data, and per-battery **AI** turns raw
   readings into forecasts and early warnings.

[Why an nRF54LM20A and not one ESP32?](docs/WHY_NRF54.md)

**Highlights**
- **Hardware identity and signed data:** CRACEN's isolated key generator derives an ECDSA
  P-256 key from a KMU seed, and the private key never enters CPU memory. Every snapshot is
  linked in a **SHA-256 hash chain**, and every upload batch is **signed**.
  [tools/cw_verify.py](tools/cw_verify.py) detects any edited, deleted or forged record.
- **Sealed credentials:** the Wi-Fi password and Firebase secret are stored AEAD-encrypted
  under a key derived from the KMU hardware-unique key, never in plain flash, and are
  accepted only over an encrypted, bonded BLE link.
- **On-device AI per battery** (no pretrained weights; each slot learns its own cell):
  - **SOC forecast** (battery % in 1 h and 24 h, minutes until low), by Holt smoothing;
  - **internal resistance**, by recursive least squares;
  - **remaining useful life** (cycles until 80 % health), by online regression;
  - an **anomaly detector** for rising resistance, self-discharge, overheating and fast fade.
- **Hardware-enforced Wi-Fi power budget:** GRTC compare -> **DPPI** -> GPIOTE cuts the
  Wi-Fi rail after 60 s, in silicon, even if the CPU is hung or halted
  ([src/rail_guard.c](src/rail_guard.c))
- **Four MAX17262 fuel gauges** (ModelGauge m5 EZ, internal current sensing) behind a
  **TCA9548A**, driven through Zephyr's in-tree mux driver as four independent I2C buses
- **Store and forward:** 672 snapshots (7 days at 15 min) in RAM, uploaded oldest first
  with back-dated UTC time stamps from SNTP. The chain head only advances after the server
  accepts a batch.
- **Firebase upload with no SDK on the device:** one multi-path PATCH per batch
  (`log/<time>`, `sig/<time>`, `latest`, `status`) through ESP-AT `AT+HTTPCPOST`
- **BLE command interface on the Nordic UART Service.** Any BLE app works: read, stream,
  get AI predictions, read the public key, set the interval, Wi-Fi, Firebase, pack capacity
  and alert levels.
- **Hardware battery alerts:** the MAX17262 ALRT pins interrupt on low SOC, voltage or
  temperature, triggering an immediate snapshot and a rate-limited upload
- **Portable C core** (protocol, gauge maths, AI, canonical serialisation, JSON, AT parser,
  scheduler, config) with **383 host checks** under
  `-Wall -Wextra -Werror -Wconversion -Wdouble-promotion`
- **Builds clean on NCS v3.1.1 for the nRF54LM20 DK:** 237 KB of 2 MB RRAM (11 %),
  184 KB of 512 KB RAM (35 %)

---

<details>
<summary><h2>📘 More Explanation for Students (click to expand)</h2></summary>

**What is a fuel gauge?** A battery's voltage alone is a poor guide to how full it is: it
sags under load and barely changes across the middle of the charge. A *fuel gauge* chip like
the MAX17262 sits in the battery's current path and measures every bit of current going in
and out. It adds that up over time (*coulomb counting*) and combines it with a voltage model
of the cell to report state of charge, remaining capacity and health.

**Why the I2C switch?** I2C is a two-wire bus where every chip has an *address*, like a house
number on one street. All MAX17262s use address 0x36, so four of them would be four houses
with the same number. The TCA9548A is a railway switch for the bus: the microcontroller says
"connect channel 2", then talks to 0x36, and only gauge 2 hears it.

**What does "signed data" mean?** Inside the nRF54 is a security block, CRACEN, that can
create a secret key and use it without ever showing it to the program. Each reading is put
through a *hash function* (SHA-256), which turns data into a 32-byte fingerprint. Each
fingerprint also includes the previous one, so the readings form a *chain*, like a sealed
logbook where every page carries the seal of the page before. The chip *signs* the newest
fingerprint with its secret key. Anyone with the matching *public* key can later check that
nobody changed, removed or invented a single reading, not even someone with access to the
cloud database.

**What does the AI do?** It learns how *this* battery behaves, instead of using numbers
from a datasheet:
- it follows the trend of the charge level and predicts it one hour and one day ahead;
- it watches how much the voltage dips when the current changes, which gives the battery's
  *internal resistance* (old batteries have higher resistance);
- it plots health against charge cycles and extends the line to predict when the battery
  will reach 80 %, the usual end of life;
- it keeps statistics of what is normal for each battery and raises an alarm when something
  is clearly unusual, for example losing charge while doing nothing, or getting hot.

All of this is a few hundred calculations every 15 minutes, so it costs almost no energy.

**What is DPPI?** A way to wire one part of the chip directly to another. Here, "timer
reached 60 s" is wired to "turn the Wi-Fi power off", with no software in between. It works
like a kitchen timer that switches the stove off even if the cook falls asleep.

</details>

---

## System overview

```mermaid
flowchart LR
    subgraph SLOTS["4 battery slots"]
        B1["Battery 1"] --> G1["MAX17262"]
        B2["Battery 2"] --> G2["MAX17262"]
        B3["Battery 3"] --> G3["MAX17262"]
        B4["Battery 4"] --> G4["MAX17262"]
    end
    G1 & G2 & G3 & G4 -- "I2C, all 0x36" --> MUX["TCA9548A"]
    G1 & G2 & G3 & G4 -. "ALRT" .-> NRF
    MUX --> NRF["nRF54LM20A<br/>AI + CRACEN/KMU"]
    NRF -- "BLE NUS" --> PHONE["Phone / PC"]
    NRF -- "UART AT" --> ESP["ESP32-C3<br/>Wi-Fi modem"]
    NRF -- "WIFI_EN (DPPI guard)" --> LS["load switch"] --> ESP
    ESP -- "HTTPS, signed body" --> FB[("Firebase")]
    FB --> VER["cw_verify.py"]
```

![Connection diagram](hardware/connection_diagram.svg)

## Why an nRF54LM20A and not a single ESP32?

| | nRF54LM20A + Wi-Fi modem (this design) | single ESP32 |
|---|---|---|
| Signing key | inside CRACEN, never readable by software | in flash, used by the same code that runs Wi-Fi/TLS |
| Data integrity | hash chain + ECDSA signature, verifiable by anyone | transport (TLS) only |
| Wi-Fi left on by a bug | **cut in hardware by DPPI after 60 s** | the hung chip must turn itself off |
| BLE reachable between uploads | yes, at microamps | light/modem sleep only (hundreds of µA to mA) |
| BLE during a Wi-Fi upload | unaffected, separate radios | time-sliced on one RF path |
| A week of data + AI state | kept in retained RAM (512 KB) | lost in deep sleep |

The full reasoning, including where an ESP32 would be the better choice, is in
[docs/WHY_NRF54.md](docs/WHY_NRF54.md).

## Firmware architecture

```mermaid
flowchart TB
    APP["app.c: event loop<br/>(commands, alerts, schedule, AI)"]
    APP --> GA["gauges.c<br/>4x MAX17262 + ALRT"]
    APP --> LG["logger.c<br/>ring + chain head"]
    APP --> BL["ble_link.c<br/>NUS + pairing"]
    APP --> ST["storage.c<br/>settings + sealed secrets"]
    APP --> WF["wifi_esp_at.c<br/>session thread"]
    WF --> RG["rail_guard.c<br/>GRTC + DPPI + GPIOTE"]
    LG --> SE["secure.c<br/>CRACEN SHA-256 / ECDSA"]
    ST --> SE
    WF --> LG
    subgraph CORE["core/: portable C11, 383 host checks"]
        P["protocol"] --- M["gauge maths"] --- AI["AI learners"] --- CN["canonical bytes"] --- J["chained JSON"] --- A["ESP-AT parser"] --- S["schedule"]
    end
    GA & LG & BL & WF & APP -.-> CORE
```

Full flowcharts are in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): boot (with key
provisioning), the event loop, the snapshot pipeline, schedule and Wi-Fi state machines, the
upload sequence, the security data flow and threat table, the AI pipeline, DPPI guard timing,
the alert path and the failure table.

## What reaches Firebase

```json
"log/1796379721_00042": { "t": 1796379721, "seq": 42, "why": "tick", "h": "9f2c...e1",
  "b": [ { "ok":1, "st":"D", "mv":3712, "ma":-12.5, "tc":25.1, "soc":84.5, "soh":98.0, "cyc":0.42,
           "ai": { "s1h":80.5, "s24h":0.0, "tte":310, "r":142, "rul":970, "an":6, "af":0 } }, ... ] },
"sig/1796379721_00042": { "h": "9f2c...e1", "s": "<ECDSA P-256 signature>" }
```

Setup, every field and verification: [docs/FIREBASE.md](docs/FIREBASE.md).

## BLE commands

Write text to the NUS RX characteristic. Replies are binary frames with a CRC-16
([tools/cw_decode.py](tools/cw_decode.py) decodes them). Full reference:
[docs/PROTOCOL.md](docs/PROTOCOL.md).

| Command | Does |
|---|---|
| `g1`..`g4`, `ga` | read one slot / all four now |
| `ai1`..`ai4`, `aia` | **AI:** SOC in 1 h / 24 h, minutes to low, resistance, remaining cycles, anomaly |
| `k?` | **device public key** (CRACEN identity key), for verifying the cloud data |
| `gd1`..`gd4`, `gda` | diagnostics: time to empty/full, STATUS, health |
| `gs500` / `gx` | stream all slots every 500 ms / stop |
| `li900` | log and upload every 900 s (60 s - 24 h), saved |
| `l?` / `ln` | logger status / snapshot and upload now |
| `ws<ssid>` `wp<pass>` `fh<host>` `fk<secret>` | Wi-Fi and Firebase settings (**encrypted link only**, sealed in trusted storage) |
| `wt` | Wi-Fi test: join + time sync |
| `dc2=2500` / `al20` | slot 2 is 2500 mAh / low-battery alert at 20 % |
| `c?` / `h` | configuration (secrets masked) / help |

## Build, test, flash

```bash
# 1. host unit tests of the portable core (gcc, clang or MinGW)
make test                                        # -> 383 checks, 0 failures

# 2. firmware (nRF Connect SDK v3.1.1 terminal)
west build -b nrf54lm20dk/nrf54lm20a/cpuapp -p auto .
west flash

# battery build without the debug console
west build -b nrf54lm20dk/nrf54lm20a/cpuapp -p auto . -- -DEXTRA_CONF_FILE=release.conf
```

On Windows, keep the build directory path short (for example `-d C:\ncs\tmp\cw`): the PSA
crypto library's object paths exceed the 260-character limit in deep folders. NCS v3.1.1
marks Zephyr's secure storage (used for the sealed credentials) as experimental.

## Bring-up on the nRF54LM20 DK

1. Wire a TCA9548A breakout: SDA P1.11, SCL P1.12, RESET P1.23, 3V3, GND.
2. One MAX17262 board per mux channel, each with its own Li-ion cell. ALRT lines go to
   P1.13, P1.14, P1.20 and P1.21.
3. Flash an ESP32-C3-MINI-1 board with **ESP-AT**. Connect its GPIO7 (TX) to P1.05, its
   GPIO6 (RX) to P1.04 and GND, and power it through a load switch whose ON pin is P1.06.
4. Flash CellWatch. The log shows `signing key: CRACEN IKG identity key`,
   `4/4 gauges online` and `Wi-Fi rail guard armed`.
5. nRF Connect for Mobile: enable TX notifications, write `ga`, then `k?`, and save the
   public key.
6. Pair, send `ws`, `wp`, `fh`, `fk`, then `wt` (expect `WIFI test OK`), then `ln`.
7. Download the device node from Firebase and run
   `python tools/cw_verify.py dev.json --pub <key>`: expect 0 problems. Edit one value in
   the Firebase console and run it again: expect `BROKEN`.
8. Leave it running for a day and watch `aia`: forecasts settle, `R` appears after a few
   load changes, and `(learning)` disappears.
9. **Guard test:** hold the ESP's EN low. After 60 s the rail switches off in hardware and
   `l?` shows `guard=1`.

## Project layout

```
cellwatch-quad-battery-monitor/
├── core/                  portable C11, no Zephyr: shared by firmware and tests
│   ├── cw_protocol.*      commands, frames, CRC-16
│   ├── cw_gauge.*         MAX17262 registers, unit conversion, EZ/alert values
│   ├── cw_ai.*            on-device learners: forecast, RLS resistance, RUL, anomaly
│   ├── cw_canon.*         canonical snapshot bytes + crypto hook interface
│   ├── cw_json.*          chained, signed Firebase multi-path PATCH body
│   ├── cw_log_ring.*      store-and-forward ring
│   ├── cw_at.*            ESP-AT command builder / response + SNTP parser
│   ├── cw_sched.*         15-min grid, back-off, alert rate limit
│   └── cw_config.*        settings + validation
├── src/                   Zephyr layer
│   ├── app.c              event loop, AI integration, commands
│   ├── secure.c           CRACEN identity key, SHA-256 chain, ECDSA, sealed secrets
│   ├── rail_guard.c       GRTC + DPPI + GPIOTE hardware Wi-Fi cut-off
│   ├── gauges.c           4x MAX17262 through the TCA9548A, ALRT interrupts
│   ├── wifi_esp_at.c      Wi-Fi session thread
│   ├── ble_link.c         BLE, NUS, pairing
│   ├── logger.c storage.c ui.c main.c
├── boards/nrf54lm20dk_nrf54lm20a_cpuapp.overlay   mux, channels, pins
├── tests/test_core.c      383 host checks
├── tools/cw_verify.py     verifies the hash chain + signatures of Firebase data
├── tools/cw_decode.py     PC decoder + reassembler for the BLE frames
├── tools/firebase/        database rules
├── hardware/              PCB placement drawing, connection diagram
├── docs/                  ARCHITECTURE, WHY_NRF54, HARDWARE, PROTOCOL, FIREBASE
├── prj.conf release.conf CMakeLists.txt Makefile
```

## Status and limits

- **Firmware:** complete and building cleanly for the nRF54LM20 DK; the portable core,
  including the AI and the chain, is unit tested. **Not yet run on hardware.**
- **Untested on hardware:** the CRACEN built-in identity key path and the trusted storage
  configuration build correctly but have not been run on a board. The firmware falls back to
  a persistent PSA key if the built-in key is unavailable, and `k?` reports which one it uses.
- **AI:** the models are adaptive estimators, validated on synthetic battery data in the
  tests. Thresholds (4-sigma, 0.5 %/h idle loss, 50 °C) are starting points to tune with
  real logs.
- **Hardware:** placement drawing, connection diagram, pin map and BOM. The KiCad design is
  still to do.
- Pairing is Just Works (no display or keypad): encrypted, but with no MITM protection at the
  first pairing. Pair in a trusted place.
- Power figures in [docs/WHY_NRF54.md](docs/WHY_NRF54.md) are datasheet estimates, to be
  measured with a Power Profiler Kit.

## Source code

> 🔒 **Code hidden by the author.** Each source, config and test file in this folder shows
> its first lines and last lines (about 10% of the file); the rest is replaced by a notice.
> The full codebase, the host test suite and the build setup are available to employers and
> clients on request at **[faizansaleemsdq@yahoo.com](mailto:faizansaleemsdq@yahoo.com)**.

---
## 👤 About the Author

**Faizan Saleem Siddiqui**, Embedded Firmware Engineer | Visiting Faculty | Research Scholar

Electronics engineer with 2+ years of experience in embedded systems and firmware development.
I build firmware for **BLE wearables** and **Bluetooth TWS audio devices** on Nordic nRF52 (Zephyr /
nRF Connect SDK), including **secure OTA updates (MCUboot, signed images)**, **low-power battery
management** and **charging-case firmware**. My background also covers STM32 and ESP32 with
FreeRTOS, real-time data acquisition, digital signal processing, industrial IoT, and Python tooling
for data, automation and machine learning.

- 🎓 MS Electronics, Quaid-i-Azam University, Islamabad (BS Electronics: 1st position, merit scholar)
- 🧑‍🏫 Visiting Faculty Member, Quaid-i-Azam University: teaching Real-Time Systems (STM32, FreeRTOS),
  Microcontroller Interfacing (ESP32) and AI/ML on Embedded Devices (TinyML)
- 🔬 Former Research Assistant, Autonomous Vehicle Engineering (COMSIP Lab, QAU)
- 🌍 Open to embedded / firmware engineering opportunities worldwide

[![LinkedIn](https://img.shields.io/badge/LinkedIn-Faizan%20Saleem%20Siddiqui-0A66C2?logo=linkedin&logoColor=white)](https://www.linkedin.com/in/faizan-saleem-siddiqui-4411bb247/)
[![GitHub](https://img.shields.io/badge/GitHub-FaizanSSDQ-181717?logo=github&logoColor=white)](https://github.com/FaizanSSDQ)
[![Email](https://img.shields.io/badge/Email-faizansaleemsdq%40yahoo.com-6001D2?logo=yahoo&logoColor=white)](mailto:faizansaleemsdq@yahoo.com)

<p align="center">
  <a href="https://faizanssdq.github.io"><img src="https://img.shields.io/badge/Visit%20My%20Website-faizanssdq.github.io-E2BD55?style=for-the-badge&logo=googlechrome&logoColor=white&labelColor=232326" alt="Visit My Website" height="42"></a>
</p>

© Faizan Saleem Siddiqui. All rights reserved. The source code of this project is not published.
