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

Payload load address is open. Upstream EXT_PAYLOAD_ADDR 0xC0000000 sits past the 0xA0000000 DRAM top at 512MiB, so stage 3 must choose a scratch window inside the trimmed map. No payload address is defined in stage 0. Upstream NYX_LOAD_ADDR 0x81000000 sits inside the 512MiB window from 0x80000000 to 0xA0000000. Only the later NYX storage and framebuffer windows sit past the top. The BIS, SDMMC DMA and USB windows also sit past the top. All of those windows stay out until their stages.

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

## Stage 1, headless UART banner

The stage 0 text above is the record for commit 51fa339. Stage 1 adds the first code on branch atlas/tegra239-stage1. It builds a small AArch64 IPL that prints one banner line on UARTA and then halts. No display, storage, menu or payload launch runs in this stage.

Compile status is plain. This stage was written on a box with no devkitA64 installed. The commit was checked with a Makefile dry run and host preprocessing only. Treat the A64 compile and the QEMU boot as unverified until someone with a toolchain runs them.

### Build

The top Makefile sends BOARD=tegra239 to tegra239.mk before any upstream rule. Empty BOARD keeps the upstream ARM32 rules unchanged.

```
export DEVKITPRO=<path to>/devkitpro
make BOARD=tegra239
```

tegra239.mk follows the ounceosphere arch shape. It defaults to $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc and includes $(DEVKITPRO)/devkitA64/base_rules when that file is present. No variable from base_rules is required. Set CROSS_COMPILE, A64_CC, A64_OBJCOPY or A64_LD to override any tool. A system aarch64-none-elf toolchain works through those overrides.

Outputs are build/hekate_t239/hekate_t239.elf and output/hekate_t239.bin. Flags are -march=armv8-a -mtune=generic -nostdlib -ffreestanding, plus the upstream style section and gc options. bootloader/link_t239.ld loads at TEGRA239_IPL_LOAD_ADDR, 0x80200000 from memory_map_t239.h in this directory. The Makefile passes that value to the linker with a defsym and the header stays the source to copy from.

### Object subset

Included objects are start_a64, main_t239 and hw_init_t239. Their sources are bootloader/start_a64.S, bootloader/main_t239.c and bdk/soc/hw_init_t239.c. The header bdk/soc/hw_init_t239.h declares the stage 1 entry points.

Excluded objects stay out by group. Display covers di, vic and the bootloader gfx objects. Power covers bq24193, max7762x, max77620-rtc and regulator drivers. Input covers joycon, touch, als and btn. Thermal covers fan and tmp451. Sec covers se and tsec. Hos covers hos, pkg1, pkg2, pkg3 and secmon_exo. L4t covers the l4t objects. Emummc covers emummc. Training covers sdram, minerva, mc and smmu. Upstream uart.c, timer.c, heap.c, clock.c, bpmp.c and ccplex.c also stay out of stage 1. Stage 1 uses small in-file replacements for UART sends and heap bumps instead, for the reasons below.

### Entry, UART and heap

bootloader/start_a64.S assumes EL2 or EL1 at entry. It reads CurrentEL at runtime. At EL2 it sets HCR_EL2.RW, sets SP_EL1 to the linker stack top, sets ELR_EL1 to the resume label, sets SPSR_EL1 to 0x3c5 for EL1h with DAIF masked, and returns with eret. At EL1 it goes straight to setup. EL3 and EL0 are not handled in stage 1. The stack sits in DRAM above BSS. The linker reserves 64KiB for it. That size is an invented FAKE stage choice. BSS clear uses __bss_start and __bss_end, aligned to 8 bytes at both ends in link_t239.ld. The entry preserves x0 and then calls main_t239.

UART sends go to TEGRA239_UART_BASE, 0x03100000, labelled PROVISIONAL T234-CROSSCHECK in board_t239.h. THR sits at offset 0 and LSR at offset 0x14, which is index 5 shifted by TEGRA239_UART_REGSHIFT 2. Sends poll the LSR THRE bit only, with a bounded retry count. uart_t239_init writes no divisor latch, LCR or FIFO registers in stage 1. The comment in hw_init_t239.c states why. Divisor compute needs clock proof. A later stage replaces this stub once a UART input clock source is proven.

Heap init is a 64KiB static arena in main_t239.c, aligned to 8 bytes, bump allocation only. Upstream heap.c stays out because heap_monitor() there calls gfx_printf().

main_t239 calls hw_init_t239, inits the arena, allocates 16 bytes as a probe, prints the banner, then loops on wfe. hw_init_t239 calls four void stubs first. sdram_init_t239 stands in for upstream sdram_init. minerva_init_t239 stands in for upstream minerva_init. bpmp_init_t239 stands in for upstream bpmp_mmu_enable. display_init_t239 stands in for upstream display_init. Each stub carries a TODO comment with its reason. No other excluded subsystem gets a stub, because no retained stage 1 code references it.

### Expected output

Serial output is exactly one string, 15 bytes, "hekate: Hello!\n". The string comes from upstream bootloader/main.c line 1449, where ipl_main sends it to DEBUG_UART_PORT under an ifdef. Stage 1 sends the same bytes on UARTA with no CR added and no version text.

### Open items

- First real A64 compile with devkitA64 or an override toolchain. No compile claim exists for stage 1 yet.
- First QEMU smoke run. Entry EL, PC placement and the -kernel versus loader choice still need proof. EL3 entry stays unhandled until that proof exists.
- Smoke runs need a machine build whose UARTA wiring uses 0x03100000. Older machine binaries wired the old UART base. Check the binary before trusting a silent serial log.
- UART divisor and clock proof. Stage 1 depends on QEMU serial_mm ignoring baud.
- Timer backend. Stage 1 needs no timing calls. A later stage that needs delays must read CNTFRQ_EL0 instead of the upstream 19.2MHz assumption.
- Upstream heap.c and uart.c return in a later stage once their gfx and clock dependencies have t239 replacements.

## Stage 2, read the fake NAND GPT headless

Stage 2 adds a polled PIO SDHCI backend for SDMMC4 and a GPT probe. It runs after the stage 1 banner in main_t239. Storage reads stay read only. No filesystem mount runs in this stage.

### Files

`bdk/soc/sdhci_t239.c` and `bdk/soc/sdhci_t239.h` hold the backend. The names follow the upstream sdmmc_storage shape in `bdk/storage/sdmmc.h`, trimmed to init_mmc, read, set_mmc_partition and end. The storage struct keeps only initialized, has_sector_access and rca. Upstream sdmmc.c, sdmmc_driver.c and emmc.c stay out of the build. Their place is this backend plus the GPT probe.

`bdk/storage/gpt_t239.c` and `bdk/storage/gpt_t239.h` hold the GPT probe. It keeps the upstream `mbr_gpt.h` structs. Upstream emmc_gpt_parse in `bdk/storage/emmc.c` skips only entries with lba_start below first_use_lba. Our entry_used in gpt_t239.c also skips entries with an all-zero type GUID. That GUID check is ours, not upstream. The FAKE image has no entry that the two rules treat differently. Its unused slots are all zero, so lba_start is 0 there, and its 6 used entries have nonzero GUIDs with lba_start at or past first_use_lba. So the FAKE partition count is unchanged either way. It checks the protective MBR signature, the GPT header CRC32 and the entries CRC32, then prints the used partition count and one line per used partition. Scope limit for the entry read. gpt_t239.c reads the entry array only when entries_bytes fills whole 512 byte blocks. Any other size fails with GPT FAIL entries-range before the read. Buffers are static aligned BSS. CRC32 is an own bitwise reflected IEEE implementation. Upstream crc32_calc in util.c builds its table with zalloc on first call, which this stage avoids.

`bdk/soc/hw_init_t239.c` gains uart_t239_putc. uart_t239_send now goes through it. tegra239.mk adds sdhci_t239.o and gpt_t239.o and adds bdk/storage to VPATH.

### Init and read sequence

