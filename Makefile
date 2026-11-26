# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Renan Lucas Vieira Hilário
#
# FNWF Classic — build.
#
#   make                 SDL2 build            → build/fnwf
#   make headless        no window / no audio  → build/fnwf-headless
#   make test            unit + smoke tests
#   make check-freestanding   proves the core only needs mem* from outside
#   make ps2             PlayStation 2 ELF     → build/ps2/fnwf.elf (needs ps2dev)
#   make ps2-run         boots it in PCSX2
#   make DEBUG=1         assertions + debug info
#   make CC=clang        any C99 compiler
#
# The core (engine/ + game/) is compiled as freestanding C99 once and linked
# into every platform layer. Ports for other targets add a platform/<name>/
# directory with its own main; see docs/PORTING.md.

CC      ?= cc
BUILD   ?= build
DEBUG   ?= 0

WARN    := -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Wmissing-prototypes -Wno-overlength-strings
ifeq ($(DEBUG),1)
  OPT   := -O0 -g
else
  OPT   := -O2 -DVG_NDEBUG
endif

# Core: freestanding, no stack protector (needs libc), no strict aliasing
# games (pixel buffers are reinterpreted on purpose).
CORE_CFLAGS := -std=c99 -ffreestanding -fno-strict-aliasing -fno-stack-protector $(WARN) $(OPT) -Iengine -Igame
HOST_CFLAGS := -std=c99 -D_POSIX_C_SOURCE=200809L $(WARN) $(OPT) -Iengine -Igame

ENGINE_SRC := $(wildcard engine/*.c)
GAME_SRC   := $(wildcard game/*.c) $(wildcard game/states/*.c)
CORE_SRC   := $(ENGINE_SRC) $(GAME_SRC)
CORE_OBJ   := $(patsubst %.c,$(BUILD)/core/%.o,$(CORE_SRC))

# SDL2: from sdl2-config / pkg-config unless given explicitly.
SDL2_CFLAGS ?= $(shell sdl2-config --cflags 2>/dev/null || pkg-config --cflags sdl2 2>/dev/null)
SDL2_LIBS   ?= $(shell sdl2-config --libs 2>/dev/null || pkg-config --libs sdl2 2>/dev/null)

.PHONY: all sdl2 headless test check-freestanding clean run ps2 ps2-run

all: sdl2

sdl2: $(BUILD)/fnwf
headless: $(BUILD)/fnwf-headless

$(BUILD)/core/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CORE_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/core.a: $(CORE_OBJ)
	@rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/fnwf: platform/sdl2/main_sdl2.c $(BUILD)/core.a
	$(CC) $(HOST_CFLAGS) $(SDL2_CFLAGS) $< $(BUILD)/core.a $(SDL2_LIBS) -o $@

$(BUILD)/fnwf-headless: platform/headless/main_headless.c $(BUILD)/core.a
	$(CC) $(HOST_CFLAGS) $< $(BUILD)/core.a -o $@

$(BUILD)/fnwf-tests: tests/test_main.c $(BUILD)/core.a
	$(CC) $(HOST_CFLAGS) $< $(BUILD)/core.a -lm -o $@

test: $(BUILD)/fnwf-tests $(BUILD)/fnwf-headless
	$(BUILD)/fnwf-tests
	sh tests/smoke.sh $(BUILD)/fnwf-headless

check-freestanding: $(CORE_OBJ)
	sh scripts/check_freestanding.sh $(CORE_OBJ)

run: $(BUILD)/fnwf
	$(BUILD)/fnwf

ps2:
	$(MAKE) -f platform/ps2/Makefile BUILD=$(BUILD)/ps2

ps2-run:
	$(MAKE) -f platform/ps2/Makefile BUILD=$(BUILD)/ps2 run

clean:
	rm -rf $(BUILD)

-include $(CORE_OBJ:.o=.d)
