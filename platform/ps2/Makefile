# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Renan Lucas Vieira Hilário
#
# FNWF Classic — PlayStation 2 build (ps2sdk + gsKit). Run from the repo root:
#
#   make ps2                         → build/ps2/fnwf.elf
#   make ps2-run                     → boots it in PCSX2 (flatpak)
#
# Needs the ps2dev toolchain; PS2DEV defaults to /usr/local/ps2dev.

PS2DEV  ?= /usr/local/ps2dev
PS2SDK  ?= $(PS2DEV)/ps2sdk
GSKIT   ?= $(PS2DEV)/gsKit
BUILD   ?= build/ps2

EE_PREFIX := $(PS2DEV)/ee/bin/mips64r5900el-ps2-elf-
EE_CC     := $(EE_PREFIX)gcc
EE_AR     := $(EE_PREFIX)ar
EE_STRIP  := $(EE_PREFIX)strip
BIN2C     := $(PS2SDK)/bin/bin2c

WARN := -Wall -Wextra -Wno-unused-parameter
# -G0: ps2sdk is built without small-data sections.
EE_COMMON := -D_EE -G0 -O2 -DVG_NDEBUG $(WARN)

CORE_CFLAGS := -std=c99 -ffreestanding -fno-strict-aliasing -fno-stack-protector $(EE_COMMON) -Iengine -Igame
# FNWF_PS2_SOFT=1: CPU renderer + canvas upload (the first port, for comparison).
# FNWF_TEST="boot=night:1;60:shot;...": scripted emulator run, see ps2_test.h.
FNWF_PS2_SOFT ?= 0
PLAT_DEFS := -DFNWF_PS2_SOFT=$(FNWF_PS2_SOFT) $(if $(FNWF_TEST),-DFNWF_TEST='"$(FNWF_TEST)"')
PLAT_CFLAGS := -std=gnu99 $(EE_COMMON) $(PLAT_DEFS) -Iengine -Iplatform/ps2 -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -I$(GSKIT)/include

LDFLAGS := -T$(PS2SDK)/ee/startup/linkfile -L$(PS2SDK)/ee/lib -L$(GSKIT)/lib -Wl,-zmax-page-size=128
LIBS    := -lgskit -ldmakit -laudsrv -lpad -lpatches -lm

CORE_SRC := $(wildcard engine/*.c) $(wildcard game/*.c) $(wildcard game/states/*.c)
CORE_OBJ := $(patsubst %.c,$(BUILD)/core/%.o,$(CORE_SRC))

IRX      := sio2man padman mcman mcserv libsd audsrv
IRX_OBJ  := $(patsubst %,$(BUILD)/irx/%_irx.o,$(IRX))

ELF := $(BUILD)/fnwf.elf

.PHONY: all run
all: $(ELF)

$(BUILD)/core/%.o: %.c
	@mkdir -p $(dir $@)
	$(EE_CC) $(CORE_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/irx/%_irx.c: $(PS2SDK)/iop/irx/%.irx
	@mkdir -p $(dir $@)
	$(BIN2C) $< $@ $*_irx

$(BUILD)/irx/%_irx.o: $(BUILD)/irx/%_irx.c
	$(EE_CC) $(EE_COMMON) -c $< -o $@

PLAT_OBJ := $(BUILD)/main_ps2.o $(BUILD)/ps2_gs.o

$(BUILD)/%.o: platform/ps2/%.c
	@mkdir -p $(dir $@)
	$(EE_CC) $(PLAT_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/fnwf-unstripped.elf: $(PLAT_OBJ) $(IRX_OBJ) $(CORE_OBJ)
	$(EE_CC) $(LDFLAGS) -o $@ $^ $(LIBS)

$(ELF): $(BUILD)/fnwf-unstripped.elf
	$(EE_STRIP) -s -R .comment -R .gnu.version -o $@ $<
	@ls -l $@

run: $(ELF)
	flatpak run net.pcsx2.PCSX2 -elf $(abspath $(ELF))

-include $(CORE_OBJ:.o=.d) $(PLAT_OBJ:.o=.d)