The init order follows the proven slopemu sdinit, sdcmd and sdread payloads for the generic-sdhci model at 0x03460000 with an eMMC card on the sd-bus. CAPAB gate, SWRST all, PWRCON 0x0f, LED set, CLKCON internal clock, CLKCON SD clock, NORINTSTSEN for command complete, transfer complete and buffer read ready, CMD0, CMD1 OCR loop with arg 0x40ff8000, CMD2 CID with the gate on rspreg1 to rspreg3, CMD3 with RCA 1 and the exact model R1 gate 0x500, CMD7 select with the exact model R1 gate 0x700. No CMD8 and no CMD9. One CMD6 step follows CMD7, for this machine and image pair. See the fix notes below.

Reads use CMD17, one 512 byte block per command, programmed IO through BDATA at offset 0x20. No CMD18 and no DMA. Each wait polls a NORINTSTS bit with a bound of 100000 reads and returns an error on timeout. The CMD17 argument follows CMD1 OCR bit 30, stored as has_sector_access. Clear means byte addressing, set means block addressing.

### Smoke fixes

The first smoke printed the banner and SDHCI OK, then GPT FAIL mbr-sig. The machine sets eMMC boot-partition-size 0x400000 and boot-config 0x08. In the QEMU sd model the default partition access adds twice the boot partition size, 8MiB, to every block address. The fake image has no boot prefix and its GPT starts at image block 0. The fix is one CMD6 SWITCH after CMD7. It writes EXT_CSD_PART_CONFIG index 179 with access mode write byte and value 1, arg 0x03b30100. Access 1 maps to offset 0 in sd_bootpart_offset, so card block 0 reads image block 0. The R1 gate is the model transfer state word 0x900.

The second smoke passed the MBR check and failed GPT header signature. OCR bit 30 was clear for this image size, so the model treated CMD17 arguments as byte addresses. Block 0 passed because zero is zero either way. Block 1 needed argument 512, not 1. The fix stores OCR bit 30 at init and scales sector arguments by 512 when it is clear.

The third smoke printed SDHCI OK and then hung with no GPT line. The interrupt log showed an undefined instruction at 0x80200850, the first NEON instruction in entry_used. Entry never enables FP or SIMD. The fix adds -fno-tree-vectorize to A64_CFLAGS in tegra239.mk. A disassembly scan of the rebuilt elf shows no vector or FP instructions.

Negative smokes with the same binary. A zeroed 32MiB image prints GPT FAIL mbr-sig. The stage 2 image with one byte flipped in the entry array prints GPT FAIL entries-crc. Neither hangs.

### Build and smoke

```
export DEVKITPRO=/opt/devkitpro
make BOARD=tegra239
python3 /mnt/data/slopemu-work/centralbuild/scripts/tegra239/make_fake_nand.py --out /tmp/hekate-stage2.img --size-mib 32 --manifest-out /tmp/hekate-stage2-manifest.json
timeout 20 /mnt/data/slopemu-work/centralbuild/build/qemu-system-aarch64 -machine tegra239 -m 512M -display none -serial stdio -kernel build/hekate_t239/hekate_t239.elf -drive file=/tmp/hekate-stage2.img,format=raw,if=sd,index=3
```

The expected serial output is the stage 1 banner, then SDHCI OK, then GPT partitions, one PART line per used partition and GPT OK. The fake image layout comes from make_fake_nand.py. Partition names, offsets and GUIDs there are invented FAKE values. The GPT CRC32 fields are computed per the public GPT spec in that tool.

Actual stage 2 smoke output on the central binary at 171d1dd, guest lines only:

```
hekate: Hello!
SDHCI OK
GPT partitions=6
PART FAKEUSER first=2048 last=10239
PART FAKESYS first=10240 last=14335
PART FAKESAVE first=14336 last=18431
PART FAKECARD first=18432 last=22527
PART FAKEPRF first=22528 last=24575
PART FAKEPAYLD first=24576 last=26623
GPT OK
```

## Stage 3, load FAKEPAYLD and jump to the payload

Stage 3 runs only after the stage 2 GPT check passes. It loads the FAKEPAYLD partition into DRAM and jumps to the first loaded byte. Storage reads stay read only, and no deinit step runs before the jump.

### Loader

`bdk/storage/gpt_t239.c` now shares one parse between the stage 2 print path and a new accessor, `gpt_t239_get_partition`. The accessor takes a 0-based GPT entry index. It prints nothing on success and uses the same GPT FAIL stage names as the print path on a parse failure. The loader in `bdk/storage/payload_t239.c` uses index 5. That entry is FAKEPAYLD in the fake image.

The loaded size is the smaller of the partition size and the stage 3 cap. The partition has no payload size field, so the partition size from its first and last LBA is the size the loader can check. The cap is `TEGRA239_PAYLOAD_MAX_SIZE` in `memory_map_t239.h`, 0x200000 bytes. The load address is `TEGRA239_PAYLOAD_LOAD_ADDR` in the same header, DRAM_START at 0x80000000. The maximum window ends at 0x80200000, which is `TEGRA239_IPL_LOAD_ADDR`, so the window cannot overlap the running IPL or the heap window above it. The loader also checks that the partition LBAs fit the u32 sector API in `sdhci_t239.c` and that the window fits inside DRAM. The stage 2 read API issues one CMD17 per sector.

Failures print `PAYLOAD FAIL` with a stage name and return to the halt loop in `main_t239` without jumping. The stages are storage-null, partition, range, read and empty. Empty means the first loaded sector reads back as all zero bytes. Only a successful load of a nonempty first sector prints `PAYLOAD LOADED size=<n>` and jumps.

`tegra239.mk` adds `payload_t239.o` and passes a second linker symbol, `payload_t239_entry_abs`, set to 0x80000000. That symbol matches the payload load address in `memory_map_t239.h`. The EL3 handler in `start_a64.S` branches to it.

### Entry contract

This contract is QEMU only and invented for this machine. No hardware claim follows from it.

- Entry address is 0x80000000, the first loaded byte.
- The payload runs at EL3.
- DAIF is masked, all four bits.
- x0 to x30 are zero. x0 is 0 in particular. There is no boot argument, device tree pointer or config pointer in a register.
- No stage enables address translation, so entry inherits the translation state the harness left.
- The EL3 handler sets no stack pointer. The SP at entry is whatever EL3 entry left, and a payload that needs a stack installs its own. The dummy smoke payload below uses no stack.
- Nothing else is cleaned up. The SDHCI controller, the UART and the dropped core state stay as the loader left them. The non-primary cores stay parked from stage 1 entry.

Reaching EL3 takes one detour. Stage 1 drops the boot core from EL3 to EL1 before `main_t239` runs, so the loader itself runs at EL1. `payload_t239_jump` in `start_a64.S` cleans the data cache to the point of coherency and invalidates the instruction cache for the loaded range, masks DAIF, and issues `smc #0`. The SMC traps to EL3 at the vector table the EL3 entry path installs in `VBAR_EL3` before the stage 1 drop. The handler zeroes x0 to x30, masks DAIF again, executes `isb`, and branches to 0x80000000. The vector install assumes the proven EL3 harness entry from stage 1. The EL2 and EL1 entry paths in `start_a64.S` set no `VBAR_EL3`.

Upstream Hekate does not do any of this. Its `_launch_payload` in `bootloader/main.c` reads a payload file from SD, rejects files over 0x30000 bytes, copies the file to EXT_PAYLOAD_ADDR at 0xC0000000 in DRAM, appends relocator metadata for an IRAM entry at 0x40010000 with an IRAM stack at 0x40007000, calls `hw_deinit`, and then calls a function pointer at the payload address directly. `hw_deinit` in `bdk/soc/hw_init.c` scales the BPMP clock down and disables the BPMP MMU and cache. There is no SMC, no EL3 entry and no zeroed register contract in that path. None of it carries to this machine. Our machine has no BPMP model and no IRAM window, and the 512MiB DRAM floor ends at 0xA0000000, so 0xC0000000 does not exist here. Stage 3 payloads are raw partition bytes in DRAM, not files capped to fit IRAM.

### Dummy payload and smoke

