"""SRAM-only entry. No ROM, PSRAM, RF registers or application flash mapped."""
from pathlib import Path
import struct
import sys
import subprocess
from unicorn import Uc, UC_ARCH_MIPS, UC_MODE_MIPS32, UC_MODE_LITTLE_ENDIAN, UC_PROT_READ
from unicorn.mips_const import UC_MIPS_REG_PC, UC_MIPS_REG_SP

work = Path(sys.argv[1])
symbols = {r[2]: int(r[0], 16) & 0xffffffff for line in (work/'probe.sym').read_text().splitlines()
           if len(r := line.split()) == 3}
image = (work/'probe.bin').read_bytes()
assert symbols['_start'] == 0x81c08000 and len(image) <= 0x5000
assert symbols['bss_end'] <= symbols['stack_top'] - 4096


def boot(settings, fill, valid):
    cpu = Uc(UC_ARCH_MIPS, UC_MODE_MIPS32 | UC_MODE_LITTLE_ENDIAN)
    cpu.mem_map(0x1c08000, 0x6000)
    cpu.mem_write(0x1c08000, bytes([fill])*0x6000)
    cpu.mem_write(0x1c08000, image)
    cpu.mem_map(0x83a0000, 0x60000, UC_PROT_READ)
    cpu.mem_write(0x83a0000, settings)
    cpu.reg_write(UC_MIPS_REG_SP, 0xdead0000)
    cpu.emu_start(symbols['_start'], symbols['probe_done'], count=30000000)
    assert cpu.reg_read(UC_MIPS_REG_PC) == symbols['probe_done']
    assert cpu.reg_read(UC_MIPS_REG_SP) == symbols['stack_top']
    assert cpu.mem_read(0x83a0000, len(settings)) == settings
    assert cpu.mem_read(0x1c08000, len(image)) == image
    def read(name, n):
        return cpu.mem_read(symbols[name] & 0x1fffffff, n)
    status, = struct.unpack('<I', read('status',4))
    result=read('result',32)
    if not valid:
        assert status == 1 and not any(result)
        return
    assert status == 0x414c4f4b, hex(status)
    center, = struct.unpack_from('<I',result)
    assert abs(center - 433425000) <= 2500
    for i,delta in enumerate((-5000,5000)):
        fine,coarse,band=struct.unpack_from('<IHB',result,4+8*i)
        x=(center+delta)*8
        assert (fine,coarse,band)==((x<<28)//416000000,x//203125,5)
    return bytes(result)


def verify(dump):
    assert len(dump)==4194304
    settings=dump[0x3a0000:]
    assert boot(settings,0xa5,True)==boot(settings,0x55,True)
    broken=bytearray(settings)
    broken[0x5f008]^=1
    boot(bytes(broken),0xa5,False)
    print('PASS SRAM entry, isolated settings, oscillator pair, damaged data refused')


fixture=subprocess.check_output(['node','-e',"process.stdout.write(require('./tests/fixture.cjs')())"])
verify(fixture)
boot(bytes([255])*0x60000,0x55,False)
for file in sys.argv[2:]:
    verify(Path(file).read_bytes())
