set -eu
T="${MIPS_ROOT:-/usr}"; export PATH="$T/bin:$PATH" LD_LIBRARY_PATH="$T/lib/x86_64-linux-gnu"; X=mipsel-linux-gnu-
CC=(${X}gcc-12 -B"$T/bin/$X" -Os -DRL_LAST -EL -march=mips1 -mfp32 -msoft-float -mno-mips16 -mno-abicalls -fno-pic -fno-pie -G0 -ffreestanding -fno-stack-protector -ffunction-sections -fdata-sections -Wall -Wextra -Werror -Wno-misleading-indentation)
D=-DOWN_TX
O=()
for s in entry.S *.c app/mod/*.c app/ui/*.c; do
 o=$(basename ${s%.*}).o
 test ! -e "$o"
 opts=()
 case "$s" in
 app/mod/app.c|app/mod/scan.c|app/mod/slots.c|app/mod/sweep.c|app/ui/pages.c|bridge.c|sms.c) opts=(-fno-tree-dominator-opts -fno-tree-fre -fno-expensive-optimizations);;
 esac
 case "$s" in
 app/mod/app.c|app/mod/slots.c|bridge.c|rec.c|app/ui/pages.c) opts=(-fno-tree-dominator-opts -fno-tree-fre -fno-expensive-optimizations -fno-tree-sra -fno-guess-branch-probability -fno-tree-ter -fno-tree-forwprop);;
 app/mod/edit.c) opts=(-fno-tree-dominator-opts -fno-tree-fre -fno-expensive-optimizations -fno-tree-sra -fno-guess-branch-probability);;
 esac
 if test "$s" = aleonic_rx.c; then opts+=(-fno-inline-functions-called-once); fi
 case "$s" in app/mod/*.c|app/ui/*.c|bridge.c|rec.c|sms.c|voice.c|speech.c|chip.c) opts+=(-G1024 -mno-extern-sdata);; esac
 case "$s" in app/mod/app.c|app/ui/pages.c|rec.c|bridge.c) opts+=(-fno-move-loop-invariants -fno-tree-tail-merge);; esac
 if test "$s" = app/mod/app.c; then opts+=(-G10000 -fno-tree-copy-prop); fi
 case "$s" in
 speech.c) opts+=(-fno-inline-small-functions -fno-thread-jumps);;
 app/mod/edit.c|bridge.c) opts+=(-fno-shrink-wrap);;
 app/mod/satui.c|app/mod/keep.c|sms.c) opts+=(-fno-guess-branch-probability -fno-tree-sra -fno-tree-ter -fno-move-loop-invariants -fno-tree-tail-merge -fno-tree-dominator-opts -fno-tree-fre -fno-expensive-optimizations);;
 esac
 "${CC[@]}" $D "${opts[@]}" -c "$s" -o "$o"
 test -s "$o"
 O+=("$o")
done
echo '.section .labels,"a"
.global pair_stream
pair_stream:
.incbin "words.bin"
.section .lcdpack,"a"
.incbin "draw.bin"' >words.S
: >words.bin
: >draw.bin
"${CC[@]}" -c words.S -o labels.o
O+=(labels.o)
${X}ld -EL -static --gc-sections -Map own.map -T own.ld "${O[@]}" -o own.elf $(${X}gcc-12 -EL -print-libgcc-file-name)
${X}objcopy -j .words -O binary own.elf plain.bin
python3 - <<'PACK'
from collections import Counter
raw=open('plain.bin','rb').read()
alphabet=bytes(sorted(set(raw)))
assert 0<len(raw)<=16384 and len(alphabet)<=96
alphabet=alphabet.ljust(96,bytes(1))
a=bytes(alphabet.index(x) for x in raw);table=bytearray();depth=[0]*96
for c in range(96,256):
    cnt=Counter(zip(a,a[1:]))
    v=max(cnt,key=cnt.get)
    depth.append(max(depth[i] for i in v)+1)
    table.extend(v)
    a=a.replace(bytes(v),bytes([c]))
assert max(depth)<16
b=a
for c in range(255,95,-1):
    b=b.replace(bytes([c]),table[2*c-192:2*c-190])
assert raw==bytes(alphabet[x] for x in b)
print('Labels',len(raw),len(a)+416,max(depth))
open('words.bin','wb').write(alphabet+table+a)
PACK
room=0
for pass in 1 2; do
${X}objcopy -j .lcd -O binary own.elf draw.raw
room=$(python3 cold186.py "$room")
"${CC[@]}" -c words.S -o labels.o
${X}ld -EL -static --gc-sections -Map own.map -T own.ld "${O[@]}" -o own.elf $(${X}gcc-12 -EL -print-libgcc-file-name)
done
"${CC[@]}" -c words.S -o labels.o
${X}ld -EL -static --gc-sections -Map own.map -T own.ld "${O[@]}" -o own.elf $(${X}gcc-12 -EL -print-libgcc-file-name) || { awk '$2 ~ /^0x[0-9a-f]{4,6}$/ {print}' own.map | tail -25; grep -E "stack_top|big_end|bigbss_end|^\.image|bss_end" own.map; exit 1; }
${X}size own.elf; ${X}nm -n own.elf >own.sym; ${X}objcopy -j .image -O binary own.elf own.bin; ${X}objcopy -j .big -O binary own.elf big.bin; ${X}objdump -d own.elf >own.dis

${X}objcopy -j .words -O binary own.elf final.bin
cmp plain.bin final.bin

${X}objcopy -j .lcd -O binary own.elf draw.final
cmp draw.raw draw.final