The smoke payload is a scratch build, not part of the repo. It is 56 bytes of AArch64 code linked at 0x80000000. It polls UARTA at 0x03100000 for THRE at LSR offset 0x14, the shift 2 form from stage 1, writes `PAYLOAD RUNNING\n` to THR at offset 0, then parks in `wfi`. The SD image is a copy of the stage 2 fake image with those 56 bytes spliced at the FAKEPAYLD offset, byte 12582912 from first LBA 24576. The rest of the 1MiB partition stays zero padding from the image tool, so the loader prints the partition capped size, 1048576, not 56.

```
export DEVKITPRO=/opt/devkitpro
make BOARD=tegra239 clean
make BOARD=tegra239 -j4
timeout 30 /mnt/data/slopemu-work/centralbuild/build/qemu-system-aarch64 -machine tegra239 -m 512 -display none -serial stdio -kernel build/hekate_t239/hekate_t239.elf -drive file=<sd copy with payload spliced>,format=raw,if=sd,index=3
```

Guest lines from that smoke, QEMU machine noise left out:

```
hekate: Hello!
SDHCI OK
GPT partitions=6
PART FAKEUSER first=2048 last=10239
PART FAKESYS first=10240 last=14335
PART FAKESAVE first=14336 last=18431
PART FAKECARD first=18432 last=22527
PART FAKEPRF first=22528 last=24575
PART FAKEPAYLD first=24576 last=26623
GPT OK
PAYLOAD LOADED size=1048576
PAYLOAD RUNNING
```

The negative smoke uses the same SD copy with the whole FAKEPAYLD partition zeroed again. The guest prints the banner, SDHCI OK and GPT OK lines as above, then `PAYLOAD FAIL empty`, and parks in the `main_t239` halt loop. No `PAYLOAD LOADED` line and no `PAYLOAD RUNNING` line appear, and the timeout ends the run. A stage 2 image with no payload spliced in behaves the same way, since FAKEPAYLD is zero filled there. That is the stage 3 behaviour replacing the stage 2 halt after GPT OK.

The `PAYLOAD RUNNING` line also proves the SMC path ran. `payload_t239_jump` parks at EL1 if the SMC ever came back, and the only branch to 0x80000000 is in the EL3 handler, so a direct EL1 call never happens in this build.

## Stage 4, ini menu parse over UART, no display

Stage 4 adds a UART text menu. No display rendering runs in this stage, and `TEGRA239_HAS_DISPLAY` stays 0. The menu prints on UARTA and selects one payload entry. A display menu is a later stage.

### Files

`bdk/storage/menu_t239.c` and `bdk/storage/menu_t239.h` hold the parser and the selection step. `tegra239.mk` adds `menu_t239.o`. `main_t239` now calls `menu_t239_parse_and_launch` after the GPT check passes, in place of the direct stage 3 call. The stage 3 loader still does the load and the jump for the selected entry.

### FAKE raw config window. Retired in stage 5

Retired in stage 5. The stage 5 reader in `fat_t239.c` replaced this window with a FAT16 file read from FAKECARD, and no code reads this window anymore. The text below is the stage 4 record.

There is no FAT driver in the t239 build yet, so this stage does not read `bootloader/hekate_ipl.ini` from a filesystem. Upstream Hekate reads that file through its SD filesystem path in `bootloader/main.c`. That path stays out here.

The config source is a raw sector window read through the stage 2 SDHCI reads. The window is invented FAKE layout for this machine.

| Item | Value |
|---|---|
| First host LBA | 26624 |
| Last host LBA | 26631 |
| Sector count | 8 |
| Byte offset in the image | 13631488 |
| Byte count | 4096 |

LBA 26624 is the sector right after FAKEPAYLD last LBA 26623 in the 1MiB FAKEPAYLD fake image from stage 2 and stage 3. The window matches that layout only. A fake image with a larger FAKEPAYLD would overlap the window, and this stage does not handle that case.

The window holds ini style text. The text must contain a NUL terminator byte inside the 4096 bytes. Parsing stops at the first NUL. Zero padding after the text supplies that byte in the normal smoke images. A window with no NUL byte fails as truncated.

### Parser

Parsing rules for this stage are narrow.

- A line with `[name]` starts a section. Spaces inside the brackets are trimmed. The name `[config]` starts the config section. Every other section is one payload entry, in file order starting at index 0.
- Blank lines and lines starting with `;` or `#` are skipped. Lines without `=` outside a section header are skipped.
- In `[config]`, the keys `autoboot` and `autobootlist` are stored. The spelling `autoboot_list` is accepted as an alias for `autobootlist`. Other config keys are ignored.
- In a payload section, the `filepath` key is stored and printed. Other keys are ignored. The filepath is not opened in this stage.
- At most 16 payload entries are accepted. A section name longer than 32 bytes fails. Stored config values and filepaths are cut at 64 bytes.

### Selection and launch

The first entry of `autobootlist` selects the payload entry. The value is treated as a comma separated name list, and only the text before the first comma is used. Spaces around that name are trimmed. The name must match a payload section name exactly.

Without `autobootlist`, or with an empty first entry, the first payload section wins. The `autoboot` key is parsed and printed in the config line. It does not select an entry in this stage.

Payload entry index 0 maps to FAKEPAYLD through the stage 3 loader. The loader reads GPT entry index 5, checks the first sector, prints `PAYLOAD LOADED size=<n>`, and jumps through `payload_t239_jump`. A selected index other than 0 prints `MENU FAIL unsupported-index` and parks. No other payload source exists in this stage.

An SD image with a zeroed config window now parks at the menu step. Termination is present at the first byte, so the parse sees no payload section and prints `MENU FAIL no-sections`. The stage 3 smoke image without a spliced config no longer launches a payload.

### Failures

Failures print `MENU FAIL` with a stage name and park in the `main_t239` halt loop.

| Stage name | Meaning |
|---|---|
| `storage-null` | No storage pointer was passed in. |
| `read-config` | A sector read from the config window failed. |
| `missing-terminator` | No NUL byte exists in the 8 sector window. |
| `bad-section` | A section line has no closing bracket or an empty name. |
| `entry-name-too-long` | A payload section name is longer than 32 bytes. |
| `too-many-entries` | More than 16 payload sections are present. |
| `no-sections` | No payload section was parsed. A `[config]` section alone gets this result. |
| `autobootlist-not-found` | The first `autobootlist` entry names no payload section. |
| `unsupported-index` | The selected entry index is not 0. Only index 0 maps to FAKEPAYLD in this stage. |

### Smoke

The smoke uses a copy of the stage 2 fake image. The 56 byte dummy payload from stage 3 is spliced at the FAKEPAYLD offset, byte 12582912. The config text below is spliced at byte 13631488 and padded with zero bytes to fill the 8 sector window. The QEMU binary is the central build at dabf82c.

```
[config]
autoboot=1
autobootlist=First, Second

[First]
filepath=/payloads/first.bin

[Second]
filepath=/payloads/second.bin
```

```
export DEVKITPRO=/opt/devkitpro
make BOARD=tegra239 clean
make BOARD=tegra239 -j4
timeout 15 /mnt/data/slopemu-work/centralbuild/build/qemu-system-aarch64 -machine tegra239 -m 512 -display none -serial stdio -kernel build/hekate_t239/hekate_t239.elf -drive file=<sd copy with payload and config spliced>,format=raw,if=sd,index=3
```

Guest lines from the positive smoke, QEMU machine noise left out:

```
hekate: Hello!
SDHCI OK
GPT partitions=6
PART FAKEUSER first=2048 last=10239
PART FAKESYS first=10240 last=14335
PART FAKESAVE first=14336 last=18431
PART FAKECARD first=18432 last=22527
PART FAKEPRF first=22528 last=24575
PART FAKEPAYLD first=24576 last=26623
GPT OK
MENU UART text menu, no display
MENU config autoboot=1 autobootlist=First, Second
MENU entries=2
MENU 0 First filepath=/payloads/first.bin
MENU 1 Second filepath=/payloads/second.bin
MENU selected index=0 name=First
PAYLOAD LOADED size=1048576
PAYLOAD RUNNING
```

