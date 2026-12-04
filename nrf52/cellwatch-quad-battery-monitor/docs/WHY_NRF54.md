# Why an nRF54LM20A and not just an ESP32?

An ESP32 has BLE **and** Wi-Fi on one chip, so the obvious design is "one ESP32, done".
CellWatch deliberately splits the job: an **nRF54LM20A is the always-on, security-holding
brain**, and a small Wi-Fi module is a **switched-off peripheral** that is powered for a few
seconds every 15 minutes. This page gives the reasons and points to the code that relies on
each one.

## The short answer

> The monitor must be reachable over BLE at any moment, react to a battery alert at any
> moment, keep logging through outages, **prove that its data is genuine**, and learn each
> battery's behaviour, while spending almost nothing. The nRF54LM20A gives four things a
> single ESP32 cannot give together:
> 1. **Keys that software can never read.** CRACEN + KMU sign the data with an identity
>    key the CPU never sees.
> 2. **A power budget enforced in silicon.** DPPI cuts the Wi-Fi rail without software.
> 3. **BLE at microamps** that stays live during Wi-Fi uploads.
> 4. **Enough compute and RAM to learn every battery** on the device, at microamp average
>    power.

| | nRF54LM20A + Wi-Fi modem (this design) | single ESP32 / ESP32-C3 |
|---|---|---|
| Signing key | generated inside CRACEN from a KMU seed; the CPU never holds it | in flash (encrypted with flash encryption at best), readable by the firmware that runs |
| Data integrity | SHA-256 hash chain + ECDSA signature per batch, checked by anyone with the public key | TLS protects the transport only; Firebase or the module could change data unseen |
| Credentials at rest | AEAD-sealed in trusted storage under a key derived from the KMU hardware-unique key | NVS (encryption optional) |
| Wi-Fi left on by a bug | **cut in hardware by DPPI after 60 s** | the chip that hangs is the chip that would have to turn itself off |
| BLE reachable between uploads | yes, at microamps | only in light/modem sleep (hundreds of uA to mA); deep sleep turns BLE off |
| BLE during a Wi-Fi upload | unaffected, separate radios | time-sliced with Wi-Fi on one RF path |
| A week of unsent data + AI state | 110 KB ring + learners in retained RAM (512 KB) | lost in deep sleep unless written to flash |

## 1. Hardware security: CRACEN + KMU

The nRF54L series adds **CRACEN**, a crypto accelerator with an **Isolated Key Generator
(IKG)**, and a **Key Management Unit (KMU)**, hardware key slots in RRAM that firmware can
use but not read back. CellWatch uses them in three ways ([src/secure.c](../src/secure.c)):

1. **Device identity key.** On the first boot a random seed is written to a KMU slot
   (`HW_UNIQUE_KEY_WRITE_ON_CRYPTO_INIT`). CRACEN's IKG derives an **ECDSA P-256 identity
   key** from it inside the accelerator. The private key never appears in CPU memory. The
   firmware can only ask CRACEN to sign with it, and anyone can read the public key over BLE
   with `k?`.
2. **Tamper-evident, signed data.** Every snapshot is reduced to canonical bytes
   ([core/cw_canon.c](../core/cw_canon.c)) and chained:
   `h_n = SHA-256(h_{n-1} || snapshot_n)`. Each upload batch carries an ECDSA signature
   over the newest `h`. [tools/cw_verify.py](../tools/cw_verify.py) recomputes the chain
   from what Firebase returns and reports any **edited, deleted or forged** entry. TLS only
   protects the trip to the server; this proves the data really came from this board and
   was not changed by the Wi-Fi module, the network or anyone with database access.
3. **Sealed credentials.** The Wi-Fi password and Firebase secret are **not** written to the
   settings partition. They go to PSA Internal Trusted Storage, encrypted and authenticated
   with a key derived from the KMU hardware-unique key, so a raw dump of the RRAM does not
   reveal them ([src/storage.c](../src/storage.c)).

On a production board, also enable **APPROTECT** (debug-port lock), so nobody can attach a
debugger and ask CRACEN to sign on their behalf.

**Why an ESP32 cannot match this:** ESP32 devices offer flash encryption and secure boot,
and the ESP32-C3/S3 have an HMAC/digital-signature peripheral fed by eFuse keys. A design
that uses them is strong, but in a single-chip CellWatch the same chip also runs the Wi-Fi
stack, the TLS stack and all the application code that would be the attack surface.

## 2. A power budget enforced in silicon: DPPI

The **Distributed Programmable Peripheral Interconnect (DPPI)** connects one peripheral's
*event* directly to another peripheral's *task* inside the chip, with **no interrupt, no CPU
and no software** in between. Bridges (PPIB) carry the signal across the nRF54L power domains.
CellWatch uses it as a **hardware power budget** for the Wi-Fi module
([src/rail_guard.c](../src/rail_guard.c)):

