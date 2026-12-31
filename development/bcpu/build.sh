set -eu
T=${MIPS_ROOT:-/usr}
export PATH="$T/bin:$PATH" LD_LIBRARY_PATH="$T/lib/x86_64-linux-gnu:${LD_LIBRARY_PATH:-}"
X=mipsel-linux-gnu-
cd bcpu
"${X}gcc-12" -B"$T/bin/$X" -Os -EL -march=mips1 -mfp32 -msoft-float -mno-mips16 \
  -mno-abicalls -fno-pic -fno-pie -G0 -ffreestanding -fno-stack-protector \
  -fno-delayed-branch -c bcpu_am.c -o am.o
"${X}ld" -EL -static -T bcpu_am.ld am.o -o am.elf
"${X}objcopy" -j .text -O binary am.elf am.bin
python3 - <<'PY' >../firmware/bcpu_am_code.h
import struct
from pathlib import Path
code=Path('am.bin').read_bytes()
if not 0<len(code)<=0x700 or len(code)%4:
    raise ValueError('AM code does not fit')
print("""#define BCPU_AM_AT 0xa1e9e700u
#define BCPU_AM_STATE 0xa1e9ee00u
/* MIPS16e adapter at 0x81e85a7c. */
static const u32 bcpu_am_hook[6]={0x6791eacdu,0xf08067a2u,0x1f4398dcu,0x650079c0u,0x65006500u,0x65006500u};""")
print('static const u32 bcpu_am_code[]={'+','.join(hex(w)+'u' for w, in struct.iter_unpack('<I',code))+'};')
PY