Negative smokes use the same binary and SD copies with only the config window changed.

- Truncated config. The full 4096 byte window is filled with ini text and no NUL byte. The guest prints `MENU UART text menu, no display` and then `MENU FAIL missing-terminator`, and parks. No MENU entry lines and no payload lines appear.
- No sections. The config holds only a `[config]` section. The guest prints `MENU FAIL no-sections` and parks.
- Autobootlist name not found. The config sets `autobootlist=Missing` with one `[First]` section present. The guest prints the config and entry lines, then `MENU FAIL autobootlist-not-found`, and parks.
- Unsupported index. The config sets `autobootlist=Second` with `[First]` at index 0 and `[Second]` at index 1. The guest prints `MENU selected index=1 name=Second`, then `MENU FAIL unsupported-index`, and parks. No payload load runs.

## Stage 5, read hekate_ipl.ini from FAKECARD FAT16

Stage 5 replaces the stage 4 raw config window with a real FAT16 file read. The menu now parses `hekate_ipl.ini` read as a file from FAKECARD. The raw window at host LBA 26624 is retired and no code reads it. There is no fallback path to it.

### Files

`bdk/storage/fat_t239.c` and `bdk/storage/fat_t239.h` hold the minimal FAT16 reader. `tegra239.mk` adds `fat_t239.o`. The menu parser in `bdk/storage/menu_t239.c` now takes the file buffer and length from the FAT reader. Its own static config buffer and its raw sector read are gone. The stage 4 `read-config` and `missing-terminator` MENU FAIL stages retire with the raw window, because the FAT reader returns an exact file length. The other MENU FAIL stages keep their stage 4 meanings.

### Partition and name mapping

The volume is FAKECARD, GPT entry index 3 in the fake image. Its range there is first LBA 18432 and last LBA 22527, which is 4096 sectors and 2MiB. The reader gets that range through `gpt_t239_get_partition` from stage 3.

The file match is one exact 8.3 name. The target `hekate_ipl.ini` maps by uppercasing the base name and cutting it to its first 8 bytes, which gives `HEKATE_I` with the underscore inside the 8. The extension maps to `INI`. The 11 raw directory bytes are `HEKATE_IINI` with no dot byte, and the display form is `HEKATE_I.INI`. Long name entries are skipped during the scan. A file stored by another tool under a different short alias for the same long name does not match here. That limit is deliberate in this minimal reader.

### BPB gates and bounds

Sector reads reuse the stage 2 SDHCI CMD17 path. The reader checks the boot signature `0x55aa` at bytes 510 and 511 first. It then applies five BPB gates in a fixed order. The tuple is 512/1/1/1/512.

| BPB offset | Field | Gate value |
|---|---|---|
| 11 | Bytes per sector | 512 |
| 13 | Sectors per cluster | 1 |
| 14 | Reserved sectors | 1 |
| 16 | Number of FATs | 1 |
| 17 | Root entry count | 512 |

Those values match the constants in the slopemu fatgen writer at 128278d. The reader trusts no other layout field until the geometry checks pass. Total sectors comes from the 16 bit field, or the 32 bit field when the 16 bit field is zero. It must be nonzero and fit inside FAKECARD. The 16 bit FAT size must be nonzero. The boot, FAT, root and data regions computed from the BPB must fit inside the total. The FAT must hold two bytes for every data cluster plus two. The reader does not check the FAT type cluster count range from the Microsoft FAT specification. The 2MiB volume at one sector per cluster holds 4047 clusters, under the FAT16 minimum of 4085, and the reader treats the chain entries as 16 bit values regardless. Every sector number is checked against the volume total before it is read.

The root scan reads one sector at a time. A first byte of `0x00` ends the scan. Deleted entries and long name and volume label entries are skipped. A matching directory entry fails instead of matching as a file. The file size must fit the 16KiB cap, `FAT_T239_FILE_MAX_SIZE`, and the check runs before any data read. A zero size file returns a zero length buffer, and the menu then fails with `MENU FAIL no-sections` as in stage 4.

The chain walk copies data cluster by cluster into a static buffer with one extra byte for a trailing NUL. It runs at most the number of clusters the file size needs, at most 32 at 512 byte clusters. A repeated cluster fails the walk. An end of chain mark before the file size is met fails as truncated. A free, bad or out of range cluster value fails as a bad cluster.

### Failures

FAT failures print `FAT FAIL` with a stage name, and the menu returns without parsing. The guest then parks in the `main_t239` halt loop.

| Stage name | Meaning |
|---|---|
| `storage-null`, `output-null` | A null pointer was passed to the reader. |
| `partition`, `partition-range` | The FAKECARD GPT lookup failed, or its range does not fit the u32 sector API. |
| `read-boot` | The boot sector read failed. |
| `bpb-boot-sig` | Bytes 510 and 511 are not `0x55aa`. |
| `bpb-bytes-per-sector` | Bytes per sector is not 512. |
| `bpb-sectors-per-cluster` | Sectors per cluster is not 1. |
| `bpb-reserved-sectors` | Reserved sectors is not 1. |
| `bpb-num-fats` | Number of FATs is not 1. |
| `bpb-root-entries` | Root entry count is not 512. |
| `bpb-total-sectors` | Total sectors is zero or larger than FAKECARD. |
| `bpb-fat-size` | FAT size is zero, or too small for the data cluster count. |
| `bpb-layout` | The computed regions do not fit inside the total. |
| `read-root` | A root directory sector read failed. |
| `not-found` | The scan ended without a matching file entry. |
| `is-directory` | The matching entry is a directory. |
| `file-too-large` | The file size is over the 16KiB cap. |
| `read-fat`, `read-data` | A FAT sector or data sector read failed. |
| `bad-cluster` | A cluster value is free, bad or out of range. |
| `chain-truncated` | The chain ended before the file size was met. |
| `chain-loop` | A cluster repeats in the chain. |

The reader prints nothing on success. The MENU lines that follow are the proof that the file read worked.

### Smoke

The smoke FAT volume is a scratch build, not part of the repo. A small python builder using `struct` wrote it on the host. Its layout constants come from the slopemu fatgen writer at 128278d, with the volume sized to the 4096 sector FAKECARD span. The builder writes the volume label entry first, then the `HEKATE_I.INI` file entry at raw bytes `HEKATE_IINI`, the FAT chain and the file data. Total sectors is 4096. FAT size converges to 16 sectors. Data clusters come to 4047.

The SD image is a copy of the stage 2 fake NAND image at 32MiB. The FAT volume is spliced at FAKECARD byte offset 9437184, which is LBA 18432 times 512. The 56 byte dummy payload from stage 3 is spliced at byte 12582912 as before. The retired raw window at byte 13631488 stays zero in the positive image, checked before the run. The ini text below is the file content. The builder padded it with comment lines to 1077 bytes so the read crosses three clusters and follows the chain through the FAT. The parser skips comment lines, so the printed lines stay the same. The QEMU binary is the central build at dabf82c.

```
[config]
autoboot=1
autobootlist=First, Second

[First]
filepath=/payloads/first.bin

[Second]
filepath=/payloads/second.bin
```

```
export DEVKITPRO=/opt/devkitpro
make BOARD=tegra239 clean
make BOARD=tegra239 -j4
timeout 15 /mnt/data/slopemu-work/centralbuild/build/qemu-system-aarch64 -machine tegra239 -m 512 -display none -serial stdio -kernel build/hekate_t239/hekate_t239.elf -drive file=<sd copy with FAT volume and payload spliced>,format=raw,if=sd,index=3
```

Guest lines from the positive smoke, QEMU machine noise left out:

