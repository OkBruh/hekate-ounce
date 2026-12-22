#!/usr/bin/env bash
#
# Launch hekate_t239 + Nyx on the slopemu tegra239 virt machine.
#
# Default mode opens the QEMU SDL3 window and prints the serial log on
# this terminal. Nyx and Horizon share the T239 NVDisplay console.
# SDL keyboard goes through the machine's t239 virtual input: arrows or
# WASD move the Nyx cursor, Z or Enter clicks, X or Backspace closes.
# Keys typed in this terminal go to the PL011 serial port: w/a/s/d move,
# space or e clicks, b closes.
#
# Headless mode checks the serial log only.
# Environment overrides:
#   QEMU      path to qemu-system-aarch64
#   BIOS      path to the QEMU pc-bios directory
#   KERNEL    path to build/hekate_t239/hekate_t239.elf
#   RUN_DIR   output directory for headless artifacts

set -euo pipefail

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/.." && pwd)

QEMU=${QEMU:-"$ROOT/tegra_slopemu/build/qemu-system-aarch64"}
BIOS=${BIOS:-"$ROOT/tegra_slopemu/pc-bios"}
KERNEL=${KERNEL:-"$HERE/build/hekate_t239/hekate_t239.elf"}
RUN_DIR=${RUN_DIR:-"$HERE/build/tegra239_run"}

MODE=sdl
SECONDS_TO_RUN=45

usage() {
	cat <<EOF
Usage: $(basename "$0") [--headless] [--seconds N]

  (no flags)     Run with the SDL3 display and serial on the terminal.
  --headless     Run with no display, save serial.log.
  --seconds N    Headless run time before quit.
                 Default: 45.
  -h, --help     Show this help.

The kernel is built automatically if it is missing and DEVKITPRO is
available (defaults to /opt/devkitpro).
EOF
}

while [[ $# -gt 0 ]]; do
	case "$1" in
	--headless)
		MODE=headless
		shift
		;;
	--seconds)
		shift
		if [[ $# -eq 0 || ! "$1" =~ ^[0-9]+$ || "$1" -eq 0 ]]; then
			echo "error: --seconds needs a positive integer" >&2
			exit 2
		fi
		SECONDS_TO_RUN=$1
		shift
		;;
	-h|--help)
		usage
		exit 0
		;;
	*)
		echo "error: unknown argument: $1" >&2
		usage >&2
		exit 2
		;;
	esac
done

if [[ ! -x "$QEMU" ]]; then
	echo "error: QEMU binary not found or not executable: $QEMU" >&2
	exit 1
fi

if [[ ! -f "$KERNEL" ]]; then
	if [[ -z "${DEVKITPRO:-}" && -d /opt/devkitpro ]]; then
		export DEVKITPRO=/opt/devkitpro
	fi
	if [[ -z "${DEVKITPRO:-}" ]]; then
		echo "error: $KERNEL is missing and DEVKITPRO is not set." >&2
		echo "Build with: cd \"$HERE\" && export DEVKITPRO=/opt/devkitpro && make BOARD=tegra239 -j4" >&2
		exit 1
	fi
	echo "Building hekate_t239 + Nyx..."
	(cd "$HERE" && make BOARD=tegra239 -j4)
fi

