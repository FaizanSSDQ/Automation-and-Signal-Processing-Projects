# Hardware (ESP32-C3)

![Connection diagram](../hardware/connection_diagram.svg)

## Pin map (ESP32-C3-MINI-1 / DevKitM-1)

All pins can be changed in `idf.py menuconfig` -> *Multi-Battery Monitor*.

| Net | GPIO | Notes |
|---|---|---|
| SDA | 4 | I2C master, 400 kHz, to TCA9548A (4.7 kΩ to 3V3) |
| SCL | 5 | |
| ALRT (shared) | 6 | four open-drain MAX17262 ALRT outputs wired together, 10 kΩ pull-up |
| MUX_RESET | 7 | TCA9548A reset, active low |
| LED | 10 | status LED (the DevKitM-1's RGB LED on GPIO8 is a strapping pin, left alone) |
| BUTTON | 9 | BOOT button: short press uploads, 5 s forgets bonds |
| USB D-/D+ | 18 / 19 | built-in USB-Serial/JTAG: flashing and logs, no USB-UART chip needed |
| UART0 | 20 / 21 | free (console is on USB) |

**Why the ALRT lines are shared:** the ESP32-C3 has 22 GPIOs, but several are strapping, USB
or flash pins, so only a few remain free on the module. The MAX17262 ALRT output is
open-drain, so four of them can share one line safely. The firmware then reads all four
STATUS registers to find the source. (The nRF54LM20A version gives each gauge its own
interrupt pin.)

## Bill of materials (main parts)

| Ref | Part | Qty | Function |
|---|---|---|---|
| U1 | Espressif ESP32-C3-MINI-1 (4 MB flash) | 1 | MCU + Wi-Fi + BLE |
| U2 | TI TCA9548APWR | 1 | I2C switch |
| U3 | AP2112K-3.3 | 1 | 3.3 V LDO, 600 mA |
| U4-U7 | Analog Devices MAX17262REWL+T | 4 | fuel gauges |
| J1 | USB-C receptacle (with D+/D-) | 1 | power + programming |
| BAT1-4, LOAD1-4 | JST-PH 2-pin | 8 | battery / device connectors |
| R | 4.7 kΩ x 10, 10 kΩ x 4 | | pull-ups, EN RC, strapping |
| C | 0.1 µF x 4, 0.47 µF x 4, 10 µF x 3, 22 µF, 1 µF | | gauges, LDO, module |

## Battery slots

The same as CellWatch: each MAX17262 sits in series between `BATn` and `LOADn`, uses internal
current sensing (up to 3.1 A pulses) and is powered by its own battery. Keep the BATT/SYS path
short and wide, with 0.1 µF on BATT and 0.47 µF on REG.

## Power

This design is meant to be **USB or mains powered**: Wi-Fi stays associated (modem sleep),
and BLE advertises continuously alongside it. Expect an average of roughly 20-30 mA with
Wi-Fi associated and BLE advertising (ESP-IDF typical figures; measure your board). That is
fine on USB, but not for a battery-backed monitor; see the comparison planned with the
nRF54LM20A version.

## Layout notes

1. Module antenna at the board edge with the keep-out from the ESP32-C3-MINI-1 datasheet.
2. 22 µF + 0.1 µF at the module's 3V3 pin for the Wi-Fi transmit peaks.
3. EN: 10 kΩ pull-up + 1 µF to ground (power-on delay).
4. Keep GPIO2/GPIO8 pulled up and GPIO9 high at reset (normal SPI boot).