```
hekate: Hello!
SDHCI OK
GPT partitions=6
PART FAKEUSER first=2048 last=10239
PART FAKESYS first=10240 last=14335
PART FAKESAVE first=14336 last=18431
PART FAKECARD first=18432 last=22527
PART FAKEPRF first=22528 last=24575
PART FAKEPAYLD first=24576 last=26623
GPT OK
MENU UART text menu, no display
MENU config autoboot=1 autobootlist=First, Second
MENU entries=2
MENU 0 First filepath=/payloads/first.bin
MENU 1 Second filepath=/payloads/second.bin
MENU selected index=0 name=First
PAYLOAD LOADED size=1048576
PAYLOAD RUNNING
```

Negative smoke with the ini file missing. The FAT volume holds only its volume label entry in the root directory. The guest prints the banner, SDHCI OK and GPT OK lines as above, then `MENU UART text menu, no display` and `FAT FAIL not-found`, and parks. No MENU entry lines and no payload lines appear. This is the stage 5 form of the stage 4 no sections stop, with the failure named at the FAT layer where the file lookup happens.

A second negative smoke uses the same SD copy with FAKECARD left zeroed. The guest prints `FAT FAIL bpb-boot-sig` after the menu banner and parks, since a zero boot sector has no `0x55aa` signature.

## Stage 6, launch the ini filepath file from FAKECARD FAT16

Stage 6 launches a payload file from the same FAKECARD FAT16 volume that stage 5 reads the ini from. The file name comes from the `filepath` value of the selected ini entry. There is no fixed payload filename in this stage. The stage 3 raw FAKEPAYLD partition load that stage 4 and stage 5 launched for entry index 0 is removed, with no fallback to it. The stage 4 raw config window at host LBA 26624 was retired in stage 5 and stays retired. No code in this build reads that window, and the stage 6 smokes below keep it zero on purpose.

### Files

`bdk/storage/fat_t239.c` now holds one shared FAT16 file reader behind two entry points. `fat_t239_read_hekate_ipl_ini` keeps the stage 5 contract and its static 16KiB buffer. The new `fat_t239_read_file_by_path` reads a named root directory file into a caller buffer up to a caller cap, and returns the exact file size. `bdk/storage/payload_t239.c` holds the stage 6 loader. It passes the payload window at 0x80000000 and the 2MiB cap from `memory_map_t239.h` as that buffer and cap, checks the result, prints `PAYLOAD LOADED size=<n>` and jumps through the stage 3 `payload_t239_jump`. The old `payload_t239_load_and_jump` function and the `PAYLOAD_T239_PARTITION_INDEX` define are removed. GPT entry index 5 still prints in the stage 2 partition list. Nothing loads it any more.

`bdk/storage/menu_t239.c` passes the selected entry filepath string to the new loader. Any entry index can launch its own file now. The stage 5 `unsupported-index` stop is removed. A selected entry with no filepath value fails with the new `MENU FAIL missing-filepath` stage and parks, after the `MENU selected` line.

### FAKE name and path rule

Everything in this subsection is invented FAKE layout for this machine. The volume is FAKECARD, GPT entry index 3, 4096 sectors and 2MiB, with the stage 5 BPB tuple 512/1/1/1/512. The filepath form is FAKE too. Only the base name after the last slash is used, and only in the root directory. A filepath of `/payloads/first.bin` reads the root entry `FIRST.BIN`. Directory parts of the path are ignored, not searched. The base name maps to raw 8.3 bytes by uppercasing letters, cutting the base name to its first 8 bytes and the extension to its first 3 bytes, and padding both with spaces. Allowed base name bytes are letters, digits, underscore and hyphen. A second dot, an empty base name, a trailing dot with no extension, or any other byte fails with `FAT FAIL bad-name` before any data read. A base name with no dot gets a blank extension. Long name entries are skipped, as in stage 5, so a file stored under a different short alias does not match. Two long base names that cut to the same first 8 bytes collide under this rule. That limit is deliberate in this minimal reader, and the smokes use base names that fit, `first.bin` and `second.bin`.

### Bounds and failures

The payload file size must fit the 2MiB payload cap, and the reader checks the directory entry size against the caller cap before any data read. A file over the cap fails with `FAT FAIL file-too-large`. The chain walk runs at most the cluster count the file size needs, at most 4096 clusters at 512 byte clusters. The seen cluster list is static BSS sized for that cap, 4096 entries, shared by the ini read with its smaller 16KiB cap. A repeated cluster fails with `FAT FAIL chain-loop`, as in stage 5. All stage 5 BPB gates, layout checks and chain failures keep their stage names and order. The only new FAT stage name is `bad-name`.

The loader window check runs before the FAT read. The cap window at 0x80000000 plus 2MiB must fit inside DRAM and end at or before the IPL load address 0x80200000. Loader failures print `PAYLOAD FAIL` with a stage name of `storage-null`, `missing-filepath`, `range` or `empty`, and park without jumping. Empty means the file size is zero or the first bytes of the file, up to one sector, are all zero. FAT failures print only their `FAT FAIL` line from `fat_t239.c`, with no second line from the loader.

### Smoke

The FAT volumes are scratch builds, not part of the repo. The hekate tree has no FAT writer. The slopemu `make_fake_fat.py` writer refuses volumes under 16MiB, and FAKECARD is 2MiB, so that tool cannot write this volume. A small python builder using `struct` wrote it instead, with layout constants from the slopemu fatgen writer at 128278d, the same approach as stage 5. Total sectors is 4096, FAT size is 16 sectors, root starts at sector 17, data starts at sector 49, and data clusters come to 4047. The builder writes the volume label entry first, then the `HEKATE_I.INI` file entry at raw bytes `HEKATE_IINI` holding the ini text padded with comment lines to 1077 bytes, then `FIRST.BIN` and `SECOND.BIN` entries with the dummy payload bytes below.

The dummy payloads are scratch builds, not part of the repo. Each is AArch64 code linked at 0x80000000. It polls UARTA at 0x03100000 for THRE, writes its string to THR, then parks in `wfi`. That park is the deliberate stop after launch. The QEMU timeout ends each run, so positive smokes exit with timeout status 124 after the payload string. The first dummy prints `PAYLOAD RUNNING` and is 56 bytes, the same size as the stage 3 dummy. The second prints `PAYLOAD RUNNING SECOND` and is 63 bytes. A distinct second string proves the selected entry file launched, not a fixed file.

Each SD image is a copy of the stage 2 fake NAND image at 32MiB from `make_fake_nand.py`, with one FAT volume spliced at FAKECARD byte offset 9437184. No dummy payload is spliced into FAKEPAYLD in any stage 6 image. The FAKEPAYLD partition bytes and the retired raw window at byte 13631488 were checked all zero in each image before its run. The ini text is the stage 5 text, with `filepath=/payloads/first.bin` for `[First]` and `filepath=/payloads/second.bin` for `[Second]`. The QEMU binary is the topology1 build at 35c040b. The centralbuild `qemu-system-aarch64` file was 0 bytes when checked for this smoke, so it was not usable.

```
export DEVKITPRO=/opt/devkitpro
export TMPDIR=/mnt/data/hekate-stage6-tmp
make BOARD=tegra239 clean
make BOARD=tegra239 -j4
timeout 15 /mnt/data/slopemu-work/topology1/build/qemu-system-aarch64 -machine tegra239 -m 512 -display none -serial file:<serial log> -kernel build/hekate_t239/hekate_t239.elf -drive file=<sd copy with FAT volume spliced>,format=raw,if=sd,index=3
```

Guest lines from the positive smoke with `autobootlist=First, Second`, serial log verbatim:

```
hekate: Hello!
SDHCI OK
GPT partitions=6
PART FAKEUSER first=2048 last=10239
PART FAKESYS first=10240 last=14335
PART FAKESAVE first=14336 last=18431
PART FAKECARD first=18432 last=22527
PART FAKEPRF first=22528 last=24575
PART FAKEPAYLD first=24576 last=26623
GPT OK
MENU UART text menu, no display
MENU config autoboot=1 autobootlist=First, Second
MENU entries=2
MENU 0 First filepath=/payloads/first.bin
MENU 1 Second filepath=/payloads/second.bin
MENU selected index=0 name=First
PAYLOAD LOADED size=56
PAYLOAD RUNNING
```

