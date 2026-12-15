# Tegra239 AArch64 build rules. Included from the top Makefile when
# BOARD=tegra239. Empty BOARD keeps the upstream ARM32 rules unchanged.
#
# Toolchain shape follows ounceosphere libraries/config/arch/arm64/arch.mk.
# That file requires DEVKITPRO and includes $(DEVKITPRO)/devkitA64/base_rules.
# This file follows that path by default. It also accepts CROSS_COMPILE or
# A64_CC overrides, so a system aarch64-none-elf toolchain works without
# devkitPro. No symbol from devkitA64 base_rules is required in stage 1.
# The include below is present only to follow the arch.mk shape.

ifeq ($(strip $(DEVKITPRO)$(CROSS_COMPILE)$(A64_CC)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro, or set CROSS_COMPILE=aarch64-none-elf- or A64_CC=<path to>aarch64-none-elf-gcc")
endif

DEVKITA64_PATH ?= $(if $(DEVKITPRO),$(DEVKITPRO)/devkitA64,)
A64_PREFIX     ?= aarch64-none-elf-
CROSS_COMPILE  ?= $(DEVKITA64_PATH)/bin/$(A64_PREFIX)
A64_CC         ?= $(CROSS_COMPILE)gcc
A64_OBJCOPY    ?= $(CROSS_COMPILE)objcopy
A64_LD         ?= $(CROSS_COMPILE)ld

ifneq ($(strip $(DEVKITA64_PATH)),)
-include $(DEVKITA64_PATH)/base_rules
endif

TARGET_T239    := hekate_t239
BUILDDIR_T239  := build
BUILDTDIR_T239 := build/$(TARGET_T239)
OUTPUTDIR_T239 := output
BDKINC_T239    := -I./bdk

# Stage 1 and stage 2 object directories. Pattern rules search this list.
VPATH := ./bootloader/ ./bdk/soc/ ./bdk/storage/

# TEGRA239_IPL_LOAD_ADDR from bdk/board/tegra239/memory_map_t239.h line 44.
# The stage 0 header defines it as 0x80200000. Keep this value in step with
# that header. bootloader/link_t239.ld consumes the symbol passed here.
TEGRA239_IPL_LOAD_ADDR ?= 0x80200000

# Stage 3 payload entry from memory_map_t239.h TEGRA239_PAYLOAD_LOAD_ADDR,
# which is DRAM_START at 0x80000000. start_a64.S branches to this symbol
# from the EL3 payload entry handler, so the value must stay in step with
# that header and with PAYLOAD_T239_ENTRY_ADDR in payload_t239.h.
TEGRA239_PAYLOAD_ENTRY_ADDR ?= 0x80000000

A64_WARNINGS := -Wall -Wsign-compare -Wtype-limits -Wno-array-bounds -Wno-stringop-overread -Wno-stringop-overflow
A64_ARCH     := -march=armv8-a -mtune=generic $(A64_WARNINGS)
# -fno-tree-vectorize is required. Entry drops to EL1 with FP and SIMD
# disabled and nothing enables them. A vectorized loop traps as an
# undefined instruction on its first vector operation. First hit was
# the GUID zero check in gpt_t239.c at 0x80200850 in the stage 2 smoke.
A64_CFLAGS   := $(A64_ARCH) -O2 -g -gdwarf-4 -nostdlib -ffreestanding -ffunction-sections -fdata-sections -fomit-frame-pointer -fno-inline -fno-tree-vectorize -std=gnu11 -DBOARD_TEGRA239
A64_LDFLAGS  := $(A64_ARCH) -nostdlib -nostartfiles -ffreestanding -Wl,--gc-sections -Xlinker --defsym=TEGRA239_IPL_LOAD_ADDR=$(TEGRA239_IPL_LOAD_ADDR) -Xlinker --defsym=payload_t239_entry_abs=$(TEGRA239_PAYLOAD_ENTRY_ADDR)

# Stage 1 object subset plus the stage 2 SDHCI backend and GPT probe,
# plus the stage 3 payload jump, the stage 4 UART text menu and the
# stage 5 FAT16 ini reader extended in stage 6 to payload files.
# See bdk/board/tegra239/README.md stage 1 section.
OBJS_T239 = start_a64.o main_t239.o hw_init_t239.o sdhci_t239.o gpt_t239.o payload_t239.o menu_t239.o fat_t239.o
OBJS_T239 := $(addprefix $(BUILDTDIR_T239)/, $(OBJS_T239))

.PHONY: all clean

all: $(OUTPUTDIR_T239)/$(TARGET_T239).bin
	@echo "hekate_t239 stage 1 built: $(OUTPUTDIR_T239)/$(TARGET_T239).bin"

$(OUTPUTDIR_T239)/$(TARGET_T239).bin: $(BUILDTDIR_T239)/$(TARGET_T239).elf | $(OUTPUTDIR_T239)
	$(A64_OBJCOPY) -S -O binary $< $@

$(BUILDTDIR_T239)/$(TARGET_T239).elf: $(OBJS_T239) bootloader/link_t239.ld | $(BUILDTDIR_T239)
	$(A64_CC) $(A64_LDFLAGS) -T bootloader/link_t239.ld $(OBJS_T239) -o $@ -lgcc

$(BUILDTDIR_T239)/%.o: %.c | $(BUILDTDIR_T239)
	$(A64_CC) $(A64_CFLAGS) $(BDKINC_T239) -MMD -MP -c $< -o $@

$(BUILDTDIR_T239)/%.o: %.S | $(BUILDTDIR_T239)
	$(A64_CC) $(A64_CFLAGS) $(BDKINC_T239) -MMD -MP -c $< -o $@

$(BUILDTDIR_T239):
	mkdir -p "$(BUILDTDIR_T239)"

$(OUTPUTDIR_T239):
	mkdir -p "$(OUTPUTDIR_T239)"

clean:
	rm -rf $(BUILDDIR_T239) $(OUTPUTDIR_T239)