HOS_DIR=${HOS_DIR:-"$ROOT/tegra_slopemu/ounce"}
HOS_IMAGE=${HOS_IMAGE:-"$ROOT/Ozone-malev0/mesosphere/out/qemu_virt_arm64_armv8a/debug/mesosphere-kips.bin"}
for var in QEMU BIOS KERNEL HOS_DIR HOS_IMAGE; do
 [[ ${!var} = /* ]] || printf -v "$var" '%s/%s' "$PWD" "${!var}"
done
# The T239 GPU gates all host renderers (including Metal) on this flag.
# Without it vi2 can present surfaces while guest draws have no renderer.
export T239_GPU_GL=1
DRAM=${DRAM:-custom}
case "$DRAM" in
 custom) profile=0 ;;
 K3KL2L20DM-JGCT) profile=1 ;;
 MT62F768M64D4EK-026) profile=2 ;;
 H58GE6AK8BX107) profile=3 ;;
 *) echo "Unknown DRAM part" >&2; exit 2 ;;
esac
RAM_GIB=${RAM_GIB:-12}
[[ "$RAM_GIB" =~ ^([4-9]|1[0-9]|2[0-4])$ ]] || exit 2
(( profile == 0 || RAM_GIB == 12 )) || exit 2
mkdir -p "$RUN_DIR"
RUN_DIR=$(cd "$RUN_DIR" && pwd)
mkdir -p "${SD_DIR:-$HERE/.t239-sd}"
cd "${SD_DIR:-$HERE/.t239-sd}"
[[ ! -L sd.img && ( ! -e sd.img || -f sd.img ) ]] || exit 2
[[ -e sd.img ]] || (set -C; : >sd.img)

# Fixed guest filenames with private bindings for each run.
# Keep live hostfs bindings outside the tree removed by make clean.
work=$(mktemp -d "${TMPDIR:-/tmp}/hekate-guest.XXXXXXXX")
cleanup_guest() {
	local result=$?
	if [[ -d "$work" && ! -L "$work" ]]; then
		rm -f "$work"/{entry.bin,sd.img,mesosphere-kips.bin,ounce-hostfs.cfg,romfs,dtb} &&
			rmdir "$work" || echo "Guest directory retained at $work" >&2
	fi
	exit "$result"
}
trap cleanup_guest EXIT
ln -s "$PWD/sd.img" "$work/sd.img"
if [[ -r "$HOS_DIR/ounce-hostfs.cfg" && -f "$HOS_IMAGE" ]]; then
	ln -s "$HOS_IMAGE" "$work/mesosphere-kips.bin"
	for name in ounce-hostfs.cfg romfs dtb; do
		ln -s "$HOS_DIR/$name" "$work/$name"
	done
fi
cd "$work"

# Match Ozone's raw AArch64 startup. Direct ELF startup stalls the ADSP.
# Branch to the separately loaded IPL, preserving the FDT argument.
python3 - <<'PY'
import struct
offset = (0x80200000 - 0x84000000) // 4
with open("entry.bin", "xb") as entry:
    entry.write(struct.pack("<I60x", 0x14000000 | (offset & 0x03ffffff)))
PY
COMMON_ARGS=(
	-machine virt,virtualization=on,gic-version=2,num-spis=672,t239-memmap=on,t239-dram=$DRAM
	-cpu max,cntfrq=31250000
	-smp 4
	-m "${RAM_GIB}G"
	-nic none
	-semihosting-config enable=on,target=native,userspace=on
	-device "loader,addr=0x8ff00020,data=$profile,data-len=4"
	-device "loader,file=$KERNEL"
	-kernel "$work/entry.bin"
	-L "$BIOS"
)

if [[ "$MODE" == headless && "${T239_TRACE_WINDOWS:-0}" == 1 ]]; then
	COMMON_ARGS+=(-d unimp)
fi

status=0
if [[ "$MODE" == sdl ]]; then
	echo "Launching hekate_t239 + Nyx with the SDL3 display."
	echo "SDL keyboard: arrows/WASD move, Z/Enter click, X/Backspace back."
	echo "Terminal keys go to the serial port: w/a/s/d move, space/e click, b back."
	"$QEMU" "${COMMON_ARGS[@]}" -display sdl3 -serial stdio -monitor none || status=$?
	exit "$status"
fi

EXPECTED_RAM="$RAM_GIB" EXPECTED_PROFILE="$profile" python3 - "$RUN_DIR" "$SECONDS_TO_RUN" "$QEMU" "${COMMON_ARGS[@]}" <<'PY' || status=$?
import os, subprocess, sys
from pathlib import Path
log = Path(sys.argv[1]) / "serial.log"
log.unlink(missing_ok=True)
with subprocess.Popen(sys.argv[3:] + ["-display","none","-serial","file:"+str(log),
                                      "-monitor","stdio"], stdin=subprocess.PIPE,
                      stdout=subprocess.DEVNULL, stderr=(log.parent / "hos.log").open("wb")) as proc:
    try:
        proc.wait(timeout=int(sys.argv[2]))
    except subprocess.TimeoutExpired:
        proc.communicate(b"quit\n", timeout=10)
    if proc.returncode:
        sys.exit(proc.returncode)
data = log.read_text(errors="replace")
print(data.split("NYX Stock handoff")[0])
hardware = "NYX T239 FDT GiB={} profile={} ".format(os.environ["EXPECTED_RAM"], os.environ["EXPECTED_PROFILE"])
if not all(marker in data for marker in (hardware, "NYX boot NVDisplay 1920x1080", "NYX compat init","NYX SD ","NYX compose native 1920x1080 update 1920x1080")):
    sys.exit("Missing Nyx serial markers")
if "NYX Stock handoff" in data:
    import re
    hos = (log.parent / "hos.log").read_bytes()
    if b"Horizon Kernel (Mesosphere)" not in hos or not all(
        re.search(rb"KProcess::Run.*name=" + name + rb"\s", hos) for name in (b"System", b"Overlay")
    ):
        sys.exit("Horizon did not reach System and Overlay within the test interval")
    print("Verified in-guest Horizon System and Overlay startup")
    if os.getenv("T239_TRACE_WINDOWS") == "1":
        frames = re.findall(rb"window \d+ update handle 0x[1-9a-f]\w* size 0x4380780 ", hos.split(b"Horizon Kernel (Mesosphere)", 1)[1])
        if len(frames) < 2:
            sys.exit("Missing Horizon NVDisplay updates")
        print("Horizon 1920x1080 NVDisplay updates:", len(frames))
PY
exit "$status"