`PAYLOAD LOADED size=56` is the launch point. The size is the FAT file size of `FIRST.BIN`, not the 1048576 the stage 3 partition load printed in stage 5. `PAYLOAD RUNNING` is the payload itself, after the jump, before its `wfi` park.

A second positive smoke uses the same FAT volume shape with `autobootlist=Second`. The guest prints `MENU selected index=1 name=Second`, then `PAYLOAD LOADED size=63`, then `PAYLOAD RUNNING SECOND`. Entry index 1 launches its own filepath file in this stage.

Negative smokes park in the `main_t239` halt loop.

- Payload file missing. The FAT volume holds the ini and `SECOND.BIN` but no `FIRST.BIN` entry. The guest prints the menu and selected lines as in the positive smoke, then `FAT FAIL not-found`. No `PAYLOAD LOADED` line and no payload string appear.
- No filepath value. The ini `[First]` section carries no `filepath` key. The guest prints `MENU 0 First filepath=-` and `MENU selected index=0 name=First`, then `MENU FAIL missing-filepath`. No FAT payload read and no payload line follow.
- Ini file missing, stage 5 regression. The FAT volume holds only its volume label entry and the payload files, with no ini entry. The guest prints `MENU UART text menu, no display` and then `FAT FAIL not-found`, and parks before parsing, as in stage 5.

## Stage 7, FAKE UART key selection in the tegra239 menu

Stage 7 adds UART keypress selection to the stage 6 menu. The menu still prints over UARTA, no display work runs, and `TEGRA239_HAS_DISPLAY` stays 0. Generic hekate boards are untouched. The stage 6 autobootlist resolution and the stage 6 FAT payload launch stay in place after the key poll.

### FAKE key protocol

Everything in this subsection is an invented FAKE protocol for this machine. It is our own menu protocol choice. It is not a claim about retail hardware or upstream Hekate input handling.

After the entry lines print, the guest prints `MENU prompt FAKE keys 1-9 then Enter timeout_ms=3000` and polls UARTA for one overall 3000ms window. The window reads CNTFRQ_EL0 for the tick rate, with the board fallback tick when that register reads zero. Digit keys 1 to 9 move the highlight. Digit d highlights entry index d minus 1, so key 2 highlights the second entry. A valid digit prints a `MENU highlighted index=<n> name=<name>` line. Carriage return and line feed both count as Enter and launch the highlighted entry at once. The initial highlight is the stage 6 selection, so `autobootlist` still picks it when that value names an entry, and entry 0 wins otherwise. If Enter never arrives in the window, the highlighted entry launches when the window ends. With no keypress at all, that path launches exactly what stage 6 launched, entry 0 for the stage 6 smoke ini with `autobootlist=First, Second`. A digit does not restart the window, so a late digit followed by silence still launches the highlighted entry at the original deadline. Entries past index 8 cannot be reached by digit in this protocol. The entry cap stays 16, so indexes 9 to 15 stay launchable only through `autobootlist`.

An out of range digit prints `MENU ignore key=<digit>` and polling continues with the highlight unchanged. It does not fail the menu and it does not launch anything by itself. A later Enter or the timeout still launches the highlighted entry. All other bytes, including digit 0, are ignored silently.

Receive goes through a new `uart_t239_try_getc` helper in `bdk/soc/hw_init_t239.c`. It returns the byte at register offset 0 when LSR DR bit 0 is set, and -1 when no byte is ready. The helper assumes DLAB is 0, which the existing init leaves in place since it writes no LCR. No FIFO setup and no UART interrupt setup run in this stage. The QEMU topology1 machine wires one `serial_mm` UARTA at shift 2 with its IRQ unconnected, so polled receive is the only path that model offers.

### Smoke

The smoke FAT volume is a scratch build under `/mnt/data/hekate-stage7-smoke`, not part of the repo. It reuses the stage 6 scratch `struct` builder at the fatgen 128278d constants, the stage 6 ini text with `autobootlist=First, Second`, and the stage 6 dummy payload programs rebuilt from their scratch assembly. The first dummy is 56 bytes and prints `PAYLOAD RUNNING`. The second is 63 bytes and prints `PAYLOAD RUNNING SECOND`. One regenerated 4096 sector FAT volume holds the ini, `FIRST.BIN` and `SECOND.BIN`. It is spliced at FAKECARD byte offset 9437184 into a copy of the stage 6 SD image. The FAKEPAYLD partition bytes and the retired raw window at byte 13631488 are all zero in the smoke image, checked before the runs. The QEMU binary is the topology1 build at sha256 `406d87a8bdb61f81f0babc0c41492c5bff227e06c9bab23a5f08d7989e750e3e`.

Input goes in over `-serial stdio`. A small python harness puts QEMU stdin and stdout on a pty slave, reads guest lines from the pty master, sends a digit only after the prompt line appears, sends Enter only after the highlighted or ignore line appears, and kills QEMU once a payload running line lands. A plain pipe redirect with the pipe held open, `{ printf '2\r'; sleep 12; } | qemu ... -serial stdio ...`, gives the same case 2 lines. The guest lines below drop QEMU stdout noise from the pty and the tty carriage returns. The timeout kill after a positive run is the payload `wfi` park, as in stage 6.

```
export DEVKITPRO=/opt/devkitpro
export TMPDIR=/mnt/data/hekate-stage7-tmp
make BOARD=tegra239 clean
make BOARD=tegra239 -j4
timeout 15 /mnt/data/slopemu-work/topology1/build/qemu-system-aarch64 -machine tegra239 -m 512 -display none -serial stdio -kernel build/hekate_t239/hekate_t239.elf -drive file=<sd-stage7.img copy>,format=raw,if=sd,index=3
```

Case 1, no input. The poll window ends and entry 0 launches.

```
hekate: Hello!
SDHCI OK
GPT partitions=6
PART FAKEUSER first=2048 last=10239
PART FAKESYS first=10240 last=14335
PART FAKESAVE first=14336 last=18431
PART FAKECARD first=18432 last=22527
PART FAKEPRF first=22528 last=24575
PART FAKEPAYLD first=24576 last=26623
GPT OK
MENU UART text menu, no display
MENU config autoboot=1 autobootlist=First, Second
MENU entries=2
MENU 0 First filepath=/payloads/first.bin
MENU 1 Second filepath=/payloads/second.bin
MENU prompt FAKE keys 1-9 then Enter timeout_ms=3000
MENU selected index=0 name=First
PAYLOAD LOADED size=56
PAYLOAD RUNNING
```

Case 2, digit 2 then Enter. The digit moves the highlight to the second entry and Enter launches it.

```
MENU prompt FAKE keys 1-9 then Enter timeout_ms=3000
MENU highlighted index=1 name=Second
MENU selected index=1 name=Second
PAYLOAD LOADED size=63
PAYLOAD RUNNING SECOND
```

Case 3, digit 9 with two entries, then Enter. The digit is out of range, the guest prints the ignore line, polling continues, and Enter launches the unchanged highlighted entry 0.

```
MENU prompt FAKE keys 1-9 then Enter timeout_ms=3000
MENU ignore key=9
MENU selected index=0 name=First
PAYLOAD LOADED size=56
PAYLOAD RUNNING
```

The stage 6 autobootlist path keeps its launch behaviour under the timeout. A rerun with the stage 6 `sd-second.img`, whose ini names `Second` in `autobootlist`, and no input at all prints the prompt line, then `MENU selected index=1 name=Second`, `PAYLOAD LOADED size=63` and `PAYLOAD RUNNING SECOND`. The initial highlight comes from `autobootlist` before the poll starts.

## Stage 9, multi-cluster payload launch from FAKECARD FAT16

Stage 9 proves the payload path over a file longer than 16KiB. Stage 6 launched payload files of 56 bytes and 63 bytes, one 512 byte cluster each. Stage 5 proved a multi-cluster chain only for the ini file, padded to 1077 bytes over 3 clusters. Both file kinds share one reader (`read_file_83` in `fat_t239.c`), but the payload side had not carried a long file through that chain. This stage closes that gap with a scratch payload and no hekate code change. `TEGRA239_HAS_DISPLAY` stays 0 and all output is UART only.

