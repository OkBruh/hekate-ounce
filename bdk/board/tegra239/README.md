# Tegra239 board config, stage 0

This directory holds the structural board config for the slopemu tegra239 machine. It follows the ounceosphere tegra239 board shape, single level, with no nintendo/ claim. The ounceosphere board.mk is defines only and labels every machine constant a provisional placeholder. This stage does the same for Hekate.

Stage 0 is headers and selection plumbing only. No toolchain exists on this box, and no AArch64 build rules are written here. Upstream Makefiles require DEVKITARM and use `-march=armv4t -mtune=arm7tdmi -mthumb`, so stage 1 writes A64 rules from scratch.

Selection uses the existing Hekate mechanisms. The top Makefile passes feature defines through CUSTOMDEFINES, so `BOARD=tegra239` adds `-DBOARD_TEGRA239` there. BDK headers are included by path under bdk/, so `bdk/memory_map.h` includes `<board/tegra239/memory_map_t239.h>` when `BOARD_TEGRA239` is defined and keeps the upstream map in the other branch. There is no upstream BOARD list in this tree to extend. Empty BOARD is the upstream T210 build, unchanged.

## Header audit

Provenance labels used below are upstream Hekate value, our machine provisional, T234 crosscheck, and invented FAKE. A T234 crosscheck value is still provisional for Tegra239. It is a T234 register spelling used by our machine until an atlas source proves the Tegra239 value. Include guards are not listed.

### board_t239.h

| Define | Value | Provenance | Notes |
|---|---|---|---|
| TEGRA239_DRAM_BASE | 0x80000000 | our machine provisional | DRAM base in the slopemu tegra239 machine. Same value as upstream DRAM_START. |
| TEGRA239_DRAM_SIZE | 0x20000000 | invented FAKE | 512MiB is a QEMU -m 512 stage floor and cap for stages 0 to 3. It is a test choice, not a hardware DRAM size. |
| TEGRA239_UART_BASE | 0x03100000 | T234 crosscheck | PROVISIONAL T234-CROSSCHECK. L4T tegra234.dtsi serial@3100000 spells reg 0x03100000. Upstream Hekate UART_BASE 0x70006000 is the coincidentally X1 value. |
| TEGRA239_UART_SIZE | 0x00010000 | T234 crosscheck | PROVISIONAL T234-CROSSCHECK. L4T UARTA reg size. |
| TEGRA239_UART_REGSHIFT | 2 | upstream Hekate value | X1 carry. Matches the 4 byte stride in upstream uart_t and the serial_mm wiring. No L4T node spells the shift. |
| TEGRA239_GIC_DIST_BASE | 0x0f400000 | T234 crosscheck | PROVISIONAL T234-CROSSCHECK. GICD base on the current machine. |
| TEGRA239_GIC_DIST_SIZE | 0x00010000 | T234 crosscheck | PROVISIONAL T234-CROSSCHECK. L4T GICD size. |
| TEGRA239_GIC_REDIST_BASE | 0x0f440000 | T234 crosscheck | PROVISIONAL T234-CROSSCHECK. GICR base on the current machine. |
| TEGRA239_GIC_REDIST_SIZE | 0x00200000 | T234 crosscheck | PROVISIONAL T234-CROSSCHECK. L4T GICR window. The machine maps one 0x20000 frame per CPU inside it. |
| TEGRA239_SDMMC4_BASE | 0x03460000 | our machine provisional | SDMMC4 window in the slopemu tegra239 machine. The current machine instantiates a generic SDHCI device here, IRQ unconnected. |
| TEGRA239_SDMMC4_SIZE | 0x00020000 | T234 crosscheck | PROVISIONAL T234-CROSSCHECK. L4T mmc reg size. |
| TEGRA239_TICK_FREQ_HZ | 19200000 | upstream Hekate value | Fallback only. Stage 1 reads CNTFRQ_EL0 instead of hardcoded 19.2MHz. The value is the X1 carry from hw_init.c SYSCTR0_CNTFID0. |
| TEGRA239_HAS_IRAM | 0 | our machine provisional | No IRAM window at 0x40000000 in our machine. |
| TEGRA239_HAS_BPMP | 0 | our machine provisional | No BPMP model in our machine. |
| TEGRA239_HAS_DISPLAY | 0 | our machine provisional | No display controller register model yet. Stage 4 stays conditional on one. |
| TEGRA239_HAS_GPIO | 0 | our machine provisional | No GPIO model in our machine. |
| TEGRA239_HAS_I2C | 0 | our machine provisional | No I2C model in our machine. |
| TEGRA239_HAS_SE | 0 | our machine provisional | No SE model usable for HOS key derivation in stages 0 to 3. |

