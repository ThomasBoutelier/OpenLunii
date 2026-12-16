# SPDX-License-Identifier: GPL-3.0-only
# OpenLunii — commandes de développement.
# `make help` pour la liste. Aucune cible ne programme ni n'efface un appareil.

BUILD      ?= build
HOST_DIR   := $(BUILD)/host
FW_DIR     := $(BUILD)/firmware
GENERATOR  ?= Ninja

.PHONY: help toolchain third-party test host firmware sim run-ram backup clean distclean

help:
	@echo "make toolchain    installe arm-none-eabi-gcc dans .toolchain/ (sans sudo)"
	@echo "make test         compile et lance tous les tests hôte (C + Python)"
	@echo "make firmware     compile les firmwares Lunii V3 (images RAM seulement)"
	@echo "make sim SD=dir   lance le simulateur terminal sur une racine de carte SD"
	@echo "make sim-gui SD=dir   lance le simulateur graphique SDL2"
	@echo "make demo-sd      génère une carte de démonstration sonore avec FFmpeg"
	@echo "make run-ram      charge le bring-up V2 EN RAM par SWD (aucune écriture flash)"
	@echo "make backup NAME=nom  sauvegarde en lecture seule d'une Lunii V2 (SWD)"
	@echo "make clean        supprime $(BUILD)/"

toolchain:
	scripts/setup-toolchain.sh

third-party:
	scripts/fetch-third-party.sh

host:
	cmake -S . -B $(HOST_DIR) -G $(GENERATOR) -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(HOST_DIR)

test: host
	ctest --test-dir $(HOST_DIR) --output-on-failure

firmware:
	cmake -S firmware -B $(FW_DIR) -G $(GENERATOR) -DCMAKE_TOOLCHAIN_FILE=$(CURDIR)/cmake/arm-none-eabi.cmake
	cmake --build $(FW_DIR)

SD ?= tests/fixtures/sdcard
sim: host
	$(HOST_DIR)/openlunii_sim $(SD)

run-ram: firmware
	tools/firmware-flash/run-in-ram.sh $(FW_DIR)/lunii-v3-bringup-ram.elf

backup:
	@test -n "$(NAME)" || (echo "usage : make backup NAME=v2-salon" && exit 2)
	tools/firmware-backup/lunii_v2_backup.sh $(NAME)

clean:
	rm -rf $(BUILD)

distclean: clean
	rm -rf .toolchain

.PHONY: sim-gui demo-sd
sim-gui: host
	$(HOST_DIR)/openlunii_sim_gui "$(SD)"

demo-sd:
	python3 scripts/demo_sd.py "$(BUILD)/demo-sd"

.PHONY: bench-identify bench-console bench-report bench-run
# Load one RAM-only firmware through the bench session (identification + confirmation):
#   make bench-run NAME=v2-a FW=bringup | diag-input | diag-lcd | diag-audio | diag-sd | diag-mp3
#   make bench-run NAME=v3-a TARGET=v3 FW=bringup   (read-protected V3, ADR 0013)
FW ?= bringup
bench-run: firmware
	python3 tools/bench/session.py --name "$(BENCH_NAME)" --target $(TARGET) bringup --elf $(FW_DIR)/lunii-v3-$(FW)-ram.elf
BENCH_NAME = $(if $(NAME),$(NAME),v2-bench)
# TARGET=v3: read-protected V3, RAM execution only (ADR 0013). Backup stays V2-only.
TARGET ?= v2
bench-identify bench-console bench-report:
	python3 tools/bench/session.py --name "$(BENCH_NAME)" --target $(TARGET) $(patsubst bench-%,%,$@)

# Audiobookshelf integration tests against a real server in Docker (opt-in).
#   OL_DOCKER_CONTEXT=desktop-linux make test-abs
.PHONY: test-abs
test-abs: host
	python3 tests/abs/run_abs_it.py --bin $(HOST_DIR)/openlunii_abs_it