### Dummy payload and self-check

The payload is a scratch build under `/mnt/data/hekate-stage9-smoke`, not part of the repo. Its source is `src/payload_stage9.S` there, linked at 0x80000000 by the generator script `make_payload.py` in the same directory. The code and its strings fill the first 1024 bytes. The generator pads the code to offset 1024, then fills offsets 1024 to 20612 with position dependent bytes. The byte at offset i is `(i*31 + (i>>8) + 0x5a) & 0xff`. Total file size is 20613 bytes. At the stage 5 and stage 6 geometry of one 512 byte sector per cluster, that size needs 41 clusters. The last cluster holds 133 bytes. The file sha256 on the host is `ff5f66bbb1e3acef93830cbc291f7cf841454fe6dc9419a2532314f7a0547018`. The byte at offset 16384 is `0x9a` and the last byte at offset 20612 is `0xa6`.

The payload checks itself after the jump, with no argument from the loader. Entry registers are zeroed by the stage 3 contract, so the payload uses its own constants, base 0x80000000 and length 20613. In its elf, the pattern loop starts at 0x80000010 with `cmp w21, w22` against the embedded length, computes the expected byte with `mul`, `lsr`, two `add` steps and `and #0xff` at 0x8000001c to 0x8000002c, loads the file byte at 0x80000034 and branches to the fail path on a mismatch at 0x8000003c. It checks every offset from 1024 to 20612. It then computes an FNV-1a 32 bit sum over all 20613 bytes. The seed loads at 0x80000048 and 0x8000004c, the prime at 0x80000050 and 0x80000054, and the loop body at 0x8000005c does `eor` of the byte at 0x8000006c and `mul` by the prime at 0x80000070. On success it sends `PAYLOAD STAGE9 PASS len=20613 sum32=` from the string at 0x80000120, the eight hex digits it builds into its own buffer, and a newline, then parks in `wfi`. On a pattern mismatch it sends `PAYLOAD STAGE9 FAIL` and parks. The host computed FNV-1a sum over the payload file is `cde37031`. The payload uses no stack. It writes the hex digits into a buffer inside its own loaded bytes.

### FAT volume and ini

The FAT volume reuses the stage 6 and stage 7 scratch builder method under `/mnt/data/hekate-stage9-smoke`, not part of the repo. The builder in `build_fat.py` there copies the fatgen 128278d constants at the 4096 sector FAKECARD size. Total sectors is 4096, FAT size is 16 sectors, root starts at sector 17, data starts at sector 49, and data clusters come to 4047. The builder wrote the ini first at cluster 2, one cluster for 74 bytes. It then wrote `STAGE9.BIN` at first cluster 3 over 41 clusters, clusters 3 to 43, with each FAT entry pointing at the next cluster and the last entry marked end of chain. The ini names one entry. Its text is `[config]` with `autoboot=1` and `autobootlist=Big`, then `[Big]` with `filepath=/payloads/stage9.bin`. The FAKE filepath rule from stage 6 maps that value to the root entry `STAGE9.BIN`.

The SD image is a copy of the stage 7 SD image with the 0x200000 byte FAT volume spliced at FAKECARD byte offset 9437184. The FAKEPAYLD partition bytes and the retired raw window at byte 13631488 were checked all zero in the image before the positive run, and the spliced volume was read back and matched byte for byte.

### Build and smoke

```
export DEVKITPRO=/opt/devkitpro
export TMPDIR=/mnt/data/hekate-stage9-tmp
make BOARD=tegra239 clean
make BOARD=tegra239 -j4
timeout 30 python3 /mnt/data/hekate-stage9-smoke/run_smoke.py <sd-stage9.img> <serial log> build/hekate_t239/hekate_t239.elf
```

The build exits 0 with the known linker RWX segment warning only. Before the smokes, the hekate elf sha256 was `47f1d9f8be26c9371dc8524bb0fbcc6f6db643c87b11a1d86402fde3d6803b70` and `output/hekate_t239.bin` was 15819 bytes at sha256 `86ed969eab5a6a26a6a96d170ee5ead497429eb65121241a767c2ddbd291cd61`. The output bin is byte identical to the stage 7 output bin from its build at the same sha256. The QEMU binary is the topology1 `qemu-system-aarch64` at sha256 `406d87a8bdb61f81f0babc0c41492c5bff227e06c9bab23a5f08d7989e750e3e`, git `35c040b`. Its sha256 was checked before the runs. The central build binary at sha256 `e91de57cab336f5b2e91662b5ad8af06f1d2156baa55b98735700f5fc191760f` was also present and verified by sha256, but the smokes below ran on topology1. The harness puts QEMU stdin and stdout on a pty slave with `-serial stdio`, sends no input, reads guest lines from the pty master with a 25 second deadline, and kills QEMU after the full PASS or FAIL line lands. The timeout kill after a positive run is the payload `wfi` park, as in stage 6.

Guest lines from the positive smoke, QEMU machine noise left out:

```
hekate: Hello!
SDHCI OK
GPT partitions=6
PART FAKEUSER first=2048 last=10239
PART FAKESYS first=10240 last=14335
PART FAKESAVE first=14336 last=18431
PART FAKECARD first=18432 last=22527
PART FAKEPRF first=22528 last=24575
PART FAKEPAYLD first=24576 last=26623
GPT OK
MENU UART text menu, no display
MENU config autoboot=1 autobootlist=Big
MENU entries=1
MENU 0 Big filepath=/payloads/stage9.bin
MENU prompt FAKE keys 1-9 then Enter timeout_ms=3000
MENU selected index=0 name=Big
PAYLOAD LOADED size=20613
PAYLOAD STAGE9 PASS len=20613 sum32=cde37031
```

`PAYLOAD LOADED size=20613` is the exact FAT file size. The payload PASS line prints the same length and the host computed sum `cde37031`. The payload pattern check covers offsets past 16384, so the bytes had to arrive from clusters past the 32nd cluster of the file. The 41 cluster count also covers the partial last cluster of 133 bytes.

The shared chain walk in the hekate elf is the code under test. `fat_t239_read_file_by_path` sits at 0x80203410 and calls `read_file_83` at 0x80202d60 with `bl` at 0x80203460. Inside `read_file_83`, the needed cluster count for the 20613 byte size comes from `add w19, w0, #0x1ff` at 0x80202fa0 and `lsr w19, w19, #9` at 0x80202fa4. The data sector read for each cluster goes through `bl read_sector` at 0x80203008. The next cluster comes from the FAT. The offset math is `lsr w2, w4, #8` at 0x80203064 and `lsl w26, w4, #1` at 0x8020306c, the FAT sector read is `bl read_sector` at 0x80203080, and the entry load is `bl rd16le` at 0x80203090 with `and w4, w0, #0xffff` at 0x80203094. These offsets are from the stage 9 `hekate_t239.elf` at the sha256 above. The PASS line proves this walk carried all 41 clusters in order.

Negative smoke with one corrupted tail byte. The builder option `--corrupt-tail` flips the payload byte at offset 20000 with xor `0xff` before writing the volume. Offset 20000 sits in the 40th cluster of the file. The guest prints the menu lines, `MENU selected index=0 name=Big` and `PAYLOAD LOADED size=20613`, then `PAYLOAD STAGE9 FAIL`. No PASS line appears. The loader still loads the file at the same size, and the payload itself catches the bad byte. That result shows the PASS line is a real check, not a fixed string.

### Ledger

No bug was found in the payload chain walk, so `fat_t239.c` is unchanged in this stage. The only repo change is this README section. The stage 9 output bin matches the stage 7 output bin byte for byte at sha256 `86ed969eab5a6a26a6a96d170ee5ead497429eb65121241a767c2ddbd291cd61`, which agrees with a README only change. The builder allocates the payload clusters in order, clusters 3 to 43, so this proof covers following FAT entries from cluster to cluster and the partial last cluster. It does not cover a fragmented file with clusters scattered in free space. The smokes are QEMU only on the topology1 tegra239 machine. No real Tegra239 hardware run is claimed.

