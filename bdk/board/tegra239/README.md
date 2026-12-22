# hekate-ounce on tegra_slopemu

This AArch64 target runs on the sibling tegra_slopemu checkout with the T239 memory map enabled. It is intended for the emulator only. The IPL at 0x80200000 starts the embedded Nyx image at 0x81000000. The fallback serial menu uses a separate SDMMC4 probe.

## Build and run

From the hekate-ounce root, with devkitA64 installed and the emulator already built, run

```sh
export DEVKITPRO=/opt/devkitpro
make BOARD=tegra239 clean
make BOARD=tegra239 -j4
./run_tegra_slopemu.sh --headless --seconds 5
./run_tegra_slopemu.sh
```

Headless mode checks the serial markers for initialization, SD and composition. It writes build/tegra239_run/serial.log and never requests a framebuffer capture. Set RUN_DIR to change the log directory. QEMU, BIOS and KERNEL override the executable, firmware directory and IPL ELF.

LVGL renders at 1920x1080 with a 150 DPI layout. Nyx submits a pitch-linear XRGB8888 surface to NVDisplay window 0 through the virt SMMU. Column scanning from the right compensates for the clockwise-mounted portrait panel. The command buffers and page tables start at 0x82000000 and the framebuffer starts at 0x82200000. LVGL scales font metrics and glyph coverage together by 1.5, including the Home symbols. The brightness slider changes RGB gain in software. Virtual touch uses the T239 input window at 0x1fff0000. Serial controls are WASD, space or E to select, and B to go back.

## Persistent virtual SD

The launcher enables native ARM semihosting. **Run only trusted kernels, SD contents and payloads.** Guest code can access host files with the emulator user's privileges. Run one instance per image and stop QEMU before editing the image externally.

The default image is .t239-sd/sd.img outside the build tree. Set SD_DIR to use a different directory. Nyx formats an empty image as a 64 MiB FAT volume and seeds missing INI files, icons and res.pak. A nonempty image must have the same size and a mountable filesystem. No physical card is required.

The board default hekate_ipl.ini includes a Stock entry matching the upstream template. Autoboot is off by default. Selecting Stock (stock=1 without a payload) loads mesosphere-kips.bin through semihosting at 0x84000000, below the Nyx heap at 0x86000000. Nyx checks the image size, entry branch and MSS1 header, closes the SD image and branches at EL1 without resetting the machine or restarting QEMU. The image must be trusted. Nyx releases its display channels and SMMU stream before vi2 takes over the same NVDisplay console. The launcher loads the IPL ELF separately and starts a single branch at the virt raw entry to preserve the Ozone machine startup path. This boots Horizon userland on Mesosphere. It does not load package3 or the retail kernel.

The launcher exports `T239_GPU_GL=1`. This enables the T239 renderer on both Metal and OpenGL builds. Without it Horizon can submit identical black buffers even when the display controller and services are running. For SDL diagnostics, set `T239_PERF` to an absolute log path and compare `present` with `changed`. Headless submissions alone do not verify picture changes.

HOS_IMAGE overrides the path to mesosphere-kips.bin. HOS_DIR defaults to the sibling tegra_slopemu/ounce directory. Its ounce-hostfs.cfg supplies the firmware directory, host SD directory and NAND image. These are independent of Nyx's sd.img. Do not run two HOS instances against the same NAND. Headless Stock boots write hos.log to RUN_DIR and check for the Horizon kernel, System and Overlay within the same --seconds interval as Nyx. With Stock autoboot enabled, set T239_TRACE_WINDOWS=1 for a headless run to also require repeated Horizon 1080p NVDisplay submissions. Allow at least 45 seconds for this test.

Place trusted raw AArch64 binaries linked at 0x80000000 in bootloader/payloads. The limit is 2 MiB and the length must be a multiple of four. Payloads and manual Launch entries use this same entry point. Example bootloader/hekate_ipl.ini section

```ini
[Demo]
payload=bootloader/payloads/demo.bin
```

Nyx supports timed autoboot of Stock or a selected raw payload. Tap Cancel autoboot during the configured delay to stay in Nyx. A zero delay launches immediately. Set autoboot=0 in the INI to disable it. Reboot and Power Off use QEMU PSCI. Direct package3 loading and T210 relocators are unsupported. Saving an option to FAT does not implement the associated hardware. Console Info opens microSD details, battery readings and HW & Fuses. The Home emuMMC manager reads its configuration and supports file-based selection. The virtual SD backend serves FatFs only. Nyx has no raw NAND connection to the separate Ozone GPT image. Backup and restore require a block backend. The Nyx SD partition manager assumes at least 2048 MiB for the FAT partition and cannot use the 64 MiB image. USB export is unavailable.

## Machine information

The IPL reads the 64-bit RAM size from the memory node in the QEMU device tree at 0x83f80000 before starting Nyx. The launcher passes the selected DRAM part to QEMU and writes its profile index at 0x8ff00020 because the FDT omits the part number. Only a 12 GiB bank can use a retail profile. The numbers below follow tegra_slopemu/include/hw/arm/t239_dram.h.

| DRAM | Index | RAM_GIB | Rated MHz |
| --- | --- | --- | --- |
| custom (default) | 0 | 4 to 24, default 12 | unspecified |
| K3KL2L20DM-JGCT (Samsung) | 1 | 12 | 3750 |
| MT62F768M64D4EK-026 (Micron) | 2 | 12 | 3200 estimated |
| H58GE6AK8BX107 (SK hynix) | 3 | 12 | 4266 estimated |

For example, run `DRAM=K3KL2L20DM-JGCT ./run_tegra_slopemu.sh` or `RAM_GIB=6 ./run_tegra_slopemu.sh`.

Nyx reads TMP451 temperature, MAX17050 battery telemetry and MAX77986 input status through normal-mode I2C. Time comes from semihosting SYS_TIME in UTC with the saved Nyx clock offset and its approximate March to October DST rule. Charger control and PMIC programming are unavailable. Console Info uses the upstream HW & Fuses, microSD and Battery window layouts. The wafer grid is illustrative and has no selected die. Unavailable values are marked N/A, identifying data is hidden and unsupported toolbar actions are dimmed. No X1 vulnerability check runs.