The HAS flags describe our machine today. They are not claims about what the Tegra239 chip contains.

CPU count is not a board define. It comes from the QEMU `-smp` value and the machine, and stage 1 reads the live CPU state instead of a frozen count.

### memory_map_t239.h

| Define | Value | Provenance | Notes |
|---|---|---|---|
| TEGRA239_IPL_LOAD_ADDR | 0x80200000 | invented FAKE | Stage plan choice, DRAM_BASE plus 0x200000. Our machine has no IRAM window at 0x40000000, so QEMU stages load the IPL in DRAM. Stage 1 points the linker here. |
| DRAM_START | TEGRA239_DRAM_BASE | upstream Hekate value | Upstream name kept for code that already uses it. The value comes from board_t239.h so the two headers cannot drift. |
| TEGRA239_DRAM_END | DRAM_START + TEGRA239_DRAM_SIZE | our machine provisional | Computed top at the 512MiB floor, 0xA0000000. Every window in this variant must stay below it. |
| IPL_HEAP_START | 0x82000000 | upstream Hekate value | Kept from upstream. It fits inside the 512MiB floor. |
| IPL_HEAP_SZ | 0x08000000 | invented FAKE | 128M stage trim. Upstream claimed 256M at the same start. The smaller size fits the floor with headroom. |

Payload load address is open. Upstream EXT_PAYLOAD_ADDR 0xC0000000 sits past the 0xA0000000 DRAM top at 512MiB, so stage 3 must choose a scratch window inside the trimmed map. No payload address is defined in stage 0. The upstream NYX, BIS, SDMMC DMA, framebuffer and USB windows also sit past the DRAM top and stay out until their stages.

## The 0x50040000 collision

Upstream Hekate defines BPMP_CACHE_BASE as 0x50040000 in bdk/soc/t210.h. The old slopemu machine derived its GIC bases from the X1 PERIF base at that same address, 0x50040000. Enabling upstream bpmp.c cache or MMU code on this board would have written to the old GIC window.

That collision is historical. The current machine moved the GIC to the T234 crosscheck bases, GICD at 0x0f400000 and GICR at 0x0f440000, and this header carries those bases. Our machine has no BPMP, so bpmp.c stays out of stage 1 and its entry points get stubs.

## Carried to stage 1

Stage 1 owns the A64 build and the first boot. From the recon plan, it still needs:

- AArch64 Makefile rules written from scratch, since no devkitA64 rule exists upstream. The DEVKITARM check and armv4t flags stay untouched for upstream boards in stage 0.
- bootloader/start_a64.S as the EL1 entry. It sets a stack in DRAM, clears BSS, keeps the MMU off or identity mapped, drops to EL1 if entry arrives at EL2, and branches to the stage 1 main. It replaces bootloader/start.S for this board only.
- A linker rule that loads at TEGRA239_IPL_LOAD_ADDR in DRAM. Stage 0 only defines the address.
- bootloader/main_t239.c, a trimmed descendant of ipl_main that calls hw init, inits the heap, prints the banner over UART and then halts or loops.
- bdk/soc/hw_init_t239.c in place of hw_init.c for this board. It does UART and heap prerequisites only, and provides stubs for sdram_init, minerva_init, bpmp_mmu_enable, display_init, sd_mount returning an error, and the power calls the retained code references.
- UART divisor work in bdk/soc/uart.c. clock_uart_use_src_div becomes a board no-op, and the hardcoded 408MHz divisor math gets a board path. QEMU serial_mm ignores baud, so this is correctness for later hardware, not for the first banner.
- The timer backend swap in bdk/soc/timer.c to the generic timer, keeping the get_tmr_ms and usleep interface and reading CNTFRQ_EL0 at runtime.
- The object list for the stage 1 subset only. Display, power, input, thermal, sec, fuse programming, sdram training, minerva, hos, l4t and emummc objects stay out.
- Entry contract proof on the first smoke run. Where QEMU places the PC, at what EL, and whether -kernel or -device loader is the right mechanism are still open.

Stage 2 and stage 3 items stay out of stage 1. Stage 2 needs the polled SDHCI backend that the current machine SDMMC4 window now supports. Stage 3 decides the payload scratch address and the payload entry ABI.