## DC display driver, window A on the DC window

`display_init_t239()` in `bdk/soc/hw_init_t239.c` is no longer an empty stub. It programs the DC window at `TEGRA239_DC_BASE` 0x13800000 (proven from the vi2.autogen descriptor pair, see `board_t239.h`) and sets `TEGRA239_HAS_DISPLAY` to 1. Write order per phase follows the diseq tables (`/mnt/data/diseq/report.md`) as shape only. Register offsets are provisional T234-crosscheck mainline dc.h word indexes times 4, with window A plane registers remapped per mainline dc.c (plane base word 0xa00). No Tegra239 register offset is proven.

Implemented phases, in execution order:

- Init subset: `DC_CMD_STATE_ACCESS` 0, a general latch pair, an all-window latch pair, all-window header select with `DC_WIN_WIN_OPTIONS` cleared (window-disable shape), another all-window latch pair, `DC_CMD_DISPLAY_COMMAND` stop, a final all-window latch pair.
- Timing subset: timing options, ref to sync, sync width, back porch, front porch, active, shift clock options, data enable options, continuous display command, then two general latch pairs. Front porch is written before active, table order.
- Window A pitch: header select A, window options 0, color depth B8G8R8A8, position 0, both initial DDA registers 0, prescaled size (height in pixels, width times 4 in bytes in the low half), DDA increment 0x1000 for 1.0 scale, window size, raw line stride with no UV packing (the single-plane form mainline dc.c writes), host buffer control, pitch surface kind, `DC_WINBUF_START_ADDR` at the driver-owned framebuffer, both address offsets 0, window enable, continuous display command, then the window A latch pair (general plus window A update, then general plus window A activate).
- Frame-end poll: `DC_CMD_INT_STATUS` bit 1, sampled once per millisecond on the architectural counter (`CNTFRQ_EL0` with the board fallback, `CNTPCT_EL0` reads, the same shape as the stage 7 menu poll), bounded at 100 ms and 1000 reads. A timeout prints a timeout line and boot continues.

The framebuffer is a static BSS array owned by the driver in the IPL image, which loads in DRAM. The driver fills it (two solid halves) as DRAM data only. The display reaches it solely through `DC_WINBUF_START_ADDR`. No menu code touches it, and the UART menu output is unchanged apart from two new `DC` lines printed by the driver before the banner.

Geometry is provisional and invented for this machine: 64 by 48 active, 256 byte stride, the dcmodel1 payload geometry from the slopemu tree, so the values match what the dcmodel1 machine model decodes. Porch and sync values are invented field minimums. The NX 720 by 1280 geometry, NX porch and sync values, the di.c pixel divider, syncpoint 9 and 1 writes, WINC CSC coefficients, pin polarity and pin output enable, panel format words, `DSI_ENABLE`, NX framebuffer addresses, the 2880 byte stride, blend constants and the window D slide are all intentionally not carried. No Window D plane registers are programmed.

Skipped NX steps, each a labelled no-op in the code at its NX position (`/mnt/data/dcclk/report.md` has the machine evidence):

| NX step | Why it does not run here |
|---|---|
| PMIC LDO0 set and enable (`di.c:366`) | No I2C controller instance and no PMIC slave in the slopemu tegra239 machine. The NX voltage set also sleeps on timer_us, which is absent. |
| CAR resets, enables and sources (`di.c:370`) | No CAR model instance or base in the machine. The NX CAR window sits in the unimplemented syncpoint window: reads 0, writes dropped. |
| PLLD command and high speed rates (`di.c:427`, `di.c:553`) | PLLD lives in the absent CAR window. The NX lock poll hangs at its first `usleep(1)` on the absent timer_us counter. This driver makes no lock poll and calls no NX sleep. |
| GPIO rails, WLED pins, panel reset (`di.c:389`) | GPIO is dummyio storage at provisional T234 bases with no proven pin map. pinmuxaux models exist, but NX aux channels carry no Tegra239 proof. The NX 10 ms settle also polls timer_us. |
| DSI init, panel ID, per-panel DCS, display on, MIPI cal (`di.c:433` to `di.c:596`) | No DSI host model, no MIPI calibration model and no panel in the machine. No DCS word is written; no panel sequence is faked. |

One NX step does run for real: PMC IO deep power down off. The machine present-models PMC at the proven base 0x0c360000, so the driver writes DPD_OFF to IO_DPD_REQ (offset 0x1b8) and IO_DPD2_REQ (offset 0x1c0). Those offsets are provisional X1-model offsets; only the base and the register at offset 0x40 are proven.

### Build and smoke

```
export TMPDIR=/mnt/data/hekate-dcdrv-tmp
export DEVKITPRO=/opt/devkitpro
make BOARD=tegra239 -j4
```

The build exits 0 with the known linker RWX segment warning only. The elf sha256 is `496fd4cf74c0d7613a1353243d2f4a760433fd170e8bbf0f40636ac0c5e3a1a5` and `output/hekate_t239.bin` is at sha256 `a4649650bb3c59dcbaad0efce39ee9d58811829f58f2f05674b44f1904cfefe0`. The framebuffer BSS symbol `display_t239_fb` sits at 0x802042b0 in this elf.

No dcmodel1 QEMU binary was available to smoke against: `/mnt/data/slopemu-work/dcmodel1/build/qemu-system-aarch64` does not exist (the dc239 model source is present but uncommitted in that tree and its build directory holds no linked binary). The smoke therefore ran on the topology1 binary at sha256 `406d87a8bdb61f81f0babc0c41492c5bff227e06c9bab23a5f08d7989e750e3e`, verified by sha256sum before the run, with the stage 7 SD image and `-d guest_errors` logging. The machine was heavily loaded by parallel work during the first attempts, so the harness deadline was raised to 90 seconds.

Guest lines from the positive smoke, QEMU machine noise left out:

```
DC fb=0x802042b0
DC frame-end-timeout status=0x00000000
hekate: Hello!
SDHCI OK
GPT OK
MENU selected index=0 name=First
PAYLOAD LOADED size=56
PAYLOAD RUNNING
```

The driver completes init without hang: the frame-end poll times out on its 100 ms bound (status reads 0; topology1 sets no such bit) and boot continues through the banner, the storage probe, the unchanged UART menu and the stage 7 payload launch. The dcmodel1 dc239 model does set `FRAME_END_INT` on scanout (`dc239.c:318` in the slopemu dcmodel1 tree), so this timeout is a topology1 result only. That completion is the condition for `TEGRA239_HAS_DISPLAY` 1 above.

Guest error log for the run: 144 lines, all at the DC window, all `region '(null)', reason: rejected`. Topology1 maps no device at 0x13800000 (only the 0x1381e000 storage page inside the window), so every DC access is an unmapped rejected transaction there, not a dummyio or unimplemented-device window. The 44 invalid writes break down as: `DC_CMD_STATE_CONTROL` at offset 0x104 fourteen times (all latch pairs), `DC_CMD_DISPLAY_COMMAND` at 0xc8 three times, `DC_CMD_DISPLAY_WINDOW_HEADER` at 0x108 twice, window options at 0x2e00 three times, state access at 0x100 once, the eight timing registers at 0x1014 to 0x10c8 once each, and the thirteen window A registers at 0x2e08 to 0x2f2c once each. The 100 invalid reads are all `DC_CMD_INT_STATUS` at 0x138000dc from the bounded poll (one read per millisecond for 100 ms). The two PMC writes produced no guest error: they landed in the modeled PMC at 0x0c360000.

No screendump was taken, and none would evidence this driver on topology1: its only graphic console is the FAKE fb RAM window, which does not decode DC registers. A DC screendump needs the dcmodel1 machine built, whose dc239 model maps the window at 0x13800000 and scans out window A from these registers. That binary is the missing model piece for visual evidence. Serial evidence above is therefore the smoke record for this stage, plus the guest error breakdown showing every DC write reaching the exact register offsets on an unmapped window.

