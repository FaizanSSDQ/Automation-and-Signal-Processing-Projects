# FieldPower: BLE Field Sensor Power Hub (nRF52840 + TP4586)

![SoC](https://img.shields.io/badge/SoC-nRF52840-00A9CE)
![RTOS](https://img.shields.io/badge/Zephyr-nRF%20Connect%20SDK%203.1-6b46c1)
![Radio](https://img.shields.io/badge/BLE-custom%20GATT%20service-2b6cb0)
![Power](https://img.shields.io/badge/power-TP4586%20%2B%20INA3221-dd6b20)
![Tests](https://img.shields.io/badge/tests-410%20host%20checks-2f855a)

![96 hours in the field](docs/deployment.png)

A battery- and solar-powered hub that keeps **remote sensors** alive in the field. It powers two
5 V sensor ports on independent schedules (for example "air-quality sensor: 60 s every 10 minutes",
"data logger: 2 minutes every 15 minutes"), measures every milliamp each port draws, protects the
sensors and the battery, sheds load when the weather turns, and reports everything over
Bluetooth LE. Between power windows the whole hub idles at about **12 µA**.

The design is built around an **nRF52840** running **Zephyr**, a **TP4586** single-chip Li-ion
charger + 5 V boost converter, two load switches and an **INA3221** three-channel current monitor.
All the decision logic lives in a portable C core that is covered by **410 host checks** and
driven through multi-day field scenarios by a simulator that links the very same code.

**Highlights**
- **Two independent 5 V ports** from one boost converter: the TP4586 is switched off (outputs
  held at 0 V, 0.8 µA standby) whenever no port is scheduled; a port's load switch closes only
  after the rail has settled
- **Port supervisor** with inrush blanking, a software current limit with persistence, open-load
  ("sensor missing") detection, **exponential back-off** (10 → 20 → 40 → 80 s) and lockout after
  five faults, cleared over BLE
- **Three protection layers**: the INA3221 critical-alert comparator (interrupt, every conversion),
  the software limit (sustained overloads), and the TP4586's own 250 mA / 8 ms output latch, which
  the firmware detects and re-arms by cycling the load switch
- **Battery intelligence**, integer only: coulomb counting re-anchored to the open-circuit voltage
  whenever the cell rests (0.6 % worst SoC error over 96 h), a bias-free running-average runtime
  estimate, and **two-stage load shedding** (normal ports at 25 %, everything at 10 %) with an
  IR-compensated voltage backstop
- **BLE GATT service**: 36-byte telemetry notified at 1 Hz, per-port schedules written and read
  back, commands (power now, clear lockout, set clock, reset energy); schedules persist in flash
- **Simulator**: the unmodified core against models of the cell, the solar-fed TP4586 charger, the
  boost, the INA3221 and two realistic sensor loads: a 96 h deployment, a fault sequence, a
  power-up at 1 ms resolution and a runtime-estimate check
- Firmware builds for the nRF52840 DK with nRF Connect SDK v3.1.1: **175 KB flash (17 %),
  29 KB RAM (11 %)**, no warnings

---

<details>
<summary><h2>📘 More Explanation for Students (click to expand)</h2></summary>

**What problem does this solve?** Environmental sensors (air quality, soil moisture, weather,
water level) are often installed where there is no mains power. They run from a battery charged
by a small solar panel. Most sensors only need to be on for a minute now and then to take a
reading, so powering them continuously wastes most of the battery. A power hub switches each
sensor on only when it is needed.

**How does the battery become 5 V?** A Li-ion cell gives 3.0 to 4.2 V, but most sensors need 5 V.
A *boost converter* steps the voltage up. The TP4586 chip contains both a charger (to fill the
cell from the solar panel) and a boost converter (to make 5 V from the cell). Its EN and COM
pins let the microcontroller turn the 5 V output on, or hold it at 0 V and put the chip to sleep.

**Why two load switches?** The TP4586 turns both of its outputs on and off together, but the two
sensors have different schedules. A *load switch* is a small electronic switch; one per port lets
the nRF52840 power each sensor on its own.

**How is the current measured?** Each port's current flows through a tiny resistor (a *shunt*,
0.1 Ω). The voltage across it is proportional to the current (Ohm's law: V = I × R). The INA3221
chip measures that small voltage very precisely for three channels at once: port A, port B and the
battery itself.

**What happens when a sensor fails?** If a sensor suddenly draws too much current (a stuck heater,
a crushed cable), the hub switches that port off, waits, and tries again. If it fails again, it
waits twice as long, then four times as long: *exponential back-off*. After five failures in a row
it stops trying until someone clears it from a phone. The other port is not affected at all.

**How does it know how full the battery is?** It counts the charge flowing in and out
(*coulomb counting*), like a water meter. Counting slowly drifts, so whenever the battery has
rested for 30 minutes the hub reads its voltage, which at rest tells the charge level accurately,
and corrects the count.

**Load shedding.** When the battery runs low on cloudy days, the hub switches off the less
important sensor first (at 25 %) and keeps the critical one running, and only switches everything
off at 10 %, well before the cell could be damaged. When the sun returns, the ports come back on.

</details>

---

## Results

All results below come from the simulator, which runs the firmware's own core code against
models of the hardware (see [Simulator](#simulator)).

### 96 hours in the field

*Top figure.* A 2000 mAh cell and a 5 V / 2 W panel over a sunny day, an overcast day (8 % sun),
a storm (2 %) and a sunny day. Port A (air-quality sensor, 140 mA, 60 s every 10 min, normal
priority) and port B (logger + radio, 70 mA with 190 mA radio bursts, 2 min every 15 min, critical).

| Result | Value |
|---|---|
| Worst state-of-charge error (hub estimate vs. true) | 0.6 % |
| Port A shed during the storm | 20.8 h, from 25 % until the sun returned |
| Lowest state of charge | 11.4 %, above the 10 % reserve: port B never stopped |
| Energy delivered | port A 5.1 Wh, port B 4.9 Wh |

### Power-up sequence

![Power-up](docs/power_up.png)

*The schedule edge at t = 0 enables the boost (EN low). The load switch closes on the next 10 ms
supervision tick, after the 5 ms settle time. The 350 mA capacitor inrush lasts 3 ms, well inside
the TP4586's 8 ms latch time, and the software limit is blanked for 30 ms so it does not trip on
it. From then on every sample is checked.*

### Fault handling

![Fault handling](docs/fault_handling.png)

*Port B's heater stalls at 225 mA (above the 200 mA limit, below the alert level): the software
limit trips 40 ms later. Each retry finds the fault again and the back-off doubles. At 60 s the
cable is crushed (1.2 A). The next retry closes the switch into the short; the inrush blanking
ignores it, so the **TP4586's own latch** cuts the output after 8 ms, and the supervisor recognises
the latch (switch closed, no voltage, no current). The fifth fault locks the port out. Port A runs
its schedule throughout.*

| Fault | Time | Detected by | Next retry |
|---|---|---|---|
| 1 | 20.04 s | software limit (225 mA > 200 mA for 20 ms) | +10 s |
| 2 | 30.11 s | software limit | +20 s |
| 3 | 50.18 s | software limit | +40 s |
| 4 | 90.25 s | TP4586 output latch (short during inrush) | +80 s |
| 5 | 170.32 s | TP4586 output latch | lockout |

### Runtime estimate

![Runtime](docs/runtime.png)

*No sun at all, from a full cell. The reserve (10 %) is reached after 63 h. The estimate assumes the
present load continues, so it is deliberately conservative before 43 h: it cannot know that
port A will be shed at 25 %, which stretches the real runtime. After shedding it converges on the
true value as the 2 h average forgets the old load.*

## Hardware

```mermaid
flowchart LR
    SUN["5 V solar panel<br/>or USB-C"] --> CHG
    subgraph PMIC["TP4586"]
        CHG["linear charger<br/>500 mA (RPROG 2 kΩ)"]
        BST["synchronous boost<br/>5.05 V, 1.2 MHz"]
    end
    CHG <--> CELL["Li-ion cell 2000 mAh<br/>+ 100 kΩ NTC"]
    CELL --> BST
    BST -->|VOL| SWA["TPS22918<br/>load switch A"] --> PA["Port A<br/>5 V sensor"]
    BST -->|VOR| SWB["TPS22918<br/>load switch B"] --> PB["Port B<br/>5 V sensor"]
    INA["INA3221<br/>ch1 port A · ch2 port B · ch3 battery"]
    NRF["nRF52840<br/>Zephyr"]
    NRF -->|EN, COM| PMIC
    NRF -->|ON| SWA
    NRF -->|ON| SWB
    NRF <-->|I²C| INA
    INA -->|CRITICAL alert| NRF
    NRF <-.->|BLE| PHONE["phone / gateway"]
```

| Part | Role | Key setting |
|---|---|---|
| TP4586 (QFN3x3-16) | Li-ion linear charger + 5.05 V boost, two outputs | RPROG 2 kΩ → 500 mA charge; NTC 100 kΩ (0–45 °C charge, −10–60 °C discharge); 2-LED mode for local charge/discharge indication |
| TPS22918 × 2 | One load switch per port | Controlled rise time limits the inrush seen by the boost |
| INA3221 | Port A, port B and battery current/voltage | Shunts 100 mΩ (ports, 0.4 mA/count) and 50 mΩ (battery); critical alert at 1.25 × the port limit |
| nRF52840 | Scheduling, supervision, BLE | System ON idle between windows, 1 s advertising |

**TP4586 control (datasheet V1.2, EN/COM truth table)**

| EN | COM | Outputs | Used for |
|---|---|---|---|
| H | H | held at 0 V, 0.8 µA standby | **hub idle**: sensors fully off, nothing back-powered |
| L | H | 5 V, always on | **any port scheduled** |
| H | L | high impedance | not used |
| L | L | load auto-detect, button | not used: the hub decides, not the load |

On the nRF52840 DK the power board connects to the Arduino header: INA3221 on the Arduino I²C pins
(P0.26/P0.27), TP4586 EN/COM on P1.01/P1.02, the load switches on P1.03/P1.04 and the INA3221
critical alert on P1.05 (see [boards/nrf52840dk_nrf52840.overlay](boards/nrf52840dk_nrf52840.overlay)).

## Firmware

```mermaid
flowchart TB
    subgraph Zephyr["Zephyr application (src/)"]
        MAIN["main.c<br/>measure → step → apply → publish → sleep"]
        HWP["power_hw.c<br/>TP4586 EN/COM, load switches"]
        HWI["ina3221_hw.c<br/>single-shot / continuous, alert IRQ"]
        BLE["ble_hub.c<br/>GATT service, advertising"]
        STO["storage.c<br/>schedules in NVS"]
    end
    subgraph Core["portable core (core/), C99, no RTOS"]
        HUB["fp_hub.c<br/>rail sequencing, load shedding"]
        PORT["fp_port.c<br/>port supervisor"]
        SCH["fp_schedule.c"]
        EN["fp_energy.c<br/>energy, SoC, runtime"]
        INA["fp_ina3221.c<br/>register maths"]
        PRO["fp_protocol.c<br/>BLE packets"]
    end
    MAIN --> HUB --> PORT
    HUB --> SCH
    HUB --> EN
    HWI --> INA
    BLE --> PRO
    TESTS["tests/ · 410 checks"] -.-> Core
    SIM["sim/ · field scenarios"] -.-> Core
```

**Port supervisor**

```mermaid
stateDiagram-v2
    [*] --> OFF
    OFF --> WAIT_RAIL: schedule window opens
    WAIT_RAIL --> INRUSH: rail settled, switch closes
    INRUSH --> ON: 30 ms
    ON --> OFF: window ends (fault count reset)
    ON --> BACKOFF: over-current / alert / TP4586 latch
    BACKOFF --> WAIT_RAIL: retry (10, 20, 40 ... 900 s)
    BACKOFF --> LOCKOUT: 5th fault in a row
    LOCKOUT --> OFF: cleared over BLE
```

**Low power.** While a port is powered the loop runs every 10 ms with the INA3221 converting
continuously. Otherwise the loop sleeps until the next schedule edge, a back-off retry or the
60 s battery reading. The INA3221 is in power-down between single-shot battery readings and the
TP4586 is in standby. The core computes the sleep time itself (`fp_hub_sleep_ms`), so the host
tests check it.

| State | Main contributors | Current (datasheet / modelled) |
|---|---|---|
| Idle between windows | nRF52840 System ON + 1 s advertising, INA3221 power-down, TP4586 standby | ≈ 12 µA |
| A port powered | boost quiescent, INA3221 continuous, 10 ms supervision | ≈ 1.9 mA + the sensor |

**BLE GATT service** `6f2a0001-8c1e-4b5d-9f3a-2d7c41e0b6a5`

| Characteristic | UUID | Access | Content |
|---|---|---|---|
| Telemetry | `…0002` | read, notify 1 Hz | battery mV/mA, SoC, runtime, flags; per port: state, fault, V, mA, mWh |
| Schedule | `…0003` | read, write | 17 bytes per port: mode, priority, limit, period, on time, offset |
| Command | `…0004` | write | power now, clear lockout, set clock, reset energy |

Writes are validated by the core first; an invalid schedule (limit above 240 mA, on time longer
than the period, …) is rejected with an ATT error and the running schedule is untouched. Packet
layouts are documented in [core/fp_protocol.c](core/fp_protocol.c).

## Simulator

[sim/hub_sim.c](sim/hub_sim.c) links the core unchanged and reproduces the firmware loop exactly
(step, apply outputs, sleep for `fp_hub_sleep_ms()` or until the alert pin fires). The models use
datasheet values where they exist:

| Model | Values |
|---|---|
| Cell | 2000 mAh, open-circuit-voltage table, 120 mΩ |
| TP4586 charger | trickle below 2.9 V, 500 mA CC, 4.2 V CV, terminate at IBAT/5, recharge at 4.05 V |
| TP4586 boost | 5.05 V, 88 % efficiency, 0.9 Ω output switch, 250 mA / 8 ms latch |
| INA3221 | 0.4 mA / 0.8 mA / 8 mV quantisation, alert on a ~3 ms conversion average |
| Loads | air-quality sensor 350 mA inrush then 140 mA; logger 70 mA with 190 mA radio bursts |
| Solar | 5 V / 2 W panel, sin² day profile from 06:00 to 18:00, scaled per day |

## Build and run

```bash
cd nrf52/field-sensor-power-hub
make test                       # 410 host checks, any C compiler
make figures                    # simulator scenarios + docs/*.png (numpy, matplotlib)

# firmware, from an nRF Connect SDK v3.1 shell
west build -b nrf52840dk/nrf52840 .
west flash
```

Connect with nRF Connect for Mobile, subscribe to the telemetry characteristic, and press
**Button 1** on the DK to power both ports for 60 s as a field check.

**Status:** the core is host-tested and exercised in simulation, and the firmware builds for the
nRF52840 DK. The power board (TP4586, load switches, INA3221) is the next step. Bring-up checklist:
1. INA3221 IDs read back (0x5449 / 0x3220) and battery voltage matches a multimeter
2. EN/COM: outputs at 0 V idle, 5.05 V with EN low; standby current at the cell
3. Load switch rise time and inrush on a scope; confirm it stays under the TP4586's 8 ms latch
4. Short a port through a 10 Ω resistor and a hard short: alert trip, TP4586 latch, back-off
5. Overnight run on battery: SoC estimate against a coulomb meter

## Files

| Path | Role |
|---|---|
| `core/fp_core.h` | All types and the core API |
| `core/fp_schedule.c` | Periodic schedules, next-edge calculation |
| `core/fp_port.c` | Port supervisor state machine |
| `core/fp_hub.c` | Rail sequencing, load shedding, sleep time |
| `core/fp_energy.c` | Energy, coulomb counting, SoC, runtime |
| `core/fp_ina3221.c` | INA3221 register encoding and decoding |
| `core/fp_protocol.c` | BLE telemetry, schedule and command packets |
| `src/` | Zephyr application: main loop, power stage, INA3221 driver, GATT service, storage |
| `boards/nrf52840dk_nrf52840.overlay` | Pins and the INA3221 node |
| `tests/test_core.c` | 410 host checks |
| `sim/hub_sim.c` | Field simulator |
| `tools/make_figures.py` | README figures from the simulator output |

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

Application code licensed under the [MIT License](../../LICENSE).
