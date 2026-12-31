#!/usr/bin/env bash
# Freestanding modules and emulator-only SRAM diagnostic. No flash writer.
set -euo pipefail
cd "$(dirname "$0")"
T=${MIPS_ROOT:-/usr}
export PATH="$T/bin:$PATH" LD_LIBRARY_PATH="$T/lib/x86_64-linux-gnu:${LD_LIBRARY_PATH:-}"
X=mipsel-linux-gnu-
mkdir -p ../build
work=$(mktemp -d "$PWD/../build/test.XXXXXXXX")
export TMPDIR="$work"
for s in calibration/receiver.c p25/stream.c runtime/memory.c rf/synth.c boot/probe.S boot/diagnostic.c; do
  "${X}gcc-12" -B"$T/bin/$X" -Os -EL -march=mips1 -mfp32 -msoft-float -mno-mips16 \
    -mno-abicalls -fno-pic -fno-pie -G0 -ffreestanding -fno-stack-protector \
    -Wall -Wextra -Werror -c "$s" -o "$work/$(basename "${s%.*}").o"
done
root=$PWD
cd "$work"
"${X}ld" -EL -static -T "$root/boot/probe.ld" probe.o diagnostic.o receiver.o synth.o memory.o -o probe.elf
test -z "$("${X}nm" -u probe.elf)"
"${X}nm" -n probe.elf >probe.sym
"${X}objcopy" -j .text -O binary probe.elf probe.bin
"${X}ld" -EL -static -Ttext 0x82140000 -e factory_rx receiver.o memory.o stream.o synth.o -o modules.elf
test -z "$("${X}nm" -u modules.elf)"
"${X}nm" -n modules.elf >modules.sym
"${X}objcopy" -j .text -j .rodata -O binary modules.elf modules.bin
"${X}size" *.o
echo "$work"
