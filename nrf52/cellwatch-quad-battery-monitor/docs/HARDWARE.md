# CellWatch hardware

A 90 x 62 mm, 2-layer board: an nRF54LM20A in the middle, four battery slots along
the bottom edge, and a Wi-Fi module behind a load switch in the top-right corner.

![PCB top view](../hardware/pcb_layout_top.svg)

![Connection diagram](../hardware/connection_diagram.svg)

The drawings are placement and connection drawings for design review, not manufacturing
files. A KiCad schematic and layout are the next step (see the checklist at the end).

## Block by block

### Battery slots (x4)

Each slot is a pass-through: the battery plugs into `BATn`, the device it powers (or its
charger) plugs into `LOADn`, and the **MAX17262 sits in series** between them:

```
BATn+ ──► MAX17262 BATT ──(internal 7 mΩ sense)──► SYS ──► LOADn+
BATn- ─────────────────────── GND ─────────────────────── LOADn-
```

- The MAX17262 is powered from the battery it measures (5.2 uA), so it keeps learning the
  cell even when the board is unplugged.
- Internal current sensing: no external sense resistor, up to 3.1 A pulse current.
  Route BATT/SYS with short, wide copper (>= 1.5 mm) and keep the gauge close to `BATn`.
- 0.1 uF on BATT, 0.47 uF on REG (datasheet application circuit).
- TH: footprint for a 10 kΩ NTC on the cell (optional). The firmware uses the internal
  temperature sensor by default.
- ALRT: open drain, active low, to its own nRF54LM20A pin.
- All slot grounds are common with the board ground. The four batteries must therefore not
  be connected to each other in series anywhere else.

### Why a TCA9548A

Every MAX17262 has the same fixed I2C address, **0x36**, and it cannot be changed. Four of
them on one bus would all answer at once. The TCA9548A is a 1-to-8 I2C switch at `0x70`
(A0-A2 to GND): the nRF54LM20A tells it which channel to connect, then talks to the one gauge
on that channel. Zephyr's in-tree `ti,tca9548a` driver does the channel selection
automatically; the firmware sees four separate I2C buses (`cw_slot0..3`).
`i2c-mux-idle-disconnect` guarantees two channels are never on together.

- 4.7 kΩ pull-ups on the upstream bus and on each used downstream channel (to 3V3).
- RESET (active low) driven by the nRF54LM20A to recover a stuck bus.
- Channels 4-7 are spare: the board can grow to 8 slots with no firmware redesign
  (`CW_NUM_SLOTS`).

### nRF54LM20A

Cortex-M33 at 128 MHz with FPU, 2 MB RRAM, 512 KB RAM, a RISC-V coprocessor (FLPR), Bluetooth LE, and the **CRACEN** crypto accelerator with the **KMU** key store used by [src/secure.c](../src/secure.c). Use a certified nRF54LM20A module where available, or the chip with the reference RF layout from the nRF54LM20 DK. 32 MHz
and 32.768 kHz crystals on the module. Antenna at the board edge with the keep-out on both
layers, as in the layout. SWD on a Tag-Connect TC2030 footprint.

### Wi-Fi module and load switch

- **ESP32-C3-MINI-1** with Espressif's **ESP-AT** firmware, used only as a Wi-Fi modem over
  UART (its BLE is not used). Put it at the opposite end of the board from the nRF54LM20A
  antenna.
- **TPS22918** load switch between +3V3 and the module, ON pin = `WIFI_EN`. Only the
  nRF54LM20A's GPIOTE20 drives this pin, and the DPPI rail guard can switch it off in hardware.
  22 uF bulk capacitor at the module's 3V3 pin for the TX current peaks.
- 1 kΩ series resistors on the UART lines limit current if a pin is driven while the module
  is unpowered. The firmware also suspends the UARTE (pins parked) while the rail is off.
- EN: 10 kΩ / 1 uF RC. GPIO8 and GPIO9 pulled high (normal SPI boot).
- UART0 (GPIO20/21) and GPIO9 on test pads to flash the ESP-AT firmware.

### Power

