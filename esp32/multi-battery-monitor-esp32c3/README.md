# Multi-Battery Monitoring System on ESP32-C3: 4x MAX17262, BLE, Wi-Fi to Firebase, Web Dashboard

![MCU](https://img.shields.io/badge/MCU-ESP32--C3-E7352C?logo=espressif&logoColor=white)
![Framework](https://img.shields.io/badge/ESP--IDF-v5.3%2B%20%2B%20FreeRTOS-2b6cb0)
![Gauges](https://img.shields.io/badge/fuel%20gauge-4x%20MAX17262-dd6b20)
![Radio](https://img.shields.io/badge/radio-Wi--Fi%20%2B%20BLE%20(NimBLE)-6b46c1)
![Cloud](https://img.shields.io/badge/cloud-Firebase%20RTDB%20over%20HTTPS-f6820d)
![AI](https://img.shields.io/badge/on--device%20AI-forecast%2C%20R%2C%20RUL%2C%20anomaly-8b5cf6)
![Tests](https://img.shields.io/badge/tests-343%20host%20checks-2f855a)

![Connection diagram](hardware/connection_diagram.svg)

> 🔒 **Code hidden by the author.** The complete firmware, tests and tools exist and are
> available on request. Every source file here is published as a stub (about 10% of each
> file is visible). Rights to the code are reserved by the author and the client.
> Request access at **[faizansaleemsdq@yahoo.com](mailto:faizansaleemsdq@yahoo.com)**.

A single-chip monitor for **four batteries**:
- **Measures:** each battery has its own **MAX17262** fuel gauge in series with it,
  measuring voltage, current, temperature, state of charge, capacity, cycles and health.
- **Does everything on one chip:** an **ESP32-C3** reads all four, learns each battery with
  small on-device models, answers a phone over **Bluetooth LE**, shows a **live web
  dashboard** on the local network, and every **15 minutes** (adjustable) uploads the data
  **straight to Google Firebase over HTTPS**.

It plays to the ESP32-C3's strengths: Wi-Fi, BLE, TCP/IP and TLS on one inexpensive chip,
for a monitor that runs from USB or mains power.

**Highlights**
- **Four MAX17262 fuel gauges** on one I2C bus: they all share the fixed address 0x36, so a
  **TCA9548A** switch gives each its own channel. The ESP-IDF I2C master driver plus a mutex
  keeps channel select and register access atomic.
- **Direct HTTPS to Firebase:** a real HTTP PATCH (multi-path update), with the server
  certificate checked against ESP-IDF's CA bundle and no external modem
- **Always-connected Wi-Fi** in modem sleep, reconnect with exponential back-off (2-60 s),
  SNTP time
- **Bluetooth LE (NimBLE) with the Nordic UART Service:** the same text commands as the
  nRF54 CellWatch build, so the same phone tools work. LE Secure Connections bonding, stored
  in NVS.
- **Local web dashboard** (`http://<device-ip>/`) and a JSON API (`/api/latest`). Anyone on
  the LAN can see the batteries without the app or the cloud.
- **On-device AI per battery:** SOC forecast (1 h / 24 h, minutes to low), internal
  resistance (recursive least squares), remaining useful life (cycles to 80 % health) and an
  anomaly detector
- **Store and forward:** 288 snapshots (3 days at 15 min) queued in RAM through outages,
  uploaded oldest first with UTC time stamps
- **Battery alerts:** the four open-drain ALRT outputs are wired together onto one GPIO (the
  C3 is short of pins); the firmware reads all four STATUS registers to find the source
- **Portable C core** shared with the CellWatch project as an ESP-IDF component, with
  **343 host checks** under `-Wall -Wextra -Werror -Wconversion`
- FreeRTOS design: one event-loop task owns all decisions; ISRs and other tasks only post to
  its queue. Task watchdog fed every 10 s.

---

<details>
<summary><h2>📘 More Explanation for Students (click to expand)</h2></summary>

**What is a fuel gauge?** A battery's voltage is a poor guide to how full it is: it sags
under load and hardly changes across the middle of the charge. A fuel-gauge chip like the
MAX17262 sits in the battery's current path, measures every bit of current in and out, adds
it up over time (*coulomb counting*) and combines it with a voltage model. From this it
reports state of charge, remaining capacity and health.

**Why the I2C switch?** On an I2C bus each chip has an address, like a house number. All
MAX17262s use 0x36, so four of them would be four houses with the same number. The TCA9548A
is a switch: the ESP32 first says "connect channel 3", then talks to 0x36, and only gauge 3
hears it.

**Why is the ESP32-C3 a good fit here?** It has Wi-Fi *and* Bluetooth, plus the software to
make secure web connections (TLS), all on one small chip. The board can therefore talk to a
phone, serve a web page and upload to the cloud with no extra modem. The cost is power: Wi-Fi
radios need tens of milliamps, so this design assumes USB or mains power.

**What does the "AI" do?** For each battery it learns from that battery's own history:
- it follows the trend of the charge level to predict it 1 hour and 24 hours ahead;
- it estimates the internal resistance from how much the voltage dips when the current
  changes (old batteries have higher resistance);
- it draws a line through health versus charge cycles to predict when the battery will reach
  80 %;
- it raises an alarm when something is clearly unusual for that battery, for example losing
  charge while doing nothing, or overheating.

**How does the data reach Firebase?** Every 15 minutes the ESP32 reads all four gauges and
stores the result. Its Wi-Fi is already connected, so it gets the time from the internet
(SNTP) and sends the data as JSON over HTTPS to Firebase, a cloud database. If the internet
is down, readings wait in memory and are sent later with their original times.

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
    G1 & G2 & G3 & G4 -. "ALRT, wired-OR" .-> C3
    MUX --> C3["ESP32-C3<br/>Wi-Fi + BLE + TLS"]
    C3 -- "BLE NUS" --> PHONE["Phone"]
    C3 -- "HTTPS" --> FB[("Firebase")]
    C3 -- "LAN" --> WEB["Web dashboard"]
```

Flowcharts for boot, the event loop, the snapshot pipeline, the upload sequence and the
shared alert line are in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). The pin map, BOM and
layout notes are in [docs/HARDWARE.md](docs/HARDWARE.md).

## BLE commands

Write text to the NUS RX characteristic (`6E400002-...`); replies come as notifications on
TX (`6E400003-...`) in the binary frame format decoded by
[tools/cw_decode.py](tools/cw_decode.py).

| Command | Does |
|---|---|
| `g1`..`g4`, `ga` | read one slot / all four |
| `ai1`..`ai4`, `aia` | AI: SOC in 1 h / 24 h, minutes to low, resistance, remaining cycles, anomaly |
| `gd1`..`gd4`, `gda` | diagnostics: time to empty/full, STATUS |
| `gs500` / `gx` | stream every 500 ms / stop |
| `li900` | log + upload interval in seconds (60-86400), saved in NVS |
| `l?` / `ln` | status (Wi-Fi, RSSI, queue, last result) / snapshot + upload now |
| `ws<ssid>` `wp<pass>` `fh<host>` `fk<secret>` | Wi-Fi and Firebase settings (encrypted link only) |
| `wt` | Wi-Fi + time test |
| `dc2=2500` / `al20` | slot 2 capacity in mAh / low-battery alert level |
| `c?` / `h` | configuration (secrets masked) / help |

## Firebase data

`PATCH https://<host>/mbm/<device-id>.json?auth=<secret>`:

```json
{ "log/1796379721_00042": { "t": 1796379721, "seq": 42, "why": "tick",
    "b": [ { "ok":1, "st":"D", "mv":3712, "ma":-12.5, "tc":25.1, "soc":84.5, "soh":98.0,
             "ai": { "s1h":80.5, "tte":310, "r":142, "rul":970, "an":6 } }, "..." ] },
  "latest": { "...": "..." },
  "status": { "fw": "1.0.0-c3", "pend": 0, "drop": 0, "int": 900, "t": 1796379725 } }
```

The device ID is the chip's factory MAC address.

## Build, test, flash

```bash
# host unit tests of the portable core (gcc / clang / MinGW)
make test                       # -> 343 checks, 0 failures

# firmware (ESP-IDF v5.3+ terminal)
idf.py set-target esp32c3
idf.py build
idf.py -p COM5 flash monitor
```

Pins and the BLE name can be changed in `idf.py menuconfig` -> *Multi-Battery Monitor*.

## Bring-up

1. ESP32-C3-DevKitM-1 + TCA9548A breakout: SDA GPIO4, SCL GPIO5, RESET GPIO7, 3V3, GND.
2. One MAX17262 board per mux channel, each with its own Li-ion cell. Tie all four ALRT
   outputs to GPIO6 with one 10 kΩ pull-up.
3. Flash and open the monitor: expect `4/4 gauges online` and `advertising as
   "MultiBattery-C3"`.
4. nRF Connect: enable TX notifications, write `ga` and `aia`.
5. Pair, send `ws`, `wp`, `fh`, `fk`. The log shows `Wi-Fi connected`; `wt` should report OK.
6. Open `http://<device-ip>/` for the dashboard. After `ln`, check Firebase under `mbm/<id>`.

## Project layout

```
multi-battery-monitor-esp32c3/
├── main/                      ESP-IDF application
│   ├── app.c                  event loop, commands, AI integration
│   ├── gauges.c               I2C master, TCA9548A select, MAX17262 EZ config, ALRT
│   ├── cloud.c                Wi-Fi STA, SNTP, HTTPS PATCH (CA bundle)
│   ├── ble_nus.c              NimBLE Nordic UART Service, bonding
│   ├── web.c                  dashboard + /api/latest
│   ├── logger.c storage.c ui.c main.c mbm.h
│   └── Kconfig.projbuild      pins and options (menuconfig)
├── components/battery_core/   portable C11 core (shared with CellWatch)
├── tests/test_core.c          343 host checks
├── tools/cw_decode.py         BLE frame decoder
├── hardware/                  connection diagram
├── docs/                      ARCHITECTURE, HARDWARE
├── CMakeLists.txt sdkconfig.defaults Makefile
```

## Status and limits

- **Portable core:** unit tested (343 checks).
- **ESP-IDF firmware:** complete, written against ESP-IDF v5.3+ APIs, **not yet compiled
  or run** (ESP-IDF was not installed on the development machine). Building it is the next
  step.
- Credentials are stored in NVS. For a product, enable flash encryption and NVS encryption.
- Data is protected in transit by TLS. There is no device signature on the data itself.
- Designed for USB or mains power; not optimised for battery operation.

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
