"""Offline-only. Inputs: module directory, private backup, matching +125 Hz / -2 dB profile."""
from pathlib import Path
import struct,sys
from unicorn import Uc,UC_ARCH_MIPS,UC_MODE_MIPS32,UC_MODE_LITTLE_ENDIAN
from unicorn.mips_const import UC_MIPS_REG_A0,UC_MIPS_REG_PC,UC_MIPS_REG_RA,UC_MIPS_REG_SP,UC_MIPS_REG_V0
root,backup,record=map(Path,sys.argv[1:])
flash=backup.read_bytes()
profile=record.read_bytes()
assert len(flash)==4194304 and len(profile)==16
sym={x[2]:int(x[0],16)&0xffffffff for x in (r.split() for r in (root/'modules.sym').read_text().splitlines()) if len(x)==3}
u=Uc(UC_ARCH_MIPS,UC_MODE_MIPS32|UC_MODE_LITTLE_ENDIAN)
u.mem_map(0x2000000,0x400000)
u.mem_map(0x8000000,0x400000)
u.mem_write(0x2140000,(root/'modules.bin').read_bytes())
u.mem_write(0x8000000,flash)
u.mem_write(0x2201000,profile)
def call(name,*args):
    for i,x in enumerate(args):u.reg_write(UC_MIPS_REG_A0+i,x)
    u.reg_write(UC_MIPS_REG_RA,0x823ffff0)
    u.reg_write(UC_MIPS_REG_SP,0x823ff000)
    u.emu_start(sym[name],0x823ffff0,count=30000000)
    assert u.reg_read(UC_MIPS_REG_PC)==0x823ffff0
    return u.reg_read(UC_MIPS_REG_V0)
assert call('factory_rx',0xa8000000,len(flash),0x82200000)==1
assert call('load_adjustment',0x82200000,0x82201000,16,0x82202000)==1
assert struct.unpack('<hh',u.mem_read(0x2202000,4))==(125,-2)
assert u.mem_read(0x8000000,len(flash))==flash
u.mem_write(0x2201004,bytes([profile[4]^1]))
assert call('load_adjustment',0x82200000,0x82201000,16,0x82202000)==0
assert not any(u.mem_read(0x2202000,4))
print('PASS linked MIPS reads factory data, keeps 4 MiB identical, accepts ARX and clears damaged record')
