#!/usr/bin/env bash
# Run only inside the private work directory created by build.sh.
set -euo pipefail
export LC_ALL=C
export TMPDIR="$PWD"
test -f firmware/core.h
python3 speech/gen_tables.py > firmware/tables.h
bash bcpu/build.sh
(cd firmware && bash compile.sh)
cd installer
mkdir -p out
python3 tools/own.py
cp ../firmware/{own,big}.bin out/
set -euo pipefail
export TMPDIR="$PWD"; at(){ echo "--defsym=$1=$(sed -n "s/^#define $1 *\(0x[0-9a-f]*\)u.*/\1/p" boot/map.h)"; }; PLACE=($(at MODULE_AT) $(at SHADOW_AT)); T=${MIPS_ROOT:-/usr}; export PATH="$T/bin:$PATH" LD_LIBRARY_PATH="$T/lib/x86_64-linux-gnu"
X=mipsel-linux-gnu-; CC=(${X}gcc-12 -B"$T/bin/$X" -Os -EL -march=mips1 -mfp32 -msoft-float -mno-mips16 -mno-abicalls -fno-pic -fno-pie -G0 -ffreestanding -fno-builtin -fno-stack-protector -fno-delayed-branch -fno-jump-tables -Wall -Wextra -Werror -Wno-misleading-indentation)
"${CC[@]}" -c boot/stub.c -o stub.o; "${CC[@]}" -DPIECES -c boot/stub.c -o stub2.o; "${CC[@]}" -c flash/installer.c -o installer.o; "${CC[@]}" -c boot/resident.c -o resident.o; "${CC[@]}" -c boot/dump.c -o dump.o
FIX=(); for n in 11 12 13 14 15 18 19 20 21 22 23 30; do FIX+=(-ffixed-$n); done
printf 'void *memset(void*d,int c,unsigned n){char*p=d;while(n--)*p++=c;return d;}void *memcpy(void*d,const void*s,unsigned n){char*p=d;const char*q=s;while(n--)*p++=*q++;return d;}' > mem.c; "${CC[@]}" "${FIX[@]}" -c mem.c -o mem.o
${X}ld -EL -static -T boot/stub.ld stub.o mem.o -o stub.elf; ${X}ld -EL -static -T boot/stub.ld stub2.o mem.o -o stub2.elf
${X}ld -EL -static "${PLACE[@]}" -T flash/installer.ld installer.o mem.o -o installer.elf
"${CC[@]}" -c flash/loader.c -o loader.o; printf '.section .own,"a"\n.incbin "flash/own.bin"\n' > own.S; "${CC[@]}" -c own.S -o own.o; ${X}ld -EL -static "${PLACE[@]}" -T flash/loader.ld loader.o own.o -o loader.elf; test -z "$(${X}nm -u loader.elf)"; ${X}objcopy -j .image -O binary loader.elf loader.img; ${X}nm -n loader.elf > loader.sym; ${X}objdump -d loader.elf > loader.dis
${X}ld -EL -static -T boot/resident.ld resident.o -o resident.elf
${X}ld -EL -static -T boot/stub.ld dump.o mem.o -o dump.elf
for e in stub resident dump; do ${X}objcopy -j .text -O binary "$e.elf" "out/$e.bin"; done
${X}objcopy -j .image -O binary installer.elf out/installer.img
cp loader.img out/
(cd out && sha256sum big.bin body.bin dump.bin installer.img loader.img own.bin resident.bin stub.bin > SHA256SUMS)
