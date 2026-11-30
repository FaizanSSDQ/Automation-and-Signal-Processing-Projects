# FieldPower hub: host tests, simulator, figures and the Zephyr firmware.
#
#   make test        host unit tests of the portable core (any C compiler)
#   make sim         run the four simulator scenarios -> build/*.csv
#   make figures     regenerate docs/*.png from the simulator (needs numpy + matplotlib)
#   make firmware    west build for the nRF52840 DK (nRF Connect SDK environment)
#   make clean
#
# Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)

HOST_CC ?= cc
PYTHON  ?= python3
BOARD   ?= nrf52840dk/nrf52840
BUILD   := build
CORE    := $(wildcard core/*.c)
CFLAGS  := -std=c11 -Wall -Wextra -Werror -Wconversion -Wno-sign-conversion
SCENARIOS := deploy nosun cycle faults

.PHONY: test sim figures firmware clean
test:
	@mkdir -p $(BUILD)
	$(HOST_CC) $(CFLAGS) tests/test_core.c $(CORE) -o $(BUILD)/host_tests
	$(BUILD)/host_tests

sim:
	@mkdir -p $(BUILD)
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror sim/hub_sim.c $(CORE) -lm -o $(BUILD)/hub_sim
	@for s in $(SCENARIOS); do $(BUILD)/hub_sim $$s > $(BUILD)/$$s.csv || exit 1; done
	@echo "simulator output in $(BUILD)/"

figures: sim
	$(PYTHON) tools/make_figures.py

firmware:
	west build -p auto -b $(BOARD) . -d $(BUILD)/fw

clean:
	rm -rf $(BUILD)