```
GRTC.EVENTS_COMPARE[ch] ──DPPI──► GPIOTE20.TASKS_CLR[n]   (WIFI_EN low → load switch off)
```

1. Before every session the firmware arms a channel of the **GRTC** (the 1 MHz global
   real-time counter that keeps running in every sleep mode) for 60 s,
2. then switches the rail on through the GPIOTE **SET** task.
3. Normal case: the session ends after about 8 s; the firmware turns the rail off and
   cancels the compare.
4. Fault case: the thread hangs, an AT reply never comes, the CPU faults or sits in a
   debugger. At 60 s the compare event **switches the load switch off by itself**.
5. The firmware then reports `guard=1` over BLE and in `l?`.

The Wi-Fi module draws 80-350 mA when on. Stuck on, it would empty a 2000 mAh backup cell in
under a day; with the guard the worst case is 60 s per session, guaranteed by hardware.

The classic ESP32 and the ESP32-C3/S3 have no PPI-style event fabric (only the newer
ESP32-C6/H2/P4 add an "Event Task Matrix"). In any case, a single chip cannot cut its own
power and still finish the job.

## 3. On-device AI that learns every battery

Each slot runs four small learners after every snapshot ([core/cw_ai.c](../core/cw_ai.c)):

| Model | Method | Output |
|---|---|---|
| SOC forecaster | Holt double-exponential smoothing | battery % in 1 h and 24 h, minutes until the low level |
| Internal resistance | 2-parameter recursive least squares with forgetting, `dV = R·dI + k·dSOC` | R in mΩ: rising R means ageing or a bad joint |
| Ageing | online linear regression of health vs cycles | **remaining useful life**: cycles until 80 % health |
| Anomaly detector | robust running statistics (Welford) of instantaneous R, idle self-discharge, temperature + physical limits | score 0-100 and reasons: high R, self-discharge, overheating, fast fade |

**Why there are no pretrained weights:** every cell, charger and load is different, so a
model trained on someone else's batteries would be wrong for yours. These learners
calibrate themselves on each battery from its own history, need no cloud, and keep working
offline. They cost a few hundred floating-point operations every 15 minutes on the M33's
FPU, which is negligible energy. The logs they upload are also the training set for a bigger
model later.

What the nRF54LM20A adds here:

- a **128 MHz Cortex-M33 with FPU and DSP instructions**;
- **512 KB RAM**, which holds a week of snapshots plus the learner state while the chip sleeps;
- a **RISC-V coprocessor (FLPR)** that can take over gauge polling or signal processing
  later.

An ESP32 has enough compute too. The difference is that the nRF54 runs it **between
microamp sleeps** with the BLE link and the security engine always available.

## 4. Two radios, no coexistence time-slicing

On an ESP32, Wi-Fi and BLE share **one 2.4 GHz radio**, time-sliced by software coexistence.
During an upload, BLE connection events get fewer slots and can stall. In CellWatch the
radios are separate chips, so a phone streaming `gs250` keeps getting data while the Wi-Fi
module uploads. The two antennas are 33 mm apart at opposite ends of the board.

## 5. Other nRF54LM20A details the firmware uses

| Feature | Used for |
|---|---|
| FICR device ID | the Firebase node name `cellwatch/<id>`, no provisioning step |
| 2 MB RRAM + ZMS | settings, BLE bonds and trusted storage (no page erase cycles to manage) |
| GPIO sense on ALRT lines | battery alerts wake the system from idle in microseconds |
| UARTE suspend | the ESP's RX pin is never driven while it is unpowered |
| Hardware WDT behind the task watchdog | recovery if the app loop hangs |

## 6. Power budget (estimate)

Board side only. The four MAX17262 are powered by the batteries they measure (5.2 µA each).
Figures are typical datasheet values: **measure your own board with a Power Profiler Kit.**

| Block | Average |
|---|---|
| nRF54LM20A System ON idle, GRTC, RAM retained | a few µA |
| BLE advertising, 1 s interval | ~10-15 µA |
| RT9080 LDO + TCA9548A idle | ~3 µA |
| Snapshot + AI + SHA-256 every 15 min | < 0.2 µA |
| **Monitor without Wi-Fi** | **~20 µA** |
| Wi-Fi session, ~7 s at ~90 mA every 15 min | ~700 µA |
| ECDSA signature per batch (CRACEN, milliseconds) | negligible |
| **Total at 15-minute uploads** | **~0.72 mA** |

Wi-Fi is about 97 % of the energy, which is why it is a short, hardware-guarded burst and
why the interval is adjustable (`li1800` almost halves the consumption).

## 7. When an ESP32 would be the better choice

If the board is always on mains power, the data does not need to be provably genuine, and
cost matters more than standby current, a single ESP32-C3 is simpler and cheaper. CellWatch
targets a monitor that keeps working on a backup cell, stays reachable over BLE, cannot be
drained by its own uplink, and produces data that can be trusted later, for example for
warranty claims, fleet maintenance or safety records.
