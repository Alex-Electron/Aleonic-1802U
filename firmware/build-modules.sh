#!/usr/bin/env bash
# A freestanding test image. No reset entry, ROM monitor or flash writer.
set -euo pipefail
cd "$(dirname "$0")"
T=${MIPS_ROOT:-/usr}
export PATH="$T/bin:$PATH" LD_LIBRARY_PATH="$T/lib/x86_64-linux-gnu:${LD_LIBRARY_PATH:-}"
X=mipsel-linux-gnu-
mkdir -p ../build
work=$(mktemp -d "$PWD/../build/test.XXXXXXXX")
export TMPDIR="$work"
for s in calibration/receiver.c p25/stream.c runtime/memory.c; do
  "${X}gcc-12" -B"$T/bin/$X" -Os -EL -march=mips1 -mfp32 -msoft-float -mno-mips16 \
    -mno-abicalls -fno-pic -fno-pie -G0 -ffreestanding -fno-stack-protector \
    -Wall -Wextra -Werror -c "$s" -o "$work/$(basename "$s" .c).o"
done
cd "$work"
"${X}ld" -EL -static -Ttext 0x82140000 -e factory_rx *.o -o modules.elf
test -z "$("${X}nm" -u modules.elf)"
"${X}nm" -n modules.elf >modules.sym
"${X}objcopy" -j .text -j .rodata -O binary modules.elf modules.bin
"${X}size" *.o
echo "$work"
