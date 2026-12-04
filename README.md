# Automation, RTOS & Signal Processing Projects

[![Firmware CI](https://github.com/FaizanSSDQ/Automation-and-Signal-Processing-Projects/actions/workflows/firmware.yml/badge.svg)](https://github.com/FaizanSSDQ/Automation-and-Signal-Processing-Projects/actions/workflows/firmware.yml)
![STM32](https://img.shields.io/badge/STM32-HAL%20%7C%20FreeRTOS-03234B?logo=stmicroelectronics&logoColor=white)
![nRF52](https://img.shields.io/badge/nRF52-Zephyr%20%7C%20BLE-00A9CE?logo=nordicsemiconductor&logoColor=white)
![ESP32](https://img.shields.io/badge/ESP32-Arduino%20%7C%20FreeRTOS-E7352C?logo=espressif&logoColor=white)
![MATLAB](https://img.shields.io/badge/MATLAB%20%2F%20Octave-DSP%20%C2%B7%20wireless%20%C2%B7%20wearables-0076A8)
[![License: MIT](https://img.shields.io/badge/license-MIT-green)](LICENSE)

Firmware and signal-processing projects: real-time data acquisition with DMA, FreeRTOS and
Zephyr task design, Bluetooth Low Energy, waveform generation, digital communication (FSK),
logic analysis, and DSP fundamentals.

Every project is documented as an engineering case study: system block diagram, pin map,
firmware architecture, timing analysis, design decisions, build instructions and a hardware
bring-up checklist. STM32 projects build from the command line and are compiled and unit-tested
in CI on every push.

## Projects

### STM32 (C, STM32 HAL, FreeRTOS)

| Project | Board | Highlights | Status |
|---|---|---|---|
| [Dual-channel ADC sampler](stm32/dual-channel-adc-dma-sampler) | NUCLEO-L152RE | TIM3-triggered scan, ping-pong circular DMA, integer statistics, CRC-framed UART DMA telemetry, Python live viewer | ✅ Complete |
| [FSK modem](stm32/fsk-modem) | NUCLEO-L152RE | 1000-baud FSK over DAC/ADC: NCO transmitter, sliding-correlator receiver, UART-style framing, BER matching theory | ✅ Complete |
| [8-channel logic analyzer](stm32/sump-logic-analyzer) | NUCLEO-F103RB | 4 MS/s timer-paced GPIO DMA, level and edge triggers with pre-trigger, SUMP protocol for PulseView, host simulator | ✅ Complete |
| [DDS waveform generator](stm32/dds-waveform-generator) | NUCLEO-F103RB | 0.01 Hz–20 kHz DDS, PWM DAC fed by DMA burst, PolyBLEP anti-aliasing, sweeps, serial control | ✅ Complete |
| [FreeRTOS task scheduling](stm32/freertos-task-scheduling) | NUCLEO-F103RB | Live priorities, preemption, starvation and time slicing; per-task CPU % from run-time stats; task-switch trace pins | ✅ Complete |
| [Periodic tasks: drift vs jitter](stm32/freertos-periodic-tasks-jitter) | NUCLEO-F103RB | vTaskDelay vs vTaskDelayUntil under interference, cycle-counter timestamps, live period histograms | ✅ Complete |
| [Priority inversion vs inheritance](stm32/freertos-priority-inversion) | NUCLEO-F103RB | Binary semaphore vs mutex in a live low/medium/high scenario, blocking time measured per cycle | ✅ Complete |

### Nordic nRF52 / nRF54 (Zephyr, nRF Connect SDK)

| Project | Highlights | Status |
|---|---|---|
| [FieldPower: BLE field sensor power hub](nrf52/field-sensor-power-hub) | nRF52840 + TP4586 + INA3221: two scheduled 5 V sensor ports, inrush blanking, exponential back-off, three protection layers, SoC-based load shedding, BLE GATT control; 410 host checks and a 96 h field simulator | ✅ Complete · hardware bring-up next |
| [MotionCore: IMU for HealthBand](nrf52/motioncore-imu-healthband) | Wrist-motion engine for a health band: 1600 Hz IMU through the sensor FIFO, exact timestamps, 3D monitor, shock and free-fall detection | 🔒 Showcase · code on request |
| [SkinSense: Optical Wear Detection](nrf52/skinsense-optical-wear-detection) | IR proximity for on-wrist detection and skin contact, BLE GATT control and streaming, hot-plug recovery, calibration | 🔒 Showcase · code on request |
| [CellWatch: secure 4-battery monitor with on-device AI](nrf52/cellwatch-quad-battery-monitor) | nRF54LM20A + 4x MAX17262 behind a TCA9548A, BLE commands, Wi-Fi uploads to Firebase every 15 min; CRACEN/KMU identity key signs a SHA-256 hash chain of all data; per-battery AI (SOC forecast, resistance, remaining life, anomaly); Wi-Fi power cut in hardware by DPPI; 383 host checks | 🔒 Showcase · code on request |

### ESP32 (Arduino core and ESP-IDF, FreeRTOS)

| Project | Highlights | Status |
|---|---|---|
| [FreeRTOS Wi-Fi robot car](esp32/freertos-wifi-robot-car) | Dual-core tasks, phone joystick page, obstacle avoidance and line following, link watchdog and fused distance sensing | ✅ Complete |
| [ESP-NOW sensor network](esp32/espnow-sensor-network) | Deep-sleep nodes with alarm wake-up, CRC-checked packets, gateway dashboard with loss and RSSI per node, ThingSpeak upload | ✅ Complete |
| [Ultrasonic and infrared radar](esp32/ultrasonic-radar) | 180° servo sweep, interrupt-timed echoes with temperature correction, object detection, live radar page in the browser | ✅ Complete |
| [ESP32-CAM streaming server](esp32/esp32cam-streaming-server) | MJPEG video on its own server and core, login with lockout, stream token, snapshots and live camera settings | ✅ Complete |
| [Wi-Fi waveform generator](esp32/wifi-waveform-generator) | DDS into both DACs through DMA, PolyBLEP anti-aliasing, sweeps, sync output, browser control with a preview of the real samples | ✅ Complete |
| [Wi-Fi logic analyzer](esp32/wifi-logic-analyzer) | 8 channels at up to 2 MS/s sampled on a dedicated core, triggers with pre-trigger, UART and I2C decoding, browser viewer with VCD export | ✅ Complete |
| [Multi-battery monitor (ESP32-C3, ESP-IDF)](esp32/multi-battery-monitor-esp32c3) | 4x MAX17262 behind a TCA9548A, NimBLE command interface, HTTPS uploads to Firebase, LAN dashboard, on-device AI per battery (forecast, resistance, remaining life, anomaly) | 🔒 Showcase · code on request |

### MATLAB (signals and systems, DSP)

Base MATLAB only (no toolboxes); every project also runs in GNU Octave, and its tests run on
both in CI.

| Project | Highlights | Status |
|---|---|---|
| [Bluetooth LE GFSK modem](matlab/ble-gfsk-modem) | LE 1M PHY: packet with CRC-24 and whitening, GFSK, access-address sync, carrier-offset removal; 0.1 % BER at 11.6 dB | ✅ Complete |
| [PPG heart-rate estimator](matlab/ppg-heart-rate-estimator) | Wrist PPG with motion artefacts, NLMS cancellation using the accelerometer: 47.5 → 0.1 bpm error while running | ✅ Complete |
| [IMU orientation fusion](matlab/imu-orientation-fusion) | Quaternions; complementary, Mahony and Madgwick against ground truth (1.05° tilt RMS); three-stage fall detection | ✅ Complete |
| [Digital filter designer](matlab/digital-filter-designer) | Kaiser FIR and Butterworth IIR from first principles, bit-exact Q15 model, CMSIS-DSP header export, coefficient-sensitivity demo | ✅ Complete |
| [Fourier analysis lab](matlab/fourier-analysis-lab) | Fourier series vs closed forms, Gibbs overshoot (8.95 %), Parseval, FFT-based transforms, window side lobes | ✅ Complete |

Signals and Systems course exercises, refined to the same standard (tests, figures, student
explanations): [elementary signals](matlab/signal-basics), [Fourier series](matlab/fourier-series),
[Fourier transform](matlab/fourier-transform), [DFT filtering](matlab/filter-design) and
[waveform generator](matlab/function-generator).

### Python (autonomous driving)

| Project | Highlights | Status |
|---|---|---|
| [Vehicle localisation with an ES-EKF](python/vehicle-localization-es-ekf) | 15-state error-state EKF fusing 200 Hz IMU, GNSS and LiDAR with bias estimation: 12 cm RMSE, consistent (NEES), survives a 30 s outage, detects a miscalibrated LiDAR | ✅ Complete |
| [Autonomous path tracking](python/autonomous-path-tracking) | Kinematic bicycle model with actuator limits, pure pursuit vs Stanley on three tracks, curvature-limited speed profile; Stanley 2 cm RMS on a 15 m/s lane change | ✅ Complete |
| [Bicycle kinematic model for path prediction](python/bicycle-kinematic-model) | Kinematic bicycle at rear axle, CG and front axle with slip angle; circle, figure eight, spiral and lane change from steering inputs; validity measured against a dynamic tyre model; 3 s path prediction beats CTRV by 2× with a Monte-Carlo cone | ✅ Complete |

## Repository layout
```
stm32/    STM32CubeIDE projects (each with .ioc, Makefile, tests and docs)
nrf52/    Nordic nRF52 / nRF54 projects on Zephyr / nRF Connect SDK
esp32/    ESP32 projects (Arduino core and ESP-IDF)
matlab/   MATLAB projects: wireless PHY, wearable DSP, filters, Fourier (MATLAB + Octave)
python/   Python simulations
```

The original course versions of the ESP32 projects, and the communication-system projects (NRF24, Bluetooth), live in
[Electronics-Engineering-Projects](https://github.com/FaizanSSDQ/Electronics-Engineering-Projects)
and [Embedded-Systems-and-MATLAB-Project](https://github.com/FaizanSSDQ/Embedded-Systems-and-MATLAB-Project).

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

Licensed under the [MIT License](LICENSE). Vendor code (STM32 HAL, CMSIS) keeps its own license.