- **J1 USB-C, 5 V** -> PTC fuse + TVS -> **RT9080-33** LDO (600 mA, 2 uA quiescent).
  The ESP32-C3 needs up to about 350 mA peaks; the LDO and the 22 uF bulk capacitor cover
  them.
- Optional (not in this layout): a 1S Li-ion backup input ORed with USB through an ideal
  diode (e.g. LM66200), so logging continues through a power cut. The firmware is already
  built for this: about 20 uA without Wi-Fi (see [WHY_NRF54.md](WHY_NRF54.md#6-power-budget-estimate)).

## Pin map (nRF54LM20A, all on port P1 / GPIOTE20)

| Net | nRF54LM20A pin | Direction | Notes |
|---|---|---|---|
| SDA | P1.11 | I/O | TWIM21, 400 kHz, to TCA9548A |
| SCL | P1.12 | out | |
| MUX_RESET | P1.23 | out | active low |
| ALRT1 | P1.13 | in | pull-up, falling-edge interrupt |
| ALRT2 | P1.14 | in | |
| ALRT3 | P1.20 | in | |
| ALRT4 | P1.21 | in | |
| WIFI_UART_TX | P1.04 | out | UARTE22 -> ESP GPIO6 (RX), 1 kΩ |
| WIFI_UART_RX | P1.05 | in | UARTE22 <- ESP GPIO7 (TX), 1 kΩ |
| WIFI_EN | P1.06 | out | GPIOTE20 task pin, DPPI rail guard (GRTC) |
| LED1 | P1.22 | out | status (DK LED0) |
| SW1 | P1.26 | in | short: upload now, 5 s: forget bonds (DK button 0) |
| SWDIO / SWCLK | SWD | | TC2030 |

These pins avoid the nRF54LM20 DK console (P1.16-19), LEDs, buttons and 32 kHz crystal, so the whole design can be built on the DK with
breakout boards before the PCB exists (see the bring-up section of the [README](../README.md)).

## Bill of materials (main parts)

| Ref | Part | Qty | Function |
|---|---|---|---|
| U1 | Nordic nRF54LM20A (module or chip-down) | 1 | MCU + BLE + CRACEN/KMU |
| U2 | TI TCA9548APWR | 1 | I2C switch |
| U3 | Espressif ESP32-C3-MINI-1 (ESP-AT) | 1 | Wi-Fi modem |
| U4 | TI TPS22918DBVR | 1 | Wi-Fi rail load switch |
| U5 | Richtek RT9080-33GJ5 | 1 | 3.3 V LDO |
| U6-U9 | Analog Devices MAX17262REWL+T | 4 | fuel gauges |
| J1 | USB-C receptacle (power only) | 1 | 5 V in |
| BAT1-4, LOAD1-4 | JST-PH 2-pin | 8 | battery and device connectors |
| J2 | Tag-Connect TC2030 footprint | 1 | SWD |
| F1, D1 | 500 mA PTC, SMAJ5.0A TVS | 1 each | input protection |
| R, RN | 4.7 kΩ pull-ups (2 + 8), 1 kΩ x2, 10 kΩ x3 | | |
| C | 0.1 uF x4, 0.47 uF x4, 22 uF, 10 uF x2, 1 uF | | |

## Layout rules

1. Both antennas at board edges, at opposite ends (33 mm here), with copper keep-out on
   both layers as the module datasheets specify.
2. Battery current paths on the top layer, short and wide; gauge GND straight into the
   ground pour.
3. I2C and ALRT lines away from the Wi-Fi module; ALRT on the bottom layer.
4. Solid ground pour on both layers, stitched with vias, especially around the RF modules.
5. Bulk capacitor right at the Wi-Fi module's 3V3 pin, after the load switch.

## Next steps for the real board

- [ ] Draw schematic and layout in KiCad from this pin map and BOM
- [ ] Check every footprint and keep-out against the current datasheets
- [ ] Add a custom Zephyr board definition (copy the DK overlay pins)
- [ ] Bring up on the nRF54LM20 DK first with breakout boards (README)
