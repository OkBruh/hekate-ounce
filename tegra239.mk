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

# Stage 1 object directories only. Pattern rules below search this list.
VPATH := ./bootloader/ ./bdk/soc/

# TEGRA239_IPL_LOAD_ADDR from bdk/board/tegra239/memory_map_t239.h line 44.
# The stage 0 header defines it as 0x80200000. Keep this value in step with
# that header. bootloader/link_t239.ld consumes the symbol passed here.
TEGRA239_IPL_LOAD_ADDR ?= 0x80200000

A64_WARNINGS := -Wall -Wsign-compare -Wtype-limits -Wno-array-bounds -Wno-stringop-overread -Wno-stringop-overflow
A64_ARCH     := -march=armv8-a -mtune=generic $(A64_WARNINGS)
A64_CFLAGS   := $(A64_ARCH) -O2 -g -gdwarf-4 -nostdlib -ffreestanding -ffunction-sections -fdata-sections -fomit-frame-pointer -fno-inline -std=gnu11 -DBOARD_TEGRA239
A64_LDFLAGS  := $(A64_ARCH) -nostdlib -nostartfiles -ffreestanding -Wl,--gc-sections -Xlinker --defsym=TEGRA239_IPL_LOAD_ADDR=$(TEGRA239_IPL_LOAD_ADDR)

# Stage 1 object subset. See bdk/board/tegra239/README.md stage 1 section.
OBJS_T239 = start_a64.o main_t239.o hw_init_t239.o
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
