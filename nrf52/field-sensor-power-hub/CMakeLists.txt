# FieldPower hub - Zephyr application
# Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(fieldpower_hub)

target_include_directories(app PRIVATE core src)
target_sources(app PRIVATE
  core/fp_schedule.c
  core/fp_port.c
  core/fp_energy.c
  core/fp_hub.c
  core/fp_ina3221.c
  core/fp_protocol.c
  src/main.c
  src/power_hw.c
  src/ina3221_hw.c
  src/ble_hub.c
  src/storage.c
)
